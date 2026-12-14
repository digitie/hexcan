#include "slot_uart.h"
#include "slot_gateway.h"
#include "slot_maintenance.h"
#include "slot_recovery.h"
#include "sdkconfig.h"
#include "slot_board.h"
#include <string.h>

bool slot_maintenance_has_boot0(char slot) { return slot == 'A' || slot == 'B'; }

static bool hold_both(void)
{
    if (!slot_board_lock()) { return false; }
    bool held = slot_board_hold();
    slot_board_unlock();
    return held;
}

bool slot_uart_hold_at_boot(void)
{
    return slot_board_init();
}

#if defined(CONFIG_HEXCAN_SLOT_A) || defined(CONFIG_HEXCAN_SLOT_B) || defined(CONFIG_HEXCAN_SLOT_DUAL)
#include "slot_spi_bus.h"
#include "park_power.h"
#include "hexcan_spi_mailbox.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hexcan_ota.h"
#include "hexcan_watchdog.h"

#define RESPONSE_US 50000
#define IRQ_FALLBACK_US 3000
#define REQUEST_US 100000
#define POLL_US 10000
#define WORKER_IDLE_US 20000
#define SPI_RETRY_US 1000
#define RW_CHECK_US 60000
#define PRESENCE_TIMEOUT_US 1000000
#define GATEWAY_QUEUE_SIZE 8U
#define GATEWAY_QUIET_US 400000
#define IDS_RESPONSE_US 20000
#define IDS_INTERVAL_US 50000

typedef struct {
    hexcan_gw_frame_t frame;
    int64_t deadline;
    uint8_t op, dest;
} gateway_item_t;

typedef struct {
    slot_gateway_status_t status;
    hexcan_gw_config_t config;
    hexcan_gw_filter_t filters[HEXCAN_GW_SLOT_PORTS];
    gateway_item_t queue[GATEWAY_QUEUE_SIZE];
    uint8_t head, count, op, tx_since_poll;
    bool applying, caller, stop_pending, pumping;
    int64_t route_start;
    uint32_t desired, last_attempt, epoch, sent_epoch, sent_gen;
    int64_t quiet_until, last_result;
    uint8_t output[HEXCAN_GW_PACKET];
    size_t size;
} gateway_link_t;

typedef struct {
    hexcan_ids_page_t page;
    int64_t deadline, next_allowed, health_due;
    bool reading_health;
    uint32_t request, sent;
    uint16_t cursor;
    uint8_t port;
    bool claimed, pending, done, ok;
    uint8_t output[HEXCAN_IDS_PACKET];
    size_t size;
} slot_ids_link_t;

typedef struct {
    char name;
    uint8_t port;
    /* Owned by the SPI task after startup. */
    canview_uart_stream_t parser;
    enum { IDLE, SNAPSHOT, CONTROL_SENDING, RESULT, GATEWAY_SENDING, GATEWAY_WAITING,
           IDS_SENDING, IDS_WAITING } waiting;
    uint32_t sequence, snapshot_seq, command_id;
    uint8_t expected_op;
    int64_t wire_deadline, next_poll, next_check, response_poll_at, next_transfer;
    uint8_t control[HEXCAN_SLOT_PACKET];
    size_t control_size;
    /* Shared with local command callers under lock. */
    int64_t last_reply;
    bool seen;
    bool claimed;
    bool borrowed, parked, quarantine;
    uint32_t borrow_id;
    uint8_t owned_mask;
    slot_uart_status_t status;
    hexcan_slot_command_t command;
    int64_t command_deadline, mask_observed, serviced_at;
    gateway_link_t gw;
    slot_ids_link_t ids;
} endpoint_t;

static endpoint_t endpoints[] = {
#if defined(CONFIG_HEXCAN_SLOT_A) || defined(CONFIG_HEXCAN_SLOT_DUAL)
    {.name='A', .port=0},
#endif
#if defined(CONFIG_HEXCAN_SLOT_B) || defined(CONFIG_HEXCAN_SLOT_DUAL)
    {.name='B', .port=1},
#endif
};
#define ENDPOINTS (sizeof(endpoints) / sizeof(endpoints[0]))
static slot_batch_fn consumer;
static slot_gateway_frame_fn gateway_consumer;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static bool inhibited, power_locked, power_recovery;
/* Shared startup diagnostics. A missing STM reply is independent of local SPI I/O. */
static uint8_t checked_ports;
static bool initial_io_failed;
static bool polling_started;

/* The physical SPI socket identifies the slot. Keep a separate observation window
 * from the shorter TX lease, so one missed poll doesn't flap the inventory. */
slot_inventory_t slot_uart_inventory(void)
{
    slot_inventory_t result = {0};
    portENTER_CRITICAL(&lock);
    int64_t now = esp_timer_get_time();
    for (size_t i = 0; i < ENDPOINTS; ++i) {
        endpoint_t *ep = &endpoints[i];
        slot_presence_t presence = SLOT_PROBING;
        if (inhibited || (ep->quarantine && !ep->borrowed)) { presence = SLOT_INHIBITED; }
        else if (ep->borrowed) { presence = SLOT_MAINTENANCE; }
        else if (polling_started && now - ep->last_reply >= PRESENCE_TIMEOUT_US) { presence = SLOT_NO_REPLY; }
        else if (ep->seen) { presence = SLOT_ONLINE; ++result.count; }
        if (ep->name == 'A') { result.a = presence; }
        else { result.b = presence; }
    }
    portEXIT_CRITICAL(&lock);
    return result;
}

static endpoint_t *find_slot(char slot)
{
    for (size_t i = 0; i < ENDPOINTS; i++) {
        if (endpoints[i].name == slot) { return &endpoints[i]; }
    }
    return NULL;
}

/* Caller holds lock. A late reply or partially emitted write no longer belongs
 * to the live generation. A peer may still have accepted it, so prevent a
 * replacement configuration or legacy command until its 300 ms lease expires. */
static void gateway_disarm(endpoint_t *ep, int64_t now)
{
    gateway_link_t *g=&ep->gw;
    if (!g->desired && !g->status.active) { return; }
    g->status.dropped+=g->count;
    if (g->op==HEXCAN_GW_TX || g->op==HEXCAN_GW_SEND) { ++g->status.dropped; }
    g->count=g->head=0;
    g->status.active=false;
    g->status.health_valid=false;
    g->status.generation=0;
    g->applying=false;
    g->tx_since_poll=0;
    g->desired=0;
    g->stop_pending=true;
    g->quiet_until=now+GATEWAY_QUIET_US;
    ++g->epoch;
}

static unsigned gateway_lost(endpoint_t *ep, int64_t now)
{
    uint32_t generation=ep->gw.desired;
    unsigned affected=1U<<(ep-endpoints);
    bool cross=false;
    for (size_t p=0;generation && p<HEXCAN_GW_PORTS;++p) {
        uint8_t other=p<3 ? 0x38U : 0x07U;
        if (ep->gw.config.routes[p]&other) { cross=true; break; }
    }
    for (size_t i=0;generation && i<ENDPOINTS;++i) {
        if ((&endpoints[i]==ep || cross) && endpoints[i].gw.desired==generation) {
            gateway_disarm(&endpoints[i],now);
            affected|=1U<<i;
        }
    }
    return affected;
}

