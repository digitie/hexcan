#include "slot_uart.h"
#include "sdkconfig.h"
#if defined(CONFIG_HEXCAN_SLOT_A) || defined(CONFIG_HEXCAN_SLOT_B)
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "hexcan_ota.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define PORT UART_NUM_1
#define RESPONSE_US 50000
#define PERIOD_US 10000
#if defined(CONFIG_HEXCAN_SLOT_A)
static const int tx = 6, rx = 7, rts = 18, cts = 19, reset_n = 3;
static const char slot = 'A';
#else
static const int tx = 20, rx = 21, rts = 22, cts = 23, reset_n = 14;
static const char slot = 'B';
#endif

static canview_uart_stream_t parser;
static slot_batch_fn consumer;
static void poll_worker(void *unused)
{
    (void)unused;
    uint32_t seq = esp_random(), pending = 0;
    int64_t deadline = 0, next = 0, last_good = esp_timer_get_time();
    enum { UNSEEN, ONLINE, OFFLINE } state = UNSEEN;
    for (;;) {
        int64_t now = esp_timer_get_time();
        if (pending && now >= deadline) { pending = 0; }
        if (state != OFFLINE && now - last_good >= 1000000) {
            hexcan_diag_info("slot", "%c %s", slot, state == UNSEEN ? "no initial reply" : "offline");
            state = OFFLINE;
        }
        if (!pending && now >= next) {
            uint8_t request[HEXCAN_SLOT_PACKET + 1U] = {0};
            if (!++seq) { ++seq; }
            /* A leading delimiter also terminates a truncated previous poll. */
            size_t size = hexcan_slot_poll(seq, request+1);
            if (size && uart_tx_chars(PORT, (const char *)request, size+1) == (int)(size+1)) {
                pending = seq;
                deadline = now + RESPONSE_US;
            }
            next = now + PERIOD_US;
        }
        uint8_t input[256];
        int n = uart_read_bytes(PORT, input, sizeof(input), 1);
        for (int i = 0; i < n; ++i) {
            canview_wire_view_t view;
            canview_wire_can_batch_t batch;
            bool loopback;
            if (canview_uart_stream_feed(&parser, input[i], &view) == CANVIEW_OK &&
                esp_timer_get_time() < deadline &&
                hexcan_slot_accept(&view, pending, &loopback, &batch)) {
                pending = 0;
                last_good = esp_timer_get_time();
                if (state != ONLINE) { hexcan_diag_info("slot", "%c online", slot); }
                state = ONLINE;
                consumer(slot, loopback, &batch);
            }
        }
    }
}

bool slot_uart_start(slot_batch_fn consume)
{
    uart_config_t config = {.baud_rate = 1000000, .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE, .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_CTS_RTS, .rx_flow_ctrl_thresh = 64,
        .source_clk = UART_SCLK_DEFAULT};
    if (!consume || gpio_set_level(reset_n, 0) != ESP_OK ||
        gpio_set_direction(reset_n, GPIO_MODE_OUTPUT) != ESP_OK ||
        uart_param_config(PORT, &config) != ESP_OK ||
        uart_set_pin(PORT, tx, rx, rts, cts) != ESP_OK ||
        uart_driver_install(PORT, 2048, 0, 0, NULL, 0) != ESP_OK) { return false; }
    consumer = consume;
    if (canview_uart_stream_reset(&parser) != CANVIEW_OK || gpio_set_level(reset_n, 1) != ESP_OK ||
        xTaskCreate(poll_worker, "slot-uart", 6144, NULL, 4, NULL) != pdPASS) {
        (void)gpio_set_level(reset_n, 0);
        (void)uart_driver_delete(PORT);
        return false;
    }
    return true;
}
#else
bool slot_uart_start(slot_batch_fn consume)
{
    (void)consume;
    return true;
}
#endif
