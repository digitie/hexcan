/* Host-side SPI/RTOS test doubles. Run with test_inventory.py. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "slot_uart.h"
#include "slot_spi_bus.h"
#include "hexcan_spi_mailbox.h"
#include "slot_gateway.h"

typedef int portMUX_TYPE;
typedef unsigned TickType_t;
#define configTICK_RATE_HZ 1000
#define pdMS_TO_TICKS(ms) (ms)
enum {pdFALSE=0,pdTRUE=1,pdPASS=1};
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(lock) ((void)(lock))
#define portEXIT_CRITICAL(lock) ((void)(lock))

static int64_t now;
static void (*while_waiting)(void);
static bool trial_readonly;
bool slot_recovery_trial_readonly(void) { return trial_readonly; }
static bool reset_released[2], rom_selected[2], board_locked, pin_fault;
static unsigned reset_writes, read_transfers;
static bool irq_level[2], irq_watched[2];
static bool read_error, short_write;
int64_t esp_timer_get_time(void) { return now; }
uint32_t esp_random(void) { return 42; }
bool slot_board_init(void)
{
    for (unsigned i=0;i<2;++i) { reset_released[i]=rom_selected[i]=false; }
    return true;
}
bool slot_board_lock(void) { assert(!board_locked); return board_locked = true; }
void slot_board_unlock(void) { assert(board_locked); board_locked = false; }
bool slot_board_hold(void)
{
    assert(board_locked);
    for (unsigned i=0;i<2;++i) { reset_released[i]=rom_selected[i]=false; }
    return true;
}
bool slot_board_reset(char slot, bool asserted)
{
    assert(board_locked && (slot=='A' || slot=='B'));
    ++reset_writes;
    if (pin_fault) { return false; }
    reset_released[slot-'A'] = !asserted;
    return true;
}
bool slot_board_boot0(char slot, bool high)
{
    assert(board_locked && !reset_released[slot-'A']);
    if (pin_fault) { return false; }
    rom_selected[slot-'A'] = high;
    return true;
}
bool slot_board_irq_start(unsigned slots) { return slots != 0; }
void slot_board_irq_stop(void) {}
void slot_board_irq_watch(char slot, bool waiting) { irq_watched[slot-'A']=waiting; }
bool slot_board_irq_asserted(char slot) { return irq_level[slot-'A']; }
unsigned ulTaskNotifyTake(int clear, int ticks) { return 0; }
bool slot_spi_bus_start(void) { return true; }
void slot_spi_bus_close(void) {}
int xTaskCreate(void (*fn)(void *), const char *name, int stack, void *arg, int prio, void *handle) { return pdPASS; }
void vTaskDelay(int ticks) { now += 1000 * ticks; if (while_waiting) { while_waiting(); } }
void vTaskDelete(void *task) {}
void hexcan_diag_info(const char *tag, const char *fmt, ...) {}
void hexcan_watchdog_subscribe(void) {}
void hexcan_watchdog_unsubscribe(void) {}
void hexcan_watchdog_feed(void) {}
#ifdef CONFIG_HEXCAN_PARK_POWER
bool park_power_service(void) { return false; }
#endif

enum reply { SILENT, VALID, WRONG_TOKEN, CORRUPT };
static struct {
    enum reply mode;
    hexcan_slot_response_t cache;
    hexcan_gw_cache_t gw_cache;
    hexcan_gw_config_t config;
    canview_uart_stream_t stream;
    uint32_t generation, routed, direct, polls;
    uint8_t batch, dest;
    hexcan_gw_frame_t sample, last_tx;
    bool emit, refuse, suppress_result, stall, ids_silent, filters_active, omit_filter_ack;
    hexcan_ids_port_t ids[HEXCAN_IDS_PORTS];
    size_t size;
    uint8_t bytes[2048]; /* mock response scratch */
} peers[2];
static int64_t last_nss[2];