static bool gateway_busy(const endpoint_t *ep, int64_t now)
{
    return ep->gw.desired || ep->gw.caller || ep->gw.pumping || now<ep->gw.quiet_until;
}

static bool gateway_live(const endpoint_t *ep, uint32_t generation, int64_t now)
{
    return !inhibited && !power_locked && !ep->borrowed && !ep->quarantine && ep->gw.status.active &&
           generation && ep->gw.desired==generation && now-ep->gw.last_result<REQUEST_US;
}

void slot_uart_gateway_listen(slot_gateway_frame_fn fn)
{
    portENTER_CRITICAL(&lock);
    gateway_consumer=fn;
    portEXIT_CRITICAL(&lock);
}

bool slot_uart_gateway_status(char slot, slot_gateway_status_t *out)
{
    endpoint_t *ep=find_slot(slot);
    if (!out) { return false; }
    *out=(slot_gateway_status_t){0};
    if (!ep) { return false; }
    portENTER_CRITICAL(&lock);
    int64_t now=esp_timer_get_time();
    *out=ep->gw.status;
    out->sampled_us=now;
    out->queued = ep->gw.count;
    out->capacity = GATEWAY_QUEUE_SIZE;
    out->online=ep->status.online && !ep->borrowed && !ep->quarantine && !inhibited &&
                now-ep->last_reply<REQUEST_US;
    out->active=gateway_live(ep,out->generation,now);
    out->health_valid = out->active && now < ep->ids.health_due && out->health_valid && out->health.generation == out->generation;
    if (!out->active) {
        out->generation = 0;
        out->filters_active = false;
        memset(out->port, 0, sizeof(out->port));
        memset(out->filtered, 0, sizeof(out->filtered));
    }
    portEXIT_CRITICAL(&lock);
    return true;
}

bool slot_uart_gateway_ids(uint8_t port, uint16_t cursor, hexcan_ids_page_t *out)
{
    if (!out || port >= HEXCAN_GW_PORTS || cursor >= HEXCAN_IDS_END) { return false; }
    endpoint_t *ep = find_slot(port < HEXCAN_IDS_PORTS ? 'A' : 'B');
    if (!ep) { return false; }
    slot_ids_link_t *ids = &ep->ids;
    portENTER_CRITICAL(&lock);
    int64_t now = esp_timer_get_time();
    bool ready = !ids->claimed && !ep->claimed && !inhibited && !power_locked && !ep->borrowed && !ep->quarantine &&
                 ep->status.online && now - ep->last_reply < REQUEST_US;
    if (ready) {
        ids->claimed = ids->pending = true;
        ids->done = false;
        ids->port = port % HEXCAN_IDS_PORTS;
        ids->cursor = cursor;
        ids->deadline = now + REQUEST_US;
        ++ids->request;
    }
    portEXIT_CRITICAL(&lock);
    if (!ready) { return false; }
    for (;;) {
        vTaskDelay(1);
        portENTER_CRITICAL(&lock);
        bool ok = ids->done && ids->ok;
        bool finished = ids->done || inhibited || esp_timer_get_time() >= ids->deadline;
        if (finished) {
            if (ok) { *out = ids->page; }
            ids->claimed = ids->pending = false;
        }
        portEXIT_CRITICAL(&lock);
        if (finished) { return ok; }
    }
}

bool slot_uart_gateway_apply(char slot, uint32_t generation, const hexcan_gw_config_t *config,
                             const hexcan_gw_filter_t filters[HEXCAN_GW_SLOT_PORTS], slot_gateway_status_t *out)
{
    endpoint_t *ep=find_slot(slot);
    if (out) { *out=(slot_gateway_status_t){0}; }
    if (!ep || !generation || !config || !hexcan_gw_config_valid(config) || slot_recovery_trial_readonly()) {
        return false;
    }
    for (unsigned i = 0; filters && i < HEXCAN_GW_SLOT_PORTS; ++i) {
        if (!hexcan_gw_filter_valid(&filters[i])) { return false; }
    }
    portENTER_CRITICAL(&lock);
    int64_t now=esp_timer_get_time();
    bool ok=!inhibited && !power_locked && polling_started && ep->status.online && now-ep->last_reply<REQUEST_US &&
        !ep->borrowed && !ep->quarantine && !ep->claimed && !ep->owned_mask && !gateway_busy(ep,now) &&
        generation>ep->gw.last_attempt;
    for (size_t i=0;ok && i<ENDPOINTS;++i) {
        const gateway_link_t *other=&endpoints[i].gw;
        if (!other->desired) { continue; }
        ok=other->desired==generation && !memcmp(other->config.routes,config->routes,sizeof(config->routes));
        for (size_t p=0;ok && p<HEXCAN_GW_PORTS;++p) {
            const hexcan_gw_port_t *a=&other->config.port[p], *b=&config->port[p];
            ok=a->mode==b->mode && a->format==b->format && a->nominal_bps==b->nominal_bps && a->data_bps==b->data_bps;
        }
    }
    if (ok) {
        gateway_link_t *g=&ep->gw;
        g->config=*config;
        if (filters) { memcpy(g->filters, filters, sizeof(g->filters)); }
        else { memset(g->filters, 0, sizeof(g->filters)); }
        g->caller=g->applying=true;
        g->desired=generation;
        g->last_attempt=generation;
        g->stop_pending=false;
        ++g->epoch;
    }
    portEXIT_CRITICAL(&lock);
    if (!ok) { return false; }
    int64_t until=now+300000;
    for (;;) {
        vTaskDelay(1);
        portENTER_CRITICAL(&lock);
        now=esp_timer_get_time();
        if (ep->gw.applying && now>=until) { gateway_lost(ep,now); }
        bool done=!ep->gw.applying;
        ok=gateway_live(ep,generation,now);
        if (done) { ep->gw.caller=false; }
        portEXIT_CRITICAL(&lock);
        if (done) { break; }
    }
    if (out) { (void)slot_uart_gateway_status(slot,out); }
    return ok;
}

static bool gateway_enqueue(endpoint_t *source, endpoint_t *dest, uint8_t port, uint32_t generation,
                            const hexcan_gw_frame_t *frame, bool direct)
{
    if (!source || !dest || !frame || port>=HEXCAN_GW_PORTS || frame->origin!=HEXCAN_GW_RAW ||
        !hexcan_gw_frame_valid(frame) || frame->port/3!=(unsigned)(source->name-'A') ||
        port/3!=(unsigned)(dest->name-'A') || slot_recovery_trial_readonly()) { return false; }
    portENTER_CRITICAL(&lock);
    int64_t now=esp_timer_get_time();
    gateway_link_t *g=&dest->gw;
    hexcan_gw_status_t *actual=&g->status.port[port%3];
    hexcan_gw_port_t observed={.format=actual->format};
    bool ok=gateway_live(source,generation,now) && gateway_live(dest,generation,now) &&
        actual->state==HEXCAN_GW_LOCKED && actual->mode==HEXCAN_GW_RW &&
        g->config.port[port].mode==HEXCAN_GW_RW && hexcan_gw_frame_fits(&g->config.port[port],frame) &&
        hexcan_gw_frame_fits(&observed,frame);
    if (ok && !direct) {
        ok=source!=dest && source->gw.status.port[frame->port%3].state==HEXCAN_GW_LOCKED &&
            (hexcan_gw_destinations(&g->config,frame)&(1U<<port)) &&
            (hexcan_gw_destinations(&source->gw.config,frame)&(1U<<port));
    }
    if (ok && g->count<GATEWAY_QUEUE_SIZE) {
        size_t tail=(g->head+g->count)%GATEWAY_QUEUE_SIZE;
        g->queue[tail]=(gateway_item_t){.op=direct ? HEXCAN_GW_SEND : HEXCAN_GW_TX,.dest=port,
                                       .frame=*frame,.deadline=now+REQUEST_US};
        ++g->count;
        if (g->count > g->status.peak) { g->status.peak = g->count; }
    } else {
        if (ok) { ++g->status.queue_full; }
        ++g->status.dropped;
        ok = false;
    }
    portEXIT_CRITICAL(&lock);
    return ok;
}

