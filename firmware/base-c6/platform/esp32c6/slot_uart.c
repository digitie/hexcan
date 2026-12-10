#include "slot_uart.h"
#include "slot_maintenance.h"
#include "slot_recovery.h"
#include "sdkconfig.h"
#include "driver/gpio.h"
#include "slot_boot_pins.h"

bool slot_maintenance_has_boot0(char slot) { return slot_boot_gpio(slot)>=0; }

bool slot_uart_hold_at_boot(void)
{
    /* A CPU-only reset can retain GPIO outputs from a different slot profile. */
    static const gpio_num_t reset_pins[] = {GPIO_NUM_3, GPIO_NUM_14};
    bool ok = true;
    for (size_t i = 0; i < sizeof(reset_pins) / sizeof(reset_pins[0]); i++) {
        if (gpio_set_level(reset_pins[i], 0) != ESP_OK ||
            gpio_set_direction(reset_pins[i], GPIO_MODE_OUTPUT) != ESP_OK) { ok = false; }
    }
    for (char slot='A';slot<='B';++slot) {
        int pin=slot_boot_gpio(slot);
        if (pin>=0 && (gpio_set_level(pin,0)!=ESP_OK ||
                       gpio_set_direction(pin,GPIO_MODE_OUTPUT)!=ESP_OK)) { ok=false; }
    }
    return ok;
}

#if defined(CONFIG_HEXCAN_SLOT_A) || defined(CONFIG_HEXCAN_SLOT_B) || defined(CONFIG_HEXCAN_SLOT_DUAL)
#include "driver/uart.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hexcan_ota.h"
#include "hexcan_watchdog.h"

#define RESPONSE_US 50000
#define REQUEST_US 100000
#define POLL_US 10000
#define RW_CHECK_US 60000
#define PRESENCE_TIMEOUT_US 1000000

#if defined(CONFIG_HEXCAN_SLOT_DUAL) && (!defined(CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG) || !defined(CONFIG_ESP_CONSOLE_SECONDARY_NONE))
#error Dual slot mode requires J104 USB Serial/JTAG as the sole runtime console
#endif

typedef struct {
    char name;
    uart_port_t port;
    gpio_num_t tx, rx, rts, cts, reset_n;
    /* Owned by the UART task after startup. */
    canview_uart_stream_t parser;
    enum { IDLE, SNAPSHOT, RESULT } waiting;
    uint32_t sequence, snapshot_seq, command_id;
    uint8_t expected_op;
    int64_t wire_deadline, next_poll, next_check;
    bool installed;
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
} endpoint_t;

static endpoint_t endpoints[] = {
#if defined(CONFIG_HEXCAN_SLOT_A) || defined(CONFIG_HEXCAN_SLOT_DUAL)
    {.name='A', .port=UART_NUM_1, .tx=6, .rx=7, .rts=18, .cts=19, .reset_n=GPIO_NUM_3},
#endif
#if defined(CONFIG_HEXCAN_SLOT_B)
    {.name='B', .port=UART_NUM_1, .tx=20, .rx=21, .rts=22, .cts=23, .reset_n=GPIO_NUM_14},
#elif defined(CONFIG_HEXCAN_SLOT_DUAL)
    {.name='B', .port=UART_NUM_0, .tx=20, .rx=21, .rts=22, .cts=23, .reset_n=GPIO_NUM_14},
#endif
};
#define ENDPOINTS (sizeof(endpoints) / sizeof(endpoints[0]))
static slot_batch_fn consumer;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static bool inhibited;
/* Shared startup diagnostics. A missing STM reply is independent of local UART I/O. */
static uint8_t checked_ports;
static bool initial_io_failed;
static bool polling_started;