static void model_gateway(void *ctx,const hexcan_gw_request_t *q,hexcan_gw_result_t *reply)
{
    int p=*(int *)ctx;
    reply->status=HEXCAN_GW_OK;
    if (q->op==HEXCAN_GW_APPLY) {
        peers[p].generation=q->generation;
        peers[p].config=q->config;
        peers[p].filters_active=hexcan_gw_filters_enabled(q->filter);
    }
    if (q->op==HEXCAN_GW_STOP) { peers[p].generation=0; }
    if (q->op==HEXCAN_GW_POLL) {
        ++peers[p].polls;
        if (peers[p].emit) {
            reply->count=peers[p].batch ? peers[p].batch : 1;
            for (size_t i=0;i<reply->count;++i) { reply->frames[i]=peers[p].sample; }
            peers[p].emit=false;
        }
    }
    if (q->op==HEXCAN_GW_TX || q->op==HEXCAN_GW_SEND) {
        assert(q->dest/3==q->slot);
        if (q->op==HEXCAN_GW_TX) { assert(q->frame.port/3!=q->slot); ++peers[p].routed; }
        else { assert(q->dest==q->frame.port); ++peers[p].direct; }
        peers[p].last_tx=q->frame;
        peers[p].dest=q->dest;
        reply->status=peers[p].refuse ? HEXCAN_GW_REFUSED : HEXCAN_GW_QUEUED;
    }
    reply->generation=peers[p].generation;
    reply->filters_active=reply->generation && peers[p].filters_active && !peers[p].omit_filter_ack;
    if (reply->filters_active) { reply->filtered[0]=12; }
    for(unsigned i=0;i<3;++i) {
        const hexcan_gw_port_t *c=&peers[p].config.port[q->slot*3+i];
        reply->port[i]=(hexcan_gw_status_t){.mode=c->mode,.state=HEXCAN_GW_LOCKED,.format=c->format,
                                            .nominal_bps=c->nominal_bps,.data_bps=c->data_bps};
    }
}

static void model_request(int port,const uint8_t *bytes,size_t len)
{
    canview_wire_view_t view;
    hexcan_slot_queue_t empty = {0};
    for (size_t i = 0; i < len; ++i) {
        if (canview_uart_stream_feed(&peers[port].stream, (uint8_t)bytes[i], &view) != CANVIEW_OK) { continue; }
        if (view.header.message_type == HEXCAN_HEALTH_REQUEST) {
            hexcan_slot_health_t h = {.generation = peers[port].generation, .stack_free = 1234,
                .port = {{.rx_peak = 12, .evicted = 42}}};
            uint8_t packet[HEXCAN_IDS_PACKET];
            size_t n = hexcan_health_reply(&view, peers[port].cache.token, peers[port].cache.sequence, &h, packet);
            assert(n && n <= sizeof(peers[port].bytes) - peers[port].size);
            memcpy(peers[port].bytes + peers[port].size, packet, n);
            peers[port].size += n;
            continue;
        }
        if (view.header.message_type == HEXCAN_IDS_REQUEST) {
            if (!peers[port].ids_silent) {
                uint8_t bytes[HEXCAN_IDS_PACKET];
                size_t n = hexcan_ids_reply(&view, peers[port].cache.token, peers[port].cache.sequence,
                                            401U + port, peers[port].ids, bytes);
                assert(n && n <= sizeof(peers[port].bytes) - peers[port].size);
                memcpy(peers[port].bytes + peers[port].size, bytes, n);
                peers[port].size += n;
            }
            continue;
        }
        if (view.header.message_type==HEXCAN_GW_REQUEST) {
            uint8_t encoded[HEXCAN_GW_PACKET];
            size_t n=hexcan_gw_reply(&peers[port].gw_cache,peers[port].cache.token,
                                     peers[port].cache.sequence,&view,model_gateway,&port,encoded);
            assert(n);
            if (!peers[port].suppress_result) {
                assert(n<=sizeof(peers[port].bytes)-peers[port].size);
                memcpy(peers[port].bytes+peers[port].size,encoded,n);
                peers[port].size+=n;
            }
            continue;
        }
        assert(view.header.message_type == HEXCAN_SLOT_POLL);
        if (peers[port].mode == SILENT) { continue; }
        if (peers[port].mode == WRONG_TOKEN) { ++view.header.sequence; }
        size_t n = hexcan_slot_reply(&empty, false, &view, &peers[port].cache);
        assert(n>4 && n<=sizeof(peers[port].bytes)-peers[port].size);
        memcpy(peers[port].bytes+peers[port].size,peers[port].cache.bytes,n);
        if (peers[port].mode == CORRUPT) { peers[port].bytes[peers[port].size+n/2] ^= 0x40; }
        peers[port].size+=n;
    }
}
slot_spi_result_t slot_spi_frame(char slot,const uint8_t *tx,size_t len,uint8_t *rx,size_t cap,size_t *got)
{
    int port=slot=='A'?0:1;
    *got=0;
    if (last_nss[port] && now-last_nss[port]<1000) { return SLOT_SPI_BUSY; }
    if (peers[port].stall) { return SLOT_SPI_BUSY; }
    if (short_write || read_error) { return SLOT_SPI_ERROR; }
    uint8_t block[HEXCAN_SPI_BLOCK];
    assert(hexcan_spi_pack(block,tx,len));
    last_nss[port]=now;
    if (peers[port].size) {
        /* SPI returns the PREVIOUS transaction's reply, even while sending
         * a new request; a new response cannot be read during this transfer. */
        if (rx && peers[port].size<=cap) {
            memcpy(rx,peers[port].bytes,peers[port].size);
            *got=peers[port].size;
        }
        peers[port].size=0;
    }
    if (len) { model_request(port,tx,len); }
    if (rx) { ++read_transfers; }
    return SLOT_SPI_DONE;
}