bool slot_uart_gateway_forward(char source,char destination,uint8_t port,uint32_t generation,
                               const hexcan_gw_frame_t *frame)
{
    return gateway_enqueue(find_slot(source),find_slot(destination),port,generation,frame,false);
}

bool slot_uart_gateway_send(uint32_t generation,const hexcan_gw_frame_t *frame)
{
    if (!frame || frame->time_us || (frame->flags&HEXCAN_GW_ESI) || frame->port>=HEXCAN_GW_PORTS) { return false; }
    endpoint_t *ep=find_slot(frame->port<3 ? 'A' : 'B');
    return gateway_enqueue(ep,ep,frame->port,generation,frame,true);
}

static void gateway_wait_quiet(unsigned mask)
{
    for (;;) {
        portENTER_CRITICAL(&lock);
        int64_t now=esp_timer_get_time();
        bool quiet=true;
        for (size_t i=0;i<ENDPOINTS;++i) {
            if ((mask&(1U<<i)) && (endpoints[i].gw.pumping || now<endpoints[i].gw.quiet_until)) { quiet=false; }
        }
        portEXIT_CRITICAL(&lock);
        if (quiet) { return; }
        vTaskDelay(1);
    }
}

void slot_uart_gateway_stop(void)
{
    int64_t now=esp_timer_get_time();
    portENTER_CRITICAL(&lock);
    for (size_t i=0;i<ENDPOINTS;++i) {
        gateway_disarm(&endpoints[i],now);
    }
    portEXIT_CRITICAL(&lock);
    gateway_wait_quiet((1U<<ENDPOINTS)-1U);
}

void slot_uart_gateway_stop_slot(char slot)
{
    endpoint_t *ep=find_slot(slot);
    if (!ep) { return; }
    int64_t now=esp_timer_get_time();
    portENTER_CRITICAL(&lock);
    unsigned mask=gateway_lost(ep,now);
    portEXIT_CRITICAL(&lock);
    gateway_wait_quiet(mask);
}

bool slot_maintenance_acquire(char slot, slot_maintenance_t *out)
{
    endpoint_t *ep = find_slot(slot);
    if (!ep || !out || slot_recovery_trial_readonly()) { return false; }
    portENTER_CRITICAL(&lock);
    bool available = polling_started && !inhibited && (!power_locked || power_recovery) &&
                     !ep->borrowed && !ep->claimed && !ep->ids.claimed && !ep->owned_mask &&
                     !gateway_busy(ep,esp_timer_get_time());
    if (available) {
        ep->borrowed = true;
        ep->parked = false;
        if (!++ep->borrow_id) { ++ep->borrow_id; }
        *out = (slot_maintenance_t){slot, ep->port, ep->borrow_id, ep->quarantine};
    }
    portEXIT_CRITICAL(&lock);
    if (!available) { return false; }
    int64_t deadline = esp_timer_get_time() + REQUEST_US;
    for (;;) {
        portENTER_CRITICAL(&lock);
        bool parked = ep->parked && !inhibited;
        bool failed = inhibited || esp_timer_get_time() >= deadline;
        if (!parked && failed) { ep->borrowed = false; }
        portEXIT_CRITICAL(&lock);
        if (parked || failed) { return parked; }
        vTaskDelay(1);
    }
}

bool slot_maintenance_active(const slot_maintenance_t *lease)
{
    endpoint_t *ep = lease ? find_slot(lease->slot) : NULL;
    if (!ep) { return false; }
    portENTER_CRITICAL(&lock);
    bool active = !inhibited && ep->borrowed && ep->parked && ep->borrow_id == lease->id;
    portEXIT_CRITICAL(&lock);
    return active;
}

static void inhibit_slots(void);

static bool drive_maintenance_pin(const slot_maintenance_t *lease, bool level,
                                  bool (*drive)(char slot, bool level))
{
    if (!lease || !slot_board_lock()) { return false; }
    bool active = slot_maintenance_active(lease);
    bool ok = active && drive(lease->slot, level);
    bool held = false;
    if (active && !ok) {
        inhibit_slots();
        held = slot_board_hold();
    }
    slot_board_unlock();
    if (active && !ok) {
        hexcan_diag_info("slot", "%c expander fault, slots inhibited, reset=%s",
                         lease->slot, held ? "VERIFIED" : "UNCONFIRMED");
    }
    return ok;
}

bool slot_maintenance_reset(const slot_maintenance_t *lease, bool asserted)
{
    return drive_maintenance_pin(lease, asserted, slot_board_reset);
}

bool slot_maintenance_boot0(const slot_maintenance_t *lease, bool high)
{
    return drive_maintenance_pin(lease, high, slot_board_boot0);
}

void slot_maintenance_quarantine(const slot_maintenance_t *lease, bool hold)
{
    endpoint_t *ep=lease ? find_slot(lease->slot) : NULL;
    if (!ep) { return; }
    portENTER_CRITICAL(&lock);
    if (ep->borrowed && ep->parked && ep->borrow_id==lease->id) { ep->quarantine=hold; }
    portEXIT_CRITICAL(&lock);
}

void slot_maintenance_release(const slot_maintenance_t *lease, bool target_restarted)
{
    endpoint_t *ep = lease ? find_slot(lease->slot) : NULL;
    if (!ep) { return; }
    /* The maintenance owner has stopped all pin operations before releasing the lease. */
    portENTER_CRITICAL(&lock);
    if (ep->borrowed && ep->parked && ep->borrow_id == lease->id) {
        (void)canview_uart_stream_reset(&ep->parser);
        ep->waiting = IDLE;
        ep->snapshot_seq = 0;
        ep->next_poll = 0;
        if (target_restarted) {
            ep->gw.status.supported=false;
            ep->seen = false; ep->status.online = false; ep->status.mask_known = false;
            ep->owned_mask = 0;
            ep->last_reply = esp_timer_get_time();
        }
        ep->borrowed = ep->parked = false;
    }
    portEXIT_CRITICAL(&lock);
}

/* Called under lock. A stale or unconfirmed mask is never presented as actual state. */
static slot_uart_status_t read_status(const endpoint_t *ep, int64_t now)
{
    slot_uart_status_t result = ep->status;
    result.online = result.online && now - ep->last_reply < REQUEST_US;
    result.mask_known = result.mask_known && result.online && now - ep->mask_observed < REQUEST_US;
    if (!result.mask_known) { result.rw_mask = 0; }
    return result;
}