/* The physical UART identifies the slot. Keep a separate observation window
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

bool slot_maintenance_acquire(char slot, slot_maintenance_t *out)
{
    endpoint_t *ep = find_slot(slot);
    if (!ep || !out || slot_recovery_trial_readonly()) { return false; }
    portENTER_CRITICAL(&lock);
    bool available = polling_started && !inhibited && !ep->borrowed && !ep->claimed && !ep->owned_mask;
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

bool slot_maintenance_reset(const slot_maintenance_t *lease, bool asserted)
{
    endpoint_t *ep = lease ? find_slot(lease->slot) : NULL;
    if (!ep) { return false; }
    portENTER_CRITICAL(&lock);
    bool active = !inhibited && ep->borrowed && ep->parked && ep->borrow_id == lease->id;
    bool ok = active && gpio_set_level(ep->reset_n, asserted ? 0 : 1) == ESP_OK;
    portEXIT_CRITICAL(&lock);
    return ok;
}

bool slot_maintenance_boot0(const slot_maintenance_t *lease, bool high)
{
    endpoint_t *ep=lease ? find_slot(lease->slot) : NULL;
    int pin=ep ? slot_boot_gpio(lease->slot) : -1;
    if (pin<0) { return false; }
    portENTER_CRITICAL(&lock);
    bool ok=!inhibited && ep->borrowed && ep->parked && ep->borrow_id==lease->id &&
            gpio_set_level(pin,high ? 1 : 0)==ESP_OK;
    portEXIT_CRITICAL(&lock);
    return ok;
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
    portENTER_CRITICAL(&lock);
    if (ep->borrowed && ep->parked && ep->borrow_id == lease->id) {
        (void)canview_uart_stream_reset(&ep->parser);
        ep->waiting = IDLE;
        ep->snapshot_seq = 0;
        ep->next_poll = 0;
        if (target_restarted) {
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
    if (inhibited || ep->quarantine) { out->state = SLOT_UART_INHIBITED; }
    else if (ep->borrowed) { out->state = SLOT_UART_BUSY; }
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

static bool write_packet(endpoint_t *ep, uint8_t *packet, size_t size)
{
    /* packet[0] is the resynchronization delimiter after any partial FIFO write. */
    if (!size) { return false; }
    int written = uart_tx_chars(ep->port, (const char *)packet, size + 1);
    if (written < 0) {
        portENTER_CRITICAL(&lock);
        initial_io_failed = true;
        portEXIT_CRITICAL(&lock);
    }
    return written == (int)(size + 1);
}

static void link_error(endpoint_t *ep, slot_uart_state_t error)
{
    portENTER_CRITICAL(&lock);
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
    uint8_t packet[HEXCAN_SLOT_PACKET + 1] = {0};
    if (!++ep->sequence) { ++ep->sequence; }
    portENTER_CRITICAL(&lock);
    ep->command_id = ep->status.state == SLOT_UART_PENDING ? ep->status.request_id : 0;
    portEXIT_CRITICAL(&lock);
    size_t size = hexcan_slot_poll(ep->sequence, packet + 1);
    bool sent = write_packet(ep, packet, size);
    if (sent) {
        ep->waiting = SNAPSHOT;
        ep->wire_deadline = now + RESPONSE_US;
    } else {
        link_error(ep, SLOT_UART_IO_ERROR);
    }
    ep->next_poll = now + POLL_US;
    return sent;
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
        uint8_t packet[HEXCAN_SLOT_PACKET + 1] = {0};
        ep->expected_op = command.op;
        size_t size = hexcan_slot_command_encode(ep->sequence, ep->snapshot_seq, &command, packet + 1);
        if (esp_timer_get_time() < deadline && write_packet(ep, packet, size)) {
            ep->waiting = RESULT;
            ep->wire_deadline = now + RESPONSE_US < deadline ? now + RESPONSE_US : deadline;
        } else {
            link_error(ep, SLOT_UART_IO_ERROR);
        }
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
    if (stale || (ep->waiting != IDLE && now >= ep->wire_deadline)) { link_error(ep, SLOT_UART_TIMEOUT); }
    bool polled = ep->waiting == IDLE && now >= ep->next_poll;
    bool sent = polled && poll_slot(ep, now);
    uint8_t input[256];
    int count = uart_read_bytes(ep->port, input, sizeof(input), 0);
    if (polled || count < 0) {
        uint8_t bit = (uint8_t)(1U << ep->port);
        portENTER_CRITICAL(&lock);
        if (count < 0 || (!sent && !(checked_ports & bit))) { initial_io_failed = true; }
        else if (sent) { checked_ports |= bit; }
        portEXIT_CRITICAL(&lock);
    }
    if (count < 0) { link_error(ep, SLOT_UART_IO_ERROR); return; }
    for (int i = 0; i < count; i++) {
        canview_wire_view_t view;
        if (canview_uart_stream_feed(&ep->parser, input[i], &view) != CANVIEW_OK ||
            esp_timer_get_time() >= ep->wire_deadline) { continue; }
        if (ep->waiting == SNAPSHOT) { on_snapshot(ep, &view); }
        else if (ep->waiting == RESULT) { on_result(ep, &view); }
    }
    portENTER_CRITICAL(&lock);
    ep->serviced_at = esp_timer_get_time();
    portEXIT_CRITICAL(&lock);
}