#include "slot_uart.c"

static void observe(char slot, bool loopback, const canview_wire_can_batch_t *batch)
{
    assert(batch->count == 0);
}

static void check(slot_presence_t a, slot_presence_t b, unsigned count)
{
    slot_inventory_t inventory = slot_uart_inventory();
    assert(inventory.a == a && inventory.b == b && inventory.count == count);
}

#ifndef CONFIG_HEXCAN_SLOT_OFF
static void worker_pass(void)
{
    for (size_t i=0;i<ENDPOINTS;++i) { service_slot(&endpoints[i]); }
}

static void advance(unsigned ticks)
{
    for (unsigned t = 0; t < ticks*10; ++t) {
        now += 1000;
        for (size_t i = 0; i < ENDPOINTS; ++i) { service_slot(&endpoints[i]); }
    }
}
#endif

#ifdef CONFIG_HEXCAN_SLOT_DUAL
static unsigned seen_raw, forwarded;
static int matrix_destination=-1;
static void observe_gw(char src,uint32_t generation,const hexcan_gw_frame_t *f)
{
    if (matrix_destination>=0) {
        assert(slot_uart_gateway_forward(src,src=='A'?'B':'A',(uint8_t)matrix_destination,generation,f));
        ++forwarded;
        return;
    }
    assert(src=='A' && f->port==0 && f->len==64);
    ++seen_raw;
    if (slot_uart_gateway_forward(src,'B',3,generation,f)) { ++forwarded; }
}