bool slot_uart_status(char slot, slot_uart_status_t *out)
{
    endpoint_t *ep = find_slot(slot);
    if (!out) { return false; }
    if (!ep) { *out = (slot_uart_status_t){.state=SLOT_UART_OFFLINE}; return false; }
    portENTER_CRITICAL(&lock);
    *out = read_status(ep, esp_timer_get_time());
    portEXIT_CRITICAL(&lock);
    return true;
}

static bool make_command(const slot_uart_request_t *r, hexcan_slot_command_t *out)
{
    if (!r) { return false; }
    if (r->op == SLOT_UART_QUERY) { out->op = HEXCAN_SLOT_GET_MODE; return true; }
    if (r->op == SLOT_UART_MODE && !(r->rw_mask & ~HEXCAN_SLOT_BUS_MASK)) {
        out->op = HEXCAN_SLOT_SET_MODE;
        out->rw_mask = r->rw_mask;
        return true;
    }
    if (r->op != SLOT_UART_TX || r->frame.bus_id > 2 || r->frame.delta_us || r->frame.dlc > 8 ||
        r->frame.flags > 1 || r->frame.can_id > (r->frame.flags ? 0x1fffffffU : 0x7ffU)) { return false; }
    out->op = HEXCAN_SLOT_TX;
    out->tx = r->frame;
    return true;
}

void slot_uart_control(char slot, const slot_uart_request_t *request, slot_uart_status_t *out)
{
    if (!out) { return; }
    endpoint_t *ep = find_slot(slot);
    hexcan_slot_command_t cmd = {0};
    *out = (slot_uart_status_t){.state=SLOT_UART_INVALID};
    if (!make_command(request, &cmd)) { return; }
    if (!ep) { out->state = SLOT_UART_OFFLINE; return; }
    if (slot_recovery_trial_readonly() && (cmd.op == HEXCAN_SLOT_TX ||
        (cmd.op == HEXCAN_SLOT_SET_MODE && cmd.rw_mask))) {
        out->state = SLOT_UART_INHIBITED;
        return;
    }
    portENTER_CRITICAL(&lock);
    int64_t now = esp_timer_get_time();
    if (inhibited || power_locked || ep->quarantine) { out->state = SLOT_UART_INHIBITED; }
    else if (ep->borrowed || gateway_busy(ep,now)) { out->state = SLOT_UART_BUSY; }
    else if (!ep->status.online || now - ep->last_reply >= REQUEST_US) { out->state = SLOT_UART_OFFLINE; }
    else if (ep->claimed) { out->state = SLOT_UART_BUSY; }
    else if (cmd.op == HEXCAN_SLOT_TX && !(ep->owned_mask & (1U << cmd.tx.bus_id))) {
        out->state = SLOT_UART_NOT_ARMED;
    }
    else {
        ep->claimed = true;
        if (!++ep->status.request_id) { ++ep->status.request_id; }
        ep->status.state = SLOT_UART_PENDING;
        ep->status.wire_status = 0;
        ep->command = cmd;
        ep->command_deadline = now + REQUEST_US;
        out->state = SLOT_UART_PENDING;
    }
    portEXIT_CRITICAL(&lock);
    if (out->state != SLOT_UART_PENDING) { return; }
    do {
        vTaskDelay(1);
        portENTER_CRITICAL(&lock);
        now = esp_timer_get_time();
        if (ep->status.state == SLOT_UART_PENDING && now >= ep->command_deadline) {
            ep->status.state = SLOT_UART_TIMEOUT;
            ep->status.mask_known = false;
            ep->owned_mask = 0;
        }
        *out = read_status(ep, now);
        if (out->state != SLOT_UART_PENDING) { ep->claimed = false; }
        portEXIT_CRITICAL(&lock);
    } while (out->state == SLOT_UART_PENDING);
}

static slot_spi_result_t transfer(endpoint_t *ep,const uint8_t *packet,size_t size,
                                  uint8_t *rx,size_t capacity,size_t *received)
{
    slot_spi_result_t result=slot_spi_frame(ep->name,packet,size,rx,capacity,received);
    int64_t now=esp_timer_get_time();
    if (result!=SLOT_SPI_ERROR) { ep->next_transfer=now+SPI_RETRY_US; }
    portENTER_CRITICAL(&lock);
    if (result==SLOT_SPI_ERROR) { initial_io_failed=true; }
    if (result==SLOT_SPI_DONE) {
        checked_ports|=(uint8_t)(1U<<ep->port);
        ++ep->gw.status.spi_blocks;
        ep->serviced_at=now;
    }
    portEXIT_CRITICAL(&lock);
    return result;
}

static void link_error(endpoint_t *ep, slot_uart_state_t error)
{
    portENTER_CRITICAL(&lock);
    gateway_lost(ep,esp_timer_get_time());
    ep->gw.op=0;
    ep->gw.status.supported=false;
    if (ep->ids.claimed) {
        ep->ids.pending = false;
        ep->ids.done = true;
        ep->ids.ok = false;
    }
    ep->status.online = false;
    ep->status.mask_known = false;
    ep->owned_mask = 0;
    if (ep->status.state == SLOT_UART_PENDING) { ep->status.state = error; }
    portEXIT_CRITICAL(&lock);
    ep->waiting = IDLE;
    ep->snapshot_seq = 0;
}

static bool poll_slot(endpoint_t *ep, int64_t now)
{
    uint8_t packet[HEXCAN_SLOT_PACKET];
    if (!++ep->sequence) { ++ep->sequence; }
    portENTER_CRITICAL(&lock);
    ep->command_id = ep->status.state == SLOT_UART_PENDING ? ep->status.request_id : 0;
    portEXIT_CRITICAL(&lock);
    size_t size = hexcan_slot_poll(ep->sequence, packet);
    size_t ignored;
    slot_spi_result_t sent = transfer(ep,packet,size,NULL,0,&ignored);
    if (sent==SLOT_SPI_BUSY) { return false; }
    if (sent==SLOT_SPI_DONE) {
        ep->waiting = SNAPSHOT;
        ep->response_poll_at = esp_timer_get_time() + IRQ_FALLBACK_US;
        ep->wire_deadline = now + RESPONSE_US;
    } else {
        link_error(ep, SLOT_UART_IO_ERROR);
    }
    ep->next_poll = now + POLL_US;
    return sent==SLOT_SPI_DONE;
}

static void gateway_pump(endpoint_t *ep)
{
    gateway_link_t *g=&ep->gw;
    portENTER_CRITICAL(&lock);
    bool live=!inhibited && !ep->borrowed && !ep->quarantine && g->sent_epoch==g->epoch &&
              esp_timer_get_time()<ep->wire_deadline;
    if (live) { g->pumping=true; }
    portEXIT_CRITICAL(&lock);
    if (!live) { ep->waiting=IDLE; return; }
    size_t ignored;
    slot_spi_result_t result=transfer(ep,g->output,g->size,NULL,0,&ignored);
    portENTER_CRITICAL(&lock);
    g->pumping=false;
    if (g->sent_epoch!=g->epoch || inhibited) {
        if (result==SLOT_SPI_DONE) { g->quiet_until=esp_timer_get_time()+GATEWAY_QUIET_US; }
        ep->waiting=IDLE;
    } else if (result==SLOT_SPI_DONE) {
        ep->waiting=GATEWAY_WAITING;
        ep->response_poll_at=esp_timer_get_time()+IRQ_FALLBACK_US;
    }
    portEXIT_CRITICAL(&lock);
    if (result==SLOT_SPI_ERROR) { link_error(ep,SLOT_UART_IO_ERROR); }
}