static void poll_worker(void *unused)
{
    (void)unused;
    slot_inventory_t previous = {0};
    hexcan_watchdog_subscribe();
    for (;;) {
        portENTER_CRITICAL(&lock);
        bool stop = inhibited;
        portEXIT_CRITICAL(&lock);
        if (stop) {
            hexcan_watchdog_unsubscribe();
            vTaskDelete(NULL);
            return;
        }
        for (size_t i = 0; i < ENDPOINTS; i++) { service_slot(&endpoints[i]); }
        slot_inventory_t inventory = slot_uart_inventory();
        if (inventory.a != previous.a || inventory.b != previous.b) {
            hexcan_diag_info("slot", "addons=%u A=%s B=%s", inventory.count,
                             slot_presence_name(inventory.a), slot_presence_name(inventory.b));
            previous = inventory;
        }
        hexcan_watchdog_feed();
        vTaskDelay(1);
    }
}

bool slot_uart_local_ready(void)
{
    uint8_t required = 0;
    for (size_t i = 0; i < ENDPOINTS; i++) { required |= (uint8_t)(1U << endpoints[i].port); }
    int64_t deadline = esp_timer_get_time() + 200000;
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

bool slot_uart_inhibit(void)
{
    bool ok = true;
    portENTER_CRITICAL(&lock);
    inhibited = true;
    for (size_t i = 0; i < ENDPOINTS; i++) {
        endpoint_t *ep = &endpoints[i];
        if (gpio_set_level(ep->reset_n, 0) != ESP_OK) { ok = false; }
        ep->status.online = false;
        ep->status.mask_known = false;
        ep->owned_mask = 0;
        ep->status.state = SLOT_UART_INHIBITED;
    }
    portEXIT_CRITICAL(&lock);
    /* Also hold the inactive slot, including updates entered before UART startup. */
    return slot_uart_hold_at_boot() && ok;
}

bool slot_uart_start(slot_batch_fn consume)
{
    const uart_config_t config = {.baud_rate=1000000, .data_bits=UART_DATA_8_BITS,
        .parity=UART_PARITY_DISABLE, .stop_bits=UART_STOP_BITS_1, .flow_ctrl=UART_HW_FLOWCTRL_CTS_RTS,
        .rx_flow_ctrl_thresh=64, .source_clk=UART_SCLK_DEFAULT};
    if (!consume) { return false; }
    consumer = consume;
    for (size_t i = 0; i < ENDPOINTS; i++) {
        endpoint_t *ep = &endpoints[i];
        if (gpio_set_level(ep->reset_n, 0) != ESP_OK || gpio_set_direction(ep->reset_n, GPIO_MODE_OUTPUT) != ESP_OK ||
            uart_param_config(ep->port, &config) != ESP_OK ||
            uart_set_pin(ep->port, ep->tx, ep->rx, ep->rts, ep->cts) != ESP_OK ||
            uart_driver_install(ep->port, 2048, 0, 0, NULL, 0) != ESP_OK) { goto fail; }
        ep->installed = true;
        ep->sequence = esp_random();
        if (canview_uart_stream_reset(&ep->parser) != CANVIEW_OK) { goto fail; }
    }
    portENTER_CRITICAL(&lock);
    bool ready = !inhibited;
    for (size_t i = 0; ready && i < ENDPOINTS; i++) {
        endpoints[i].last_reply = esp_timer_get_time();
        ready = gpio_set_level(endpoints[i].reset_n, 1) == ESP_OK;
    }
    polling_started = ready;
    portEXIT_CRITICAL(&lock);
    if (ready && xTaskCreate(poll_worker, "slot-uart", 6144, NULL, 4, NULL) == pdPASS) { return true; }
fail:
    (void)slot_uart_inhibit();
    for (size_t i = 0; i < ENDPOINTS; i++) {
        if (endpoints[i].installed) { (void)uart_driver_delete(endpoints[i].port); }
    }
    return false;
}
#else
bool slot_maintenance_acquire(char slot, slot_maintenance_t *out) { (void)slot; (void)out; return false; }
bool slot_maintenance_active(const slot_maintenance_t *lease) { (void)lease; return false; }
bool slot_maintenance_boot0(const slot_maintenance_t *lease, bool high) { (void)lease; (void)high; return false; }
void slot_maintenance_quarantine(const slot_maintenance_t *lease, bool hold) { (void)lease; (void)hold; }
bool slot_maintenance_reset(const slot_maintenance_t *lease, bool asserted) { (void)lease; (void)asserted; return false; }
void slot_maintenance_release(const slot_maintenance_t *lease, bool restarted) { (void)lease; (void)restarted; }
slot_inventory_t slot_uart_inventory(void) { return (slot_inventory_t){0}; }
bool slot_uart_start(slot_batch_fn consume) { (void)consume; return true; }
bool slot_uart_local_ready(void) { return true; }
bool slot_uart_inhibit(void) { return slot_uart_hold_at_boot(); }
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