static void check_gateway(void)
{
    enum { A=0,B=1 };
    while_waiting=worker_pass;
    for(unsigned p=0;p<2;++p) {
        peers[p].mode=VALID; hexcan_slot_control_init(&peers[p].cache,401+p);
    }
    slot_uart_gateway_listen(observe_gw);
    advance(5);
    hexcan_gw_config_t cfg;
    hexcan_gw_defaults(&cfg);
    cfg.port[0].format=cfg.port[3].format=HEXCAN_GW_FORMAT_BRS;
    cfg.port[0].data_bps=cfg.port[3].data_bps=2000000;
    cfg.port[3].mode=HEXCAN_GW_RW; cfg.routes[0]=1U<<3;
    slot_gateway_status_t s;
    hexcan_ids_page_t page;
    hexcan_ids_port_t *catalog = &peers[B].ids[1];
    for (uint32_t id = 0; id < HEXCAN_IDS_STD_COUNT; ++id) { hexcan_ids_record(catalog, id, false, false); }
    hexcan_ids_record(catalog, 0x593, false, true);
    hexcan_ids_record(catalog, 0x593, false, true);
    for (uint32_t id = 0; id <= HEXCAN_IDS_EXT_COUNT; ++id) { hexcan_ids_record(catalog, id, true, true); }
    assert(slot_uart_gateway_ids(4, 0x593, &page));
    assert(page.boot == 402 && page.port == 1 && page.overflow && page.count == HEXCAN_IDS_PAGE_SIZE);
    assert(page.entries[0] == (HEXCAN_IDS_RX | HEXCAN_IDS_TX | 0x593));
    assert(page.revision == HEXCAN_IDS_STD_COUNT + HEXCAN_IDS_EXT_COUNT + 2U);
    assert(slot_uart_gateway_ids(0, 0, &page) && page.boot == 401 && !page.count && page.next == HEXCAN_IDS_END);
    trial_readonly=true;
    assert(!slot_uart_gateway_apply('A',22,&cfg,NULL,&s));
    trial_readonly=false;
    const hexcan_gw_filter_t filter[HEXCAN_GW_SLOT_PORTS]={{.mode=HEXCAN_GW_FILTER_OFF}};
    assert(slot_uart_gateway_apply('A',22,&cfg,filter,&s) && s.active && s.generation==22);
    assert(s.filters_active && s.filtered[0]==12);
    hexcan_gw_config_t wrong=cfg; wrong.routes[0]=0;
    assert(!slot_uart_gateway_apply('B',22,&wrong,NULL,&s));
    assert(slot_uart_gateway_apply('B',22,&cfg,NULL,&s) && s.port[0].mode==HEXCAN_GW_RW);
    peers[B].ids_silent = true;
    assert(!slot_uart_gateway_ids(4, 0, &page));
    assert(slot_uart_gateway_status('B',&s) && s.active && s.generation==22);
    peers[B].ids_silent = false;
    assert(slot_uart_gateway_ids(4, HEXCAN_IDS_END - 1, &page));
    assert(page.count == 1 && page.next == HEXCAN_IDS_END &&
           page.entries[0] == (HEXCAN_IDS_EXT | HEXCAN_IDS_TX | (HEXCAN_IDS_EXT_COUNT - 1U)));
    slot_uart_status_t legacy;
    slot_uart_request_t req={.op=SLOT_UART_MODE,.rw_mask=1};
    slot_uart_control('A',&req,&legacy);
    assert(legacy.state==SLOT_UART_BUSY);
    slot_maintenance_t lease;
    assert(!slot_maintenance_acquire('B',&lease));
    hexcan_gw_frame_t f={.port=0,.origin=HEXCAN_GW_RAW,.id=0x612,.len=64,
                          .flags=HEXCAN_GW_FD|HEXCAN_GW_BRS,.time_us=12345};
    for(unsigned i=0;i<64;++i) {f.data[i]=(uint8_t)(i+17);}
    for(unsigned copy=0;copy<2;++copy) {
        peers[A].sample=f; peers[A].emit=true; advance(10);
    }
    assert(seen_raw==2 && forwarded==2 && peers[B].routed==2 &&
           !memcmp(peers[B].last_tx.data,f.data,64) && peers[B].last_tx.time_us==f.time_us);
    assert(slot_uart_gateway_status('A',&s) && s.health_valid && s.health.stack_free == 1234);
    peers[A].sample.origin=HEXCAN_GW_ECHO; peers[A].emit=true; advance(8);
    assert(seen_raw==3 && forwarded==2 && peers[B].routed==2);
    assert(!slot_uart_gateway_forward('A','B',5,22,&f));
    f.port=3; f.time_us=0;
    assert(!slot_uart_gateway_send(21,&f));
    peers[B].refuse=true;
    assert(slot_uart_gateway_send(22,&f)); advance(12);
    assert(peers[B].direct==1 && slot_uart_gateway_status('B',&s) && s.refused==1 && s.accepted==2);
    unsigned samples=0;
    for (unsigned i=0;i<8;++i) { samples+=s.route_us[i]; }
    assert(s.spi_blocks && samples==2 && s.sampled_us>0);
    peers[B].refuse=false;
    assert(slot_uart_gateway_send(22, &f));
    gateway_link_t *link = &endpoints[B].gw;
    link->queue[link->head].deadline = now;
    advance(12);
    assert(slot_uart_gateway_status('B', &s) && s.expired == 1 && !s.queued && peers[B].direct == 1);
    for(unsigned i=0;i<GATEWAY_QUEUE_SIZE;++i) { assert(slot_uart_gateway_send(22,&f)); }
    assert(!slot_uart_gateway_send(22,&f));
    assert(slot_uart_gateway_status('B', &s) && s.queued == GATEWAY_QUEUE_SIZE);
    assert(s.peak == s.capacity && s.capacity == GATEWAY_QUEUE_SIZE && s.queue_full == 1);
    int64_t start=now;
    slot_uart_gateway_stop();
    assert(slot_uart_gateway_status('B', &s) && !s.queued && s.queue_full == 1);
    assert(now-start>=GATEWAY_QUIET_US && !peers[B].generation && !peers[A].generation);
    assert(!slot_uart_gateway_send(22,&f) && peers[B].direct==1);
    assert(!slot_uart_gateway_apply('A',22,&cfg,NULL,&s));
    assert(slot_uart_gateway_apply('A',23,&cfg,NULL,&s) && slot_uart_gateway_apply('B',23,&cfg,NULL,&s));
    peers[A].suppress_result=true;
    advance(15);
    assert(slot_uart_gateway_status('A',&s) && !s.active);
    assert(slot_uart_gateway_status('B',&s) && !s.active && !slot_uart_gateway_send(23,&f));
    peers[A].suppress_result=false;
    slot_uart_gateway_stop();
    cfg.routes[0]=0;
    assert(slot_uart_gateway_apply('A',24,&cfg,NULL,&s) && slot_uart_gateway_apply('B',24,&cfg,NULL,&s));
    peers[A].suppress_result=true;
    advance(15);
    assert(slot_uart_gateway_status('A',&s) && !s.active);
    assert(slot_uart_gateway_status('B',&s) && s.active && s.supported);
    slot_uart_gateway_stop_slot('A');
    f.flags|=HEXCAN_GW_ESI;
    assert(!slot_uart_gateway_send(24,&f));
    f.flags&=(uint8_t)~HEXCAN_GW_ESI;
    assert(slot_uart_gateway_send(24,&f)); advance(12);
    assert(peers[B].direct==2 && slot_uart_gateway_status('B',&s) && s.active);
    slot_uart_gateway_stop_slot('B');
    assert(!peers[B].generation && !slot_uart_gateway_send(24,&f));
    peers[A].suppress_result=false;
    uint32_t generation=30;
    for (uint8_t src=0;src<6;++src) {
        for (uint8_t dst=0;dst<6;++dst) {
            if (src/3==dst/3) { continue; }
            hexcan_gw_defaults(&cfg);
            cfg.port[dst].mode=HEXCAN_GW_RW;
            cfg.routes[src]=(uint8_t)(1U<<dst);
            bool fd=(src%3!=2 && dst%3!=2);
            if (fd) {
                cfg.port[dst].format=cfg.port[src].format=HEXCAN_GW_FORMAT_BRS;
                cfg.port[dst].data_bps=cfg.port[src].data_bps=2000000;
            }
            assert(slot_uart_gateway_apply('A',generation,&cfg,NULL,&s));
            assert(slot_uart_gateway_apply('B',generation,&cfg,NULL,&s));
            int from=src<3 ? A : B;
            int to=dst<3 ? A : B;
            uint32_t prior=peers[to].routed;
            f.port=src; f.len=fd?64:8; f.flags=fd?(HEXCAN_GW_FD|HEXCAN_GW_BRS):0;
            matrix_destination=dst;
            peers[from].sample=f; peers[from].emit=true; peers[from].batch=3;
            advance(35);
            if (peers[to].routed!=prior+3) {
                slot_gateway_status_t detail;
                assert(slot_uart_gateway_status(dst<3?'A':'B',&detail));
                fprintf(stderr,"mapping %u -> %u submitted=%u lost=%u active=%d\n",src,dst,
                        peers[to].routed-prior,detail.dropped,detail.active);
            }
            assert(peers[to].routed==prior+3 && peers[to].dest==dst && peers[to].last_tx.port==src);
            assert(!memcmp(peers[to].last_tx.data,f.data,f.len));
            slot_uart_gateway_stop();
            ++generation;
        }
    }
    /* The bus is unavailable before dispatch. The expired TX cannot complete
     * after flow resumes, and an independent peer retains its RW/RO choice. */
    hexcan_gw_defaults(&cfg);
    cfg.port[3]=(hexcan_gw_port_t){.nominal_bps=500000,.data_bps=2000000,
                                  .mode=HEXCAN_GW_RW,.format=HEXCAN_GW_FORMAT_BRS};
    assert(slot_uart_gateway_apply('A',generation,&cfg,NULL,&s));
    assert(slot_uart_gateway_apply('B',generation,&cfg,NULL,&s));
    f.port=3; f.len=64; f.flags=HEXCAN_GW_FD|HEXCAN_GW_BRS; f.time_us=0;
    uint32_t prior=peers[B].direct;
    peers[B].stall=true;
    assert(slot_uart_gateway_send(generation,&f));
    advance(20); peers[B].stall=false; advance(50);
    assert(peers[B].direct==prior && slot_uart_gateway_status('B',&s) && !s.active);
    assert(slot_uart_gateway_status('A',&s) && s.active);
    slot_uart_gateway_stop();
    ++generation;
    peers[A].omit_filter_ack = true;
    assert(!slot_uart_gateway_apply('A',generation,&cfg,filter,&s));
    assert(!s.active && !s.filters_active);
    slot_uart_gateway_stop();
    assert(slot_uart_gateway_apply('A',generation+1U,&cfg,NULL,&s) && s.active);
    puts("18 cross-slot mappings, 64-byte FD SPI mailboxes and dual-link loss isolation OK");
}
#endif