static void gateway_dispatch(endpoint_t *ep,int64_t now)
{
    gateway_link_t *g=&ep->gw;
    hexcan_gw_request_t req={.slot=(uint8_t)(ep->name-'A')};
    int64_t deadline=now+RESPONSE_US;
    portENTER_CRITICAL(&lock);
    uint32_t epoch=g->epoch;
    if (g->stop_pending && now>=g->quiet_until) { g->stop_pending=false; }
    if (!inhibited && !ep->borrowed && !ep->quarantine && !ep->claimed) {
        if (g->stop_pending) { req.op=HEXCAN_GW_STOP; g->stop_pending=false; }
        else if (g->applying) {
            req.op=HEXCAN_GW_APPLY; req.generation=g->desired; req.config=g->config;
            memcpy(req.filter, g->filters, sizeof(req.filter));
        } else if (g->status.active) {
            req.op=HEXCAN_GW_POLL; req.generation=g->desired;
            while (g->tx_since_poll<HEXCAN_GW_BATCH && g->count) {
                const gateway_item_t *item=&g->queue[g->head];
                g->head=(g->head+1)%GATEWAY_QUEUE_SIZE; --g->count;
                if (item->deadline<=now) { ++g->status.expired; ++g->status.dropped; continue; }
                g->route_start=item->deadline-REQUEST_US;
                req.op=item->op; req.dest=item->dest; req.frame=item->frame;
                if (item->deadline<deadline) { deadline=item->deadline; }
                break;
            }
            /* Service up to one complete incoming batch before collecting
             * another. Continuous transmitters still leave a POLL ticket. */
            if (req.op==HEXCAN_GW_POLL) { g->tx_since_poll=0; }
            else { ++g->tx_since_poll; }
        }
    }
    portEXIT_CRITICAL(&lock);
    if (!req.op) { return; }
    size_t n=hexcan_gw_encode(ep->sequence,ep->snapshot_seq,&req,g->output);
    if (!n) { link_error(ep,SLOT_UART_IO_ERROR); return; }
    portENTER_CRITICAL(&lock);
    bool current=g->epoch==epoch && !inhibited && !ep->borrowed;
    if (current) {
        g->sent_epoch=epoch; g->sent_gen=req.generation; g->op=req.op;
        g->size=n;
        ep->waiting=GATEWAY_SENDING; ep->wire_deadline=deadline;
    }
    portEXIT_CRITICAL(&lock);
    if (current) { gateway_pump(ep); }
}

/* Scheduled after the ordinary slot operation and limited to one short extra exchange. */
static void ids_dispatch(endpoint_t *ep)
{
    slot_ids_link_t *ids = &ep->ids;
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&lock);
    bool health = !ids->claimed && ep->gw.status.active && !ep->gw.count && !power_locked &&
                  now >= ids->health_due;
    bool ready = (health || (ids->pending && now < ids->deadline)) &&
                 !inhibited && !ep->claimed && !ep->borrowed && !ep->quarantine &&
                 !ep->gw.stop_pending && now >= ids->next_allowed;
    uint8_t port = ids->port;
    uint16_t cursor = ids->cursor;
    if (ready) {
        ids->pending = false;
        ids->reading_health = health;
        if (health) {
            ids->health_due = now + 10000000;
            ep->gw.status.health_valid = false;
        }
        ids->sent = ids->request;
        ids->next_allowed = now + IDS_INTERVAL_US;
        int64_t until = now + IDS_RESPONSE_US;
        ep->wire_deadline = health || until < ids->deadline ? until : ids->deadline;
    }
    portEXIT_CRITICAL(&lock);
    if (ready) {
        ids->size = health ? hexcan_health_request(ep->sequence, ep->snapshot_seq, ids->output) :
                             hexcan_ids_request(ep->sequence, ep->snapshot_seq, port, cursor, ids->output);
        ep->waiting = ids->size ? IDS_SENDING : IDLE;
    }
}

static void ids_finish(endpoint_t *ep, const hexcan_ids_page_t *page)
{
    slot_ids_link_t *ids = &ep->ids;
    portENTER_CRITICAL(&lock);
    if (!ids->reading_health && ids->claimed && ids->sent == ids->request) {
        ids->done = true;
        ids->ok = page && !inhibited && !ep->borrowed && !ep->quarantine &&
                   esp_timer_get_time() < ids->deadline;
        if (ids->ok) { ids->page = *page; }
    }
    portEXIT_CRITICAL(&lock);
    ep->waiting = IDLE;
}

static bool gateway_modes_match(endpoint_t *ep,const hexcan_gw_result_t *reply)
{
    if (reply->filters_active != hexcan_gw_filters_enabled(ep->gw.filters)) { return false; }
    size_t base=reply->slot*3U;
    for (size_t i=0;i<3;++i) {
        const hexcan_gw_port_t *want=&ep->gw.config.port[base+i];
        const hexcan_gw_status_t *got=&reply->port[i];
        if (got->mode!=want->mode || got->state==HEXCAN_GW_FAULT || got->state==HEXCAN_GW_OFFLINE ||
            (want->format!=HEXCAN_GW_FORMAT_AUTO && got->format!=want->format) ||
            (want->mode==HEXCAN_GW_RW && got->state!=HEXCAN_GW_LOCKED) ||
            (want->nominal_bps && got->state==HEXCAN_GW_LOCKED && got->nominal_bps!=want->nominal_bps) ||
            (want->data_bps && got->state==HEXCAN_GW_LOCKED && got->data_bps!=want->data_bps)) { return false; }
    }
    return true;
}

static void gateway_result(endpoint_t *ep,const canview_wire_view_t *view)
{
    gateway_link_t *g=&ep->gw;
    hexcan_gw_result_t reply;
    if (!hexcan_gw_accept(view,ep->sequence,ep->snapshot_seq,g->op,&reply) ||
        reply.slot!=(uint8_t)(ep->name-'A')) { return; }
    portENTER_CRITICAL(&lock);
    int64_t now=esp_timer_get_time();
    bool current=!inhibited && !ep->borrowed && !ep->quarantine && g->sent_epoch==g->epoch &&
                 now<ep->wire_deadline && g->op!=HEXCAN_GW_STOP;
    if (current) { g->status.supported=true; }
    bool tx=g->op==HEXCAN_GW_TX || g->op==HEXCAN_GW_SEND;
    bool ok=current && g->desired==g->sent_gen && reply.generation==g->desired &&
        (tx ? (reply.status==HEXCAN_GW_QUEUED || reply.status==HEXCAN_GW_REFUSED || reply.status==HEXCAN_GW_BUSY) :
              reply.status==HEXCAN_GW_OK) && gateway_modes_match(ep,&reply);
    if (current && tx) {
        if (ok && reply.status==HEXCAN_GW_QUEUED) {
            ++g->status.accepted;
            if (g->op == HEXCAN_GW_TX) {
                unsigned bucket = 0;
                while (bucket < 7 && now - g->route_start > (500LL << bucket)) { ++bucket; }
                ++g->status.route_us[bucket];
            }
        }
        else { ++g->status.refused; }
    }
    g->op=0;
    if (ok) {
        g->status.active=true;
        g->status.generation=reply.generation;
        memcpy(g->status.port,reply.port,sizeof(reply.port));
        g->status.filters_active = reply.filters_active;
        memcpy(g->status.filtered, reply.filtered, sizeof(reply.filtered));
        g->last_result=now;
        g->applying=false;
    } else if (current) { gateway_lost(ep,now); }
    slot_gateway_frame_fn receive=gateway_consumer;
    portEXIT_CRITICAL(&lock);
    ep->waiting=IDLE;
    for (size_t i=0;ok && receive && i<reply.count;++i) {
        const hexcan_gw_frame_t *frame=&reply.frames[i];
        if (frame->port/3U==reply.slot && hexcan_gw_frame_valid(frame)) {
            receive(ep->name,reply.generation,frame);
        }
    }
    if (ok) { ids_dispatch(ep); }
}

