/* Host-side UART/RTOS test doubles. Run with test_inventory.py. */
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "slot_uart.h"

typedef int portMUX_TYPE;
typedef int uart_port_t;
typedef int gpio_num_t;
typedef struct { int baud_rate, data_bits, parity, stop_bits, flow_ctrl, rx_flow_ctrl_thresh, source_clk; } uart_config_t;
enum { ESP_OK, UART_NUM_0 = 0, UART_NUM_1, UART_DATA_8_BITS, UART_PARITY_DISABLE,
       UART_STOP_BITS_1, UART_HW_FLOWCTRL_CTS_RTS, UART_SCLK_DEFAULT, GPIO_MODE_OUTPUT, pdPASS };
enum { GPIO_NUM_3 = 3, GPIO_NUM_14 = 14 };
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(lock) ((void)(lock))
#define portEXIT_CRITICAL(lock) ((void)(lock))

static int64_t now;
static void (*while_waiting)(void);
static bool trial_readonly;
bool slot_recovery_trial_readonly(void) { return trial_readonly; }
static int levels[15];
static unsigned reset_writes;
static bool read_error, short_write;
int64_t esp_timer_get_time(void) { return now; }
uint32_t esp_random(void) { return 42; }
int gpio_set_level(int pin, int level)
{
    assert(pin == GPIO_NUM_3 || pin == GPIO_NUM_14);
    levels[pin] = level;
    ++reset_writes;
    return ESP_OK;
}
int gpio_set_direction(int pin, int dir) { return ESP_OK; }
int uart_param_config(int port, const uart_config_t *cfg) { return ESP_OK; }
int uart_set_pin(int port, int tx, int rx, int rts, int cts) { return ESP_OK; }
int uart_driver_install(int port, int rx, int tx, int n, void *queue, int flags) { return ESP_OK; }
int uart_driver_delete(int port) { return ESP_OK; }
int xTaskCreate(void (*fn)(void *), const char *name, int stack, void *arg, int prio, void *handle) { return pdPASS; }
void vTaskDelay(int ticks) { now += 10000 * ticks; if (while_waiting) { while_waiting(); } }
void vTaskDelete(void *task) {}
void hexcan_diag_info(const char *tag, const char *fmt, ...) {}
void hexcan_watchdog_subscribe(void) {}
void hexcan_watchdog_unsubscribe(void) {}
void hexcan_watchdog_feed(void) {}

enum reply { SILENT, VALID, WRONG_TOKEN, CORRUPT };
static struct {
    enum reply mode;
    hexcan_slot_response_t cache;
    size_t size;
    uint8_t bytes[HEXCAN_SLOT_PACKET];
} peers[2];

int uart_tx_chars(int port, const char *bytes, size_t len)
{
    if (short_write) { return (int)len - 1; }
    canview_uart_stream_t stream = {0};
    canview_wire_view_t view;
    hexcan_slot_queue_t empty = {0};
    for (size_t i = 0; i < len; ++i) {
        if (canview_uart_stream_feed(&stream, (uint8_t)bytes[i], &view) != CANVIEW_OK) { continue; }
        assert(view.header.message_type == HEXCAN_SLOT_POLL);
        if (peers[port].mode == SILENT) { continue; }
        if (peers[port].mode == WRONG_TOKEN) { ++view.header.sequence; }
        size_t n = hexcan_slot_reply(&empty, false, &view, &peers[port].cache);
        assert(n > 4 && !peers[port].size);
        memcpy(peers[port].bytes, peers[port].cache.bytes, n);
        if (peers[port].mode == CORRUPT) { peers[port].bytes[n / 2] ^= 0x40; }
        peers[port].size = n;
    }
    return (int)len;
}

int uart_read_bytes(int port, void *buffer, size_t cap, int wait)
{
    if (read_error) { return -1; }
    size_t n = peers[port].size;
    assert(n <= cap);
    memcpy(buffer, peers[port].bytes, n);
    peers[port].size = 0;
    return (int)n;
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
    for (unsigned t = 0; t < ticks; ++t) {
        now += 10000;
        for (size_t i = 0; i < ENDPOINTS; ++i) { service_slot(&endpoints[i]); }
    }
}
#endif

int main(int argc, char **argv)
{
    /* Refuse configuration-only reassignment of active NRST pins to BOOT0. */
    assert(!slot_maintenance_has_boot0('A') && !slot_maintenance_has_boot0('B'));
    levels[GPIO_NUM_3] = levels[GPIO_NUM_14] = 1;
    assert(slot_uart_hold_at_boot());
    assert(levels[GPIO_NUM_3] == 0 && levels[GPIO_NUM_14] == 0);
    assert(slot_uart_start(observe));
#ifdef CONFIG_HEXCAN_SLOT_OFF
    check(SLOT_DISABLED, SLOT_DISABLED, 0);
    assert(slot_uart_local_ready());
#else
    bool a = find_slot('A') != NULL, b = find_slot('B') != NULL;
    assert(levels[GPIO_NUM_3] == a && levels[GPIO_NUM_14] == b);
    unsigned startup_writes = reset_writes;
    check(a ? SLOT_PROBING : SLOT_DISABLED, b ? SLOT_PROBING : SLOT_DISABLED, 0);
    if (argc == 2) {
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
    unsigned writes_before_boot0=reset_writes;
    assert(!slot_maintenance_boot0(&lease,true) && reset_writes==writes_before_boot0);
    assert((a ? slot_uart_inventory().a : slot_uart_inventory().b)==SLOT_MAINTENANCE);
    assert(slot_maintenance_reset(&lease,true) && !levels[selected->reset_n]);
    if (ENDPOINTS==2) {
        endpoint_t *other=&endpoints[1];
        assert(levels[other->reset_n]);
        uint32_t seq=other->sequence;
        advance(100);
        assert(levels[other->reset_n] && other->sequence!=seq);
    }
    assert(slot_maintenance_reset(&lease,false));
    slot_maintenance_release(&lease,true);
    assert(!slot_maintenance_reset(&lease,true) && !slot_maintenance_active(&lease));
    assert(slot_maintenance_acquire(selected->name,&stale) && stale.id!=lease.id);
    assert(!slot_maintenance_reset(&lease,true));
    assert(slot_uart_inhibit());
    assert(!slot_maintenance_reset(&stale,false));
    slot_maintenance_release(&stale,true);
    assert(!levels[GPIO_NUM_3] && !levels[GPIO_NUM_14]);
    check(a ? SLOT_INHIBITED : SLOT_DISABLED, b ? SLOT_INHIBITED : SLOT_DISABLED, 0);
#endif
    return 0;
}