int main(int argc, char **argv)
{
    assert(slot_maintenance_has_boot0('A') && slot_maintenance_has_boot0('B') && !slot_maintenance_has_boot0('C'));
    reset_released[0] = reset_released[1] = true;
    assert(slot_uart_hold_at_boot());
    assert(!reset_released[0] && !reset_released[1]);
    assert(slot_uart_start(observe));
#ifdef CONFIG_HEXCAN_SLOT_OFF
    check(SLOT_DISABLED, SLOT_DISABLED, 0);
    assert(slot_uart_local_ready());
#else
    bool a = find_slot('A') != NULL, b = find_slot('B') != NULL;
    assert(reset_released[0] == a && reset_released[1] == b);
    unsigned startup_writes = reset_writes;
    check(a ? SLOT_PROBING : SLOT_DISABLED, b ? SLOT_PROBING : SLOT_DISABLED, 0);
    if (argc == 2) {
#ifdef CONFIG_HEXCAN_PARK_POWER
        if (!strcmp(argv[1],"power-lease")) {
            endpoint_t *ep=&endpoints[0];
            ep->borrowed=true;
            assert(!slot_uart_power_begin());
            ep->borrowed=false;
            assert(slot_uart_power_begin() && power_locked && !power_recovery);
            assert(!slot_uart_ota_inhibit() && !inhibited);
            assert(slot_uart_power_can_restore() && power_recovery);
            ep->borrowed=true;
            assert(!slot_uart_power_can_restore() && ep->parked && !slot_uart_power_end());
            ep->borrowed=ep->parked=false;
            ep->quarantine=true;
            assert(!slot_uart_power_end() && power_locked);
            ep->quarantine=false;
            assert(slot_uart_power_end() && !power_locked && !power_recovery);
            return 0;
        }
#endif
#ifdef CONFIG_HEXCAN_SLOT_DUAL
        if (!strcmp(argv[1],"gateway")) { check_gateway(); return 0; }
#endif
        if (!strcmp(argv[1], "irq")) {
            endpoint_t *ep = &endpoints[0];
            peers[ep->port].mode = VALID;
            hexcan_slot_control_init(&peers[ep->port].cache, 0x809U);
            now = 1000;
            service_slot(ep);
            assert(ep->waiting == SNAPSHOT && !read_transfers);
            assert(slot_wake_at(ep) == now+IRQ_FALLBACK_US && irq_watched[ep->port]);
            irq_level[ep->port] = true;
            assert(slot_wake_at(ep) == now+SPI_RETRY_US);
            service_slot(ep);
            assert(!read_transfers); /* An early IRQ must respect the NSS gap. */
            irq_level[ep->port] = false;
            now += 1000;
            service_slot(ep);
            assert(!read_transfers);  /* High IRQ defers until fallback. */
            irq_level[ep->port] = true;
            service_slot(ep);
            assert(read_transfers == 1 && ep->status.online);
            assert(slot_wake_at(ep) == ep->next_poll && !irq_watched[ep->port]);
            irq_level[ep->port] = false;
            now = ep->next_poll;
            service_slot(ep);
            now += IRQ_FALLBACK_US;
            service_slot(ep);
            assert(read_transfers == 2 && ep->status.online);
            for (size_t i=1; i<ENDPOINTS; ++i) { endpoints[i].quarantine=true; }
            assert(worker_wait_ticks()==7);
#ifdef CONFIG_HEXCAN_SLOT_DUAL
            endpoint_t *other=&endpoints[1];
            other->quarantine=false;
            other->next_poll=now+2000;
            assert(worker_wait_ticks()==2); /* The earlier sibling always wins. */
            other->quarantine=true;
#endif
            peers[ep->port].mode=SILENT;
            irq_level[ep->port]=true; /* Stuck Low cannot keep a timed-out link online. */
            now=ep->next_poll;
            service_slot(ep);
            assert(slot_wake_at(ep)==now+SPI_RETRY_US);
            now=ep->wire_deadline;
            service_slot(ep);
            assert(!ep->status.online);
            ep->borrowed=true;
            assert(worker_wait_ticks()==20 && !irq_watched[ep->port]);
            return 0;
        }
        short_write = !strcmp(argv[1], "short-write");
        read_error = !strcmp(argv[1], "read-error");
        advance(1);
        if (!short_write && !read_error) {
            assert(slot_uart_local_ready());
            if (!strcmp(argv[1], "stalled")) {
                now += 2000000;
            } else {
                assert(!strcmp(argv[1], "late-error"));
                read_error = true;
                advance(1);
            }
        }
        assert(!slot_uart_local_ready());
        return 0;
    }
    peers[0].mode = WRONG_TOKEN;
    peers[1].mode = CORRUPT;
    advance(105);
    assert(slot_uart_local_ready());
    check(a ? SLOT_NO_REPLY : SLOT_DISABLED, b ? SLOT_NO_REPLY : SLOT_DISABLED, 0);
    for (unsigned mask = 0; mask <= 3; mask++) {
        for (size_t i = 0; i < ENDPOINTS; i++) {
            unsigned bit = endpoints[i].name == 'A' ? 1U : 2U;
            peers[endpoints[i].port].mode = mask & bit ? VALID : SILENT;
        }
        advance(105);
        bool online_a = a && (mask & 1U), online_b = b && (mask & 2U);
        check(!a ? SLOT_DISABLED : online_a ? SLOT_ONLINE : SLOT_NO_REPLY,
              !b ? SLOT_DISABLED : online_b ? SLOT_ONLINE : SLOT_NO_REPLY, online_a + online_b);
    }
    peers[0].mode = peers[1].mode = SILENT;
    slot_uart_status_t result;
    slot_uart_request_t request = {.op = SLOT_UART_MODE, .rw_mask = 1};
    trial_readonly = true;
    slot_uart_control(endpoints[0].name, &request, &result);
    assert(result.state == SLOT_UART_INHIBITED);
    request.op = SLOT_UART_TX;
    slot_uart_control(endpoints[0].name, &request, &result);
    assert(result.state == SLOT_UART_INHIBITED);
    trial_readonly = false;
    slot_uart_control(endpoints[0].name, &request, &result);
    assert(result.state == SLOT_UART_NOT_ARMED);
    advance(50);
    check(a ? SLOT_ONLINE : SLOT_DISABLED, b ? SLOT_ONLINE : SLOT_DISABLED, a + b);
    advance(50);
    check(a ? SLOT_NO_REPLY : SLOT_DISABLED, b ? SLOT_NO_REPLY : SLOT_DISABLED, 0);
    assert(reset_writes == startup_writes);
    /* The updater takes only one port after a complete poll-worker handoff. */
    endpoint_t *selected=&endpoints[0];
    slot_maintenance_t lease, stale;
    trial_readonly=true;
    assert(!slot_maintenance_acquire(selected->name,&lease));
    trial_readonly=false;
    selected->owned_mask=1;
    assert(!slot_maintenance_acquire(selected->name,&lease));
    selected->owned_mask=0;
    while_waiting=worker_pass;
    assert(slot_maintenance_acquire(selected->name,&lease));
    assert(!slot_maintenance_acquire(selected->name,&stale));
    assert(slot_maintenance_active(&lease));
    unsigned selected_port = selected->port;
    assert(slot_maintenance_reset(&lease,true) && !reset_released[selected_port]);
    unsigned writes_before_boot0=reset_writes;
    assert(slot_maintenance_boot0(&lease,true) && rom_selected[selected_port] && reset_writes==writes_before_boot0);
    assert(!rom_selected[1U-selected_port]);
    assert(slot_maintenance_boot0(&lease,false) && !rom_selected[selected_port]);
    assert((a ? slot_uart_inventory().a : slot_uart_inventory().b)==SLOT_MAINTENANCE);
    if (ENDPOINTS==2) {
        endpoint_t *other=&endpoints[1];
        assert(reset_released[other->port]);
        uint32_t seq=other->sequence;
        advance(100);
        assert(reset_released[other->port] && other->sequence!=seq);
    }
    assert(slot_maintenance_reset(&lease,false));
    slot_maintenance_release(&lease,true);
    assert(!slot_maintenance_reset(&lease,true) && !slot_maintenance_active(&lease));
    assert(slot_maintenance_acquire(selected->name,&stale) && stale.id!=lease.id);
    assert(!slot_maintenance_reset(&lease,true));
    pin_fault = true;
    assert(!slot_maintenance_reset(&stale,false));
    assert(!slot_maintenance_active(&stale));
    assert(slot_uart_inhibit());
    slot_maintenance_release(&stale,true);
    assert(!reset_released[0] && !reset_released[1]);
    check(a ? SLOT_INHIBITED : SLOT_DISABLED, b ? SLOT_INHIBITED : SLOT_DISABLED, 0);
#endif
    return 0;
}