static void on_snapshot(endpoint_t *ep, const canview_wire_view_t *view)
{
    canview_wire_can_batch_t batch;
    bool loopback;
    if (!hexcan_slot_accept(view, ep->sequence, &loopback, &batch)) { return; }
    uint32_t expected = ep->snapshot_seq == UINT32_MAX ? 1U : ep->snapshot_seq + 1U;
    if (ep->snapshot_seq && view->header.sequence != expected) {
        /* A restarted STM seeds a new snapshot counter. No intent crosses that boundary. */
        link_error(ep, SLOT_UART_OFFLINE);
    }
    ep->snapshot_seq = view->header.sequence;
    ep->waiting = IDLE;
    portENTER_CRITICAL(&lock);
    int64_t now = esp_timer_get_time();
    ep->last_reply = now;
    ep->seen = true;
    ep->status.online = !inhibited;
    bool dispatch = !inhibited && ep->status.state == SLOT_UART_PENDING &&
                    ep->status.request_id == ep->command_id && now < ep->command_deadline;
    hexcan_slot_command_t command = ep->command;
    int64_t deadline = ep->command_deadline;
    if (dispatch && command.op == HEXCAN_SLOT_TX && !(ep->owned_mask & (1U << command.tx.bus_id))) {
        ep->status.state = SLOT_UART_NOT_ARMED;
        dispatch = false;
    }
    if (!dispatch && !inhibited && ep->owned_mask && !ep->command_id && now >= ep->next_check) {
        /* Renew only an explicit local SET acknowledged on this uninterrupted link. */
        command = (hexcan_slot_command_t){.op=HEXCAN_SLOT_GET_MODE};
        deadline = now + RESPONSE_US;
        dispatch = true;
    }
    portEXIT_CRITICAL(&lock);
    if (dispatch) {
        ep->expected_op=command.op;
        ep->control_size=hexcan_slot_command_encode(ep->sequence,ep->snapshot_seq,&command,ep->control);
        ep->wire_deadline=now+RESPONSE_US<deadline ? now+RESPONSE_US : deadline;
        if (ep->control_size) { ep->waiting=CONTROL_SENDING; }
        else { link_error(ep,SLOT_UART_IO_ERROR); }
    }
    if (!dispatch) {
        gateway_dispatch(ep,now);
        if (ep->waiting == IDLE) { ids_dispatch(ep); }
    }
    consumer(ep->name, loopback, &batch);
}

static void on_result(endpoint_t *ep, const canview_wire_view_t *view)
{
    hexcan_slot_result_t result;
    if (!hexcan_slot_result_accept(view, ep->sequence, ep->snapshot_seq, ep->expected_op, &result)) { return; }
    portENTER_CRITICAL(&lock);
    int64_t now = esp_timer_get_time();
    bool local = ep->status.state == SLOT_UART_PENDING && ep->status.request_id == ep->command_id &&
                 now < ep->command_deadline;
    bool maintenance = !ep->command_id && ep->owned_mask;
    if (!inhibited && (local || maintenance) && now < ep->wire_deadline) {
        if (local) {
            ep->status.state = SLOT_UART_REPLIED;
            ep->status.wire_status = result.status;
            if (result.op == HEXCAN_SLOT_SET_MODE) {
                ep->owned_mask = result.status == HEXCAN_SLOT_OK && result.rw_mask == ep->command.rw_mask
                                 ? result.rw_mask : 0;
            }
        }
        if (result.status == HEXCAN_SLOT_FAULT || ep->owned_mask != result.rw_mask) { ep->owned_mask = 0; }
        ep->status.rw_mask = result.rw_mask;
        ep->status.mask_known = result.status != HEXCAN_SLOT_FAULT;
        ep->mask_observed = now;
        ep->next_check = now + RW_CHECK_US;
    }
    portEXIT_CRITICAL(&lock);
    ep->waiting = IDLE;
}

static bool waiting_for_response(const endpoint_t *ep)
{
    return ep->waiting==SNAPSHOT || ep->waiting==RESULT || ep->waiting==GATEWAY_WAITING ||
           ep->waiting==IDS_WAITING;
}

static void service_slot(endpoint_t *ep)
{
    portENTER_CRITICAL(&lock);
    bool park = ep->borrowed;
    if (park) { ep->parked = true; }
    park = park || ep->quarantine;
    portEXIT_CRITICAL(&lock);
    if (park) { return; }
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&lock);
    bool stale = ep->status.online && now - ep->last_reply >= REQUEST_US;
    portEXIT_CRITICAL(&lock);
    if ((ep->waiting == IDS_SENDING || ep->waiting == IDS_WAITING) && now >= ep->wire_deadline) {
        ids_finish(ep, NULL);
    }
    if (stale || (ep->waiting != IDLE && now >= ep->wire_deadline)) { link_error(ep, SLOT_UART_TIMEOUT); }
    if (now<ep->next_transfer) { return; }
    if (ep->waiting == IDS_SENDING) {
        size_t ignored;
        slot_spi_result_t tx = transfer(ep, ep->ids.output, ep->ids.size, NULL, 0, &ignored);
        if (tx == SLOT_SPI_ERROR) { link_error(ep, SLOT_UART_IO_ERROR); }
        else if (tx == SLOT_SPI_DONE) {
            ep->waiting = IDS_WAITING;
            ep->response_poll_at = esp_timer_get_time() + IRQ_FALLBACK_US;
        }
        return;
    }
    if (ep->waiting==GATEWAY_SENDING) { gateway_pump(ep); }
    if (ep->waiting==CONTROL_SENDING) {
        portENTER_CRITICAL(&lock);
        bool live=!inhibited && !ep->borrowed && !ep->quarantine && now<ep->wire_deadline &&
            (ep->command_id ? ep->status.state==SLOT_UART_PENDING && ep->status.request_id==ep->command_id :
                              ep->owned_mask!=0);
        portEXIT_CRITICAL(&lock);
        if (!live) { ep->waiting=IDLE; return; }
        size_t ignored;
        slot_spi_result_t tx=transfer(ep,ep->control,ep->control_size,NULL,0,&ignored);
        if (tx==SLOT_SPI_ERROR) { link_error(ep,SLOT_UART_IO_ERROR); }
        else if (tx==SLOT_SPI_DONE) {
            ep->waiting=RESULT;
            ep->response_poll_at=esp_timer_get_time()+IRQ_FALLBACK_US;
        }
        return;
    }
    if (ep->waiting==IDLE && now>=ep->next_poll) { (void)poll_slot(ep,now); return; }
    if (!waiting_for_response(ep)) { return; }
    if (now < ep->response_poll_at && !slot_board_irq_asserted(ep->name)) { return; }
    uint8_t input[HEXCAN_SPI_PAYLOAD];
    size_t count=0;
    slot_spi_result_t tx=transfer(ep,NULL,0,input,sizeof(input),&count);
    if (tx==SLOT_SPI_ERROR) { link_error(ep,SLOT_UART_IO_ERROR); return; }
    if (tx==SLOT_SPI_DONE) { ep->response_poll_at=esp_timer_get_time()+IRQ_FALLBACK_US; }
    if (!count) { return; }
    /* A DMA block has exactly one whole COBS packet. Never join separate blocks. */
    (void)canview_uart_stream_reset(&ep->parser);
    for (size_t i=0;i<count;++i) {
        canview_wire_view_t view;
        if (canview_uart_stream_feed(&ep->parser, input[i], &view) != CANVIEW_OK ||
            esp_timer_get_time() >= ep->wire_deadline) { continue; }
        if (ep->waiting == SNAPSHOT) { on_snapshot(ep, &view); }
        else if (ep->waiting == RESULT) { on_result(ep, &view); }
        else if (ep->waiting == GATEWAY_WAITING) { gateway_result(ep,&view); }
        else if (ep->waiting == IDS_WAITING) {
            if (ep->ids.reading_health) {
                hexcan_slot_health_t health;
                if (hexcan_health_accept(&view, ep->sequence, ep->snapshot_seq, &health)) {
                    portENTER_CRITICAL(&lock);
                    if (ep->gw.status.active && ep->gw.status.generation == health.generation) {
                        ep->gw.status.health = health;
                        ep->gw.status.health_valid = true;
                    }
                    portEXIT_CRITICAL(&lock);
                    ids_finish(ep, NULL);
                }
                continue;
            }
            hexcan_ids_page_t page;
            portENTER_CRITICAL(&lock);
            uint8_t port = ep->ids.port;
            uint16_t cursor = ep->ids.cursor;
            portEXIT_CRITICAL(&lock);
            if (hexcan_ids_accept(&view,ep->sequence,ep->snapshot_seq,port,cursor,&page)) { ids_finish(ep,&page); }
        }
    }
}

/* Called after a service pass. Arm the edge before sampling the level so a
 * reply already Low and an edge concurrent with entering the wait both work. */
static int64_t slot_wake_at(endpoint_t *ep)
{
    portENTER_CRITICAL(&lock);
    bool parked=ep->borrowed || ep->quarantine;
    int64_t stale_at=ep->status.online ? ep->last_reply+REQUEST_US : INT64_MAX;
    portEXIT_CRITICAL(&lock);
    bool response=!parked && waiting_for_response(ep);
    slot_board_irq_watch(ep->name,response);
    if (parked) { return INT64_MAX; }

    int64_t next=ep->next_transfer;
    if (ep->waiting==IDLE && next<ep->next_poll) { next=ep->next_poll; }
    if (response && !slot_board_irq_asserted(ep->name) && next<ep->response_poll_at) {
        next=ep->response_poll_at;
    }
    if (ep->waiting!=IDLE && ep->wire_deadline<next) { next=ep->wire_deadline; }
    return stale_at<next ? stale_at : next;
}

static TickType_t worker_wait_ticks(void)
{
    int64_t until=esp_timer_get_time()+WORKER_IDLE_US;
    for (size_t i=0; i<ENDPOINTS; ++i) {
        int64_t due=slot_wake_at(&endpoints[i]);
        if (due<until) { until=due; }
    }
    int64_t us=until-esp_timer_get_time();
    const int64_t tick_us=1000000/configTICK_RATE_HZ;
    return us>0 ? (TickType_t)((us+tick_us-1)/tick_us) : 1;
}

static void poll_worker(void *unused)
{
    (void)unused;
    slot_inventory_t previous = {0};
    hexcan_watchdog_subscribe();
    unsigned slots = 0, irq_streak = 0;
    for (size_t i = 0; i < ENDPOINTS; ++i) { slots |= 1U << endpoints[i].port; }
    if (!slot_board_irq_start(slots)) { hexcan_diag_info("slot-spi", "IRQ unavailable; using polling"); }
    for (;;) {
        portENTER_CRITICAL(&lock);
        bool stop = inhibited;
        portEXIT_CRITICAL(&lock);
        if (stop) {
            slot_board_irq_stop();
            hexcan_watchdog_unsubscribe();
            vTaskDelete(NULL);
            return;
        }
        if (park_power_service()) {
            hexcan_watchdog_feed();
            /* A stuck or chattering input cannot starve the idle task. An
             * actual WUP stays Low until verified resume. */
            if (ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(20))) { vTaskDelay(1); }
            continue;
        }
        for (size_t i = 0; i < ENDPOINTS; i++) { service_slot(&endpoints[i]); }
        slot_inventory_t inventory = slot_uart_inventory();
        if (inventory.a != previous.a || inventory.b != previous.b) {
            hexcan_diag_info("slot", "addons=%u A=%s B=%s", inventory.count,
                             slot_presence_name(inventory.a), slot_presence_name(inventory.b));
            previous = inventory;
        }
        hexcan_watchdog_feed();
        if (!ulTaskNotifyTake(pdTRUE, worker_wait_ticks())) { irq_streak = 0; }
        else if (++irq_streak == 2U) {
            irq_streak = 0;
            /* A bouncing input cannot keep the worker runnable every tick. */
            vTaskDelay(1);
        }
    }
}

bool slot_uart_local_ready(void)
{
    uint8_t required = 0;
    for (size_t i = 0; i < ENDPOINTS; i++) { required |= (uint8_t)(1U << endpoints[i].port); }
#ifdef CONFIG_HEXCAN_PARK_POWER
    int64_t deadline = esp_timer_get_time() + 2500000;
#else
    int64_t deadline = esp_timer_get_time() + 200000;
#endif
    do {
        portENTER_CRITICAL(&lock);
        bool failed = initial_io_failed || inhibited;
        bool ready = checked_ports == required;
        int64_t now = esp_timer_get_time();
        for (size_t i = 0; ready && i < ENDPOINTS; i++) {
            ready = endpoints[i].serviced_at > 0 && now - endpoints[i].serviced_at < REQUEST_US;
        }
        portEXIT_CRITICAL(&lock);
        if (failed || ready) { return ready && !failed; }
        vTaskDelay(1);
    } while (esp_timer_get_time() < deadline);
    return false;
}

static void inhibit_slots_locked(void)
{
    inhibited = true;
    for (size_t i = 0; i < ENDPOINTS; i++) {
        endpoint_t *ep = &endpoints[i];
        gateway_disarm(ep,esp_timer_get_time());
        ep->status.online = false;
        ep->status.mask_known = false;
        ep->owned_mask = 0;
        ep->status.state = SLOT_UART_INHIBITED;
    }
}

static void inhibit_slots(void)
{
    portENTER_CRITICAL(&lock);
    inhibit_slots_locked();
    portEXIT_CRITICAL(&lock);
}

bool slot_uart_ota_inhibit(void)
{
    portENTER_CRITICAL(&lock);
    bool allowed=!power_locked;
    if (allowed) { inhibit_slots_locked(); }
    portEXIT_CRITICAL(&lock);
    return allowed && hold_both();
}

#ifdef CONFIG_HEXCAN_PARK_POWER
bool slot_uart_power_begin(void)
{
    portENTER_CRITICAL(&lock);
    bool allowed=!inhibited;
    for (size_t i=0; allowed && i<ENDPOINTS; ++i) {
        const endpoint_t *ep=&endpoints[i];
        allowed=!ep->borrowed && !ep->quarantine;
    }
    if (allowed) {
        power_locked=true;
        power_recovery=false;
        int64_t now=esp_timer_get_time();
        for (size_t i=0; i<ENDPOINTS; ++i) {
            endpoint_t *ep=&endpoints[i];
            gateway_disarm(ep,now);
            ep->owned_mask=0;
            ep->status.online=ep->status.mask_known=false;
            ep->status.state=SLOT_UART_INHIBITED;
            ep->ids.pending=ep->ids.ok=false;
            ep->ids.done=true;
            ep->waiting=IDLE;
            ep->snapshot_seq=0;
        }
    }
    portEXIT_CRITICAL(&lock);
    return allowed;
}

/* The park worker stays off SPI until maintenance releases its lease.
 * A concurrent borrower cannot access it until the worker sets parked. */
bool slot_uart_power_can_restore(void)
{
    portENTER_CRITICAL(&lock);
    bool available=!inhibited;
    power_recovery=available;
    for (size_t i=0; i<ENDPOINTS; ++i) {
        endpoint_t *ep=&endpoints[i];
        if (ep->borrowed) {
            ep->parked=true;
            available=false;
        }
    }
    portEXIT_CRITICAL(&lock);
    return available;
}

bool slot_uart_power_end(void)
{
    int64_t now=esp_timer_get_time();
    portENTER_CRITICAL(&lock);
    bool available=!inhibited;
    for (size_t i=0; available && i<ENDPOINTS; ++i) {
        available=!endpoints[i].borrowed && !endpoints[i].quarantine;
    }
    for (size_t i=0; available && i<ENDPOINTS; ++i) {
        endpoint_t *ep=&endpoints[i];
        ep->next_poll=0;
        ep->last_reply=now;
        ep->seen=false;
        ep->gw.stop_pending=false;
        ep->gw.quiet_until=0;
    }
    if (available) { power_locked=power_recovery=false; }
    portEXIT_CRITICAL(&lock);
    return available;
}
#endif

bool slot_uart_inhibit(void)
{
    inhibit_slots();
    return hold_both();
}

bool slot_uart_start(slot_batch_fn consume)
{
    if (!consume) { return false; }
    consumer=consume;
    if (!slot_spi_bus_start()) { goto fail; }
    hexcan_diag_info("slot-spi","SPI2 mode=0 app=20000kHz rom=8000kHz");
    for (size_t i=0;i<ENDPOINTS;++i) {
        endpoint_t *ep=&endpoints[i];
        ep->sequence = esp_random();
        if (canview_uart_stream_reset(&ep->parser) != CANVIEW_OK) { goto fail; }
    }
    if (!slot_board_lock()) { goto fail; }
    portENTER_CRITICAL(&lock);
    bool ready = !inhibited;
    portEXIT_CRITICAL(&lock);
    for (size_t i = 0; ready && i < ENDPOINTS; i++) {
        endpoints[i].last_reply = esp_timer_get_time();
        ready = slot_board_reset(endpoints[i].name, false);
    }
    portENTER_CRITICAL(&lock);
    ready = ready && !inhibited;
    polling_started = ready;
    portEXIT_CRITICAL(&lock);
    slot_board_unlock();
    if (ready && xTaskCreate(poll_worker, "slot-spi", 7168, NULL, 4, NULL) == pdPASS) { return true; }
fail:
    (void)slot_uart_inhibit();
    slot_spi_bus_close();
    return false;
}
#else
void slot_uart_gateway_listen(slot_gateway_frame_fn fn) { (void)fn; }
bool slot_uart_gateway_status(char slot,slot_gateway_status_t *out)
{ (void)slot; if (out) { *out=(slot_gateway_status_t){0}; } return false; }
bool slot_uart_gateway_ids(uint8_t port,uint16_t cursor,hexcan_ids_page_t *out)
{ (void)port; (void)cursor; (void)out; return false; }
bool slot_uart_gateway_apply(char slot,uint32_t gen,const hexcan_gw_config_t *cfg,
                             const hexcan_gw_filter_t filters[HEXCAN_GW_SLOT_PORTS],slot_gateway_status_t *out)
{ (void)gen; (void)cfg; (void)filters; return slot_uart_gateway_status(slot,out); }
bool slot_uart_gateway_forward(char s,char d,uint8_t p,uint32_t g,const hexcan_gw_frame_t *f)
{ (void)s; (void)d; (void)p; (void)g; (void)f; return false; }
bool slot_uart_gateway_send(uint32_t g,const hexcan_gw_frame_t *f) { (void)g; (void)f; return false; }
void slot_uart_gateway_stop(void) {}
void slot_uart_gateway_stop_slot(char slot) { (void)slot; }
bool slot_maintenance_acquire(char slot, slot_maintenance_t *out) { (void)slot; (void)out; return false; }
bool slot_maintenance_active(const slot_maintenance_t *lease) { (void)lease; return false; }
bool slot_maintenance_boot0(const slot_maintenance_t *lease, bool high) { (void)lease; (void)high; return false; }
void slot_maintenance_quarantine(const slot_maintenance_t *lease, bool hold) { (void)lease; (void)hold; }
bool slot_maintenance_reset(const slot_maintenance_t *lease, bool asserted) { (void)lease; (void)asserted; return false; }
void slot_maintenance_release(const slot_maintenance_t *lease, bool restarted) { (void)lease; (void)restarted; }
slot_inventory_t slot_uart_inventory(void) { return (slot_inventory_t){0}; }
bool slot_uart_start(slot_batch_fn consume) { (void)consume; return true; }
bool slot_uart_local_ready(void) { return true; }
bool slot_uart_inhibit(void) { return hold_both(); }
bool slot_uart_ota_inhibit(void) { return slot_uart_inhibit(); }
bool slot_uart_status(char slot, slot_uart_status_t *out)
{
    (void)slot;
    if (out) { *out = (slot_uart_status_t){.state=SLOT_UART_OFFLINE}; }
    return false;
}
void slot_uart_control(char slot, const slot_uart_request_t *request, slot_uart_status_t *out)
{
    (void)request;
    (void)slot_uart_status(slot, out);
}
#endif

const char *slot_presence_name(slot_presence_t state)
{
    switch (state) {
    case SLOT_DISABLED: return "DISABLED";
    case SLOT_PROBING: return "PROBING";
    case SLOT_ONLINE: return "ONLINE";
    case SLOT_NO_REPLY: return "NO_REPLY";
    case SLOT_INHIBITED: return "INHIBITED";
    case SLOT_MAINTENANCE: return "MAINTENANCE";
    }
    return "UNKNOWN";
}
