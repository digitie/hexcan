#include "park_power.h"
#ifdef CONFIG_HEXCAN_PARK_POWER
#include "driver/gpio.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hexcan_ota.h"
#include "hexcan_slot_power.h"
#include "hexcan_watchdog.h"
#include "pair_radio.h"
#include "slot_board.h"
#include "slot_spi_bus.h"
#include <string.h>

enum {
    HOLD_GPIO=GPIO_NUM_2, IGN_GPIO=GPIO_NUM_5, IRQ_A=GPIO_NUM_3, IRQ_B=GPIO_NUM_14,
    IGN_OFF_US=30000000, OFF_CHECK_US=350000, PARK_AUDIT_US=1000000,
    RECOVERY_RETRY_US=250000, WIRE_TIMEOUT_US=60000, REPLY_SETTLE_MS=3, REMOTE_REPLY_US=6000000
};
typedef enum { POWER_START, POWER_RUN, POWER_OFF, POWER_RESTORE } power_step_t;
static power_step_t state;
static bool enabled;
static uint32_t wire_sequence;
static int64_t earliest, ignition_off_at;
static uint8_t epoch[PAIR_WAKE_BYTES];
static pair_wake_t remote;
static bool remote_pending;
static int64_t remote_ready_until;

bool park_power_init(void)
{
    enabled=gpio_set_level(HOLD_GPIO,1)==ESP_OK &&
            gpio_set_direction(HOLD_GPIO,GPIO_MODE_OUTPUT)==ESP_OK &&
            gpio_set_direction(IGN_GPIO,GPIO_MODE_INPUT)==ESP_OK;
    return enabled;
}

static bool ignition_on(void)
{
    return gpio_get_level(IGN_GPIO)==0; /* IG1_SENSE_N */
}

static bool wake_line(void)
{
    return gpio_get_level(IRQ_A)==0 || gpio_get_level(IRQ_B)==0;
}

static bool exchange(char slot, uint8_t op, uint8_t *flags)
{
    static canview_uart_stream_t parser; /* Owned only by the SPI worker. */
    uint8_t out[HEXCAN_POWER_PACKET], in[HEXCAN_POWER_PACKET];
    size_t got;
    if (!++wire_sequence) { ++wire_sequence; }
    size_t len=hexcan_power_packet(false,wire_sequence,op,0,out);
    int64_t deadline=esp_timer_get_time()+WIRE_TIMEOUT_US;
    if (!len) { return false; }
    slot_spi_result_t status;
    do {
        status=slot_spi_frame(slot,out,len,NULL,0,&got);
        if (status==SLOT_SPI_BUSY) { vTaskDelay(1); }
    } while (status==SLOT_SPI_BUSY && esp_timer_get_time()<deadline);
    if (status!=SLOT_SPI_DONE) { return false; }
    do {
        vTaskDelay(pdMS_TO_TICKS(REPLY_SETTLE_MS)+1);
        if (esp_timer_get_time()>=deadline) { return false; }
        status=slot_spi_frame(slot,NULL,0,in,sizeof(in),&got);
        if (status==SLOT_SPI_ERROR) { return false; }
        if (status!=SLOT_SPI_DONE || !got) { continue; }
        if (canview_uart_stream_reset(&parser)!=CANVIEW_OK) { return false; }
        for (size_t i=0; i<got; ++i) {
            canview_wire_view_t view;
            if (canview_uart_stream_feed(&parser,in[i],&view)==CANVIEW_OK &&
                hexcan_power_message(&view,true) && view.header.sequence==wire_sequence &&
                view.payload[0]==op) {
                *flags=view.payload[1];
                return (bool)(*flags&HEXCAN_POWER_ACCEPTED);
            }
        }
    } while (esp_timer_get_time()<deadline);
    return false;
}

static bool both(uint8_t op, uint8_t required, uint8_t rejected)
{
    bool ok=true;
    for (char slot='A'; slot<='B'; ++slot) {
        uint8_t flags=0;
        if (!exchange(slot,op,&flags) || (flags&required)!=required || (flags&rejected)) {
            ok=false;
        }
        hexcan_watchdog_feed();
    }
    return ok;
}

static void restore(void)
{
    state=POWER_RESTORE;
    earliest=0;
    (void)gpio_set_level(HOLD_GPIO,1);
}

static void radio(void)
{
    pair_wake_t frame;
    if (!pair_radio_wake_next(&frame)) { return; }
    if (frame.op==PAIR_WAKE_QUERY && state==POWER_OFF) {
        frame.op=PAIR_WAKE_CHALLENGE;
        memcpy(frame.epoch,epoch,sizeof(epoch));
        (void)pair_radio_wake_send(&frame);
    } else if (frame.op==PAIR_WAKE_COMMIT && !memcmp(frame.epoch,epoch,sizeof(epoch))) {
        if (state==POWER_OFF) {
            remote=frame;
            remote_pending=true;
            restore();
        } else if (esp_timer_get_time()<remote_ready_until &&
                   !memcmp(remote.request,frame.request,sizeof(frame.request))) {
            (void)pair_radio_wake_send(&remote);
        }
    }
}

bool park_power_service(void)
{
    if (!enabled) { return false; }
    radio();
    int64_t now=esp_timer_get_time();
    switch (state) {
    case POWER_START:
        if (!slot_uart_power_begin()) { return false; }
        wire_sequence=esp_random();
        restore();
        break;
    case POWER_RUN:
        if (ignition_on() || !pair_radio_wake_available()) {
            ignition_off_at=now;
        } else if (now-ignition_off_at>=IGN_OFF_US && slot_uart_power_begin()) {
            remote_pending=false;
            remote_ready_until=0;
            if (both(HEXCAN_POWER_PARK,HEXCAN_POWER_PARKED|HEXCAN_POWER_RO|HEXCAN_POWER_GOOD,
                     HEXCAN_POWER_WAKE)) {
                /* A reply deasserts after NSS rises. Check both physical
                 * wires after that release to catch a coincident WUP. */
                vTaskDelay(pdMS_TO_TICKS(2)+1);
                slot_board_irq_watch('A',true);
                slot_board_irq_watch('B',true);
                if (!ignition_on() && !wake_line() && gpio_set_level(HOLD_GPIO,0)==ESP_OK) {
                    esp_fill_random(epoch,sizeof(epoch));
                    state=POWER_OFF;
                    earliest=esp_timer_get_time()+OFF_CHECK_US;
                    hexcan_diag_info("park","PARKED awaiting 5V off");
                    break;
                }
            }
            restore();
        }
        break;
    case POWER_OFF:
        if (ignition_on() || wake_line()) { restore(); }
        else if (now>=earliest) {
            if (both(HEXCAN_POWER_STATUS,HEXCAN_POWER_PARKED|HEXCAN_POWER_RO,
                     HEXCAN_POWER_GOOD|HEXCAN_POWER_WAKE)) {
                earliest=esp_timer_get_time()+PARK_AUDIT_US;
            } else { restore(); }
        }
        break;
    case POWER_RESTORE:
        if (gpio_set_level(HOLD_GPIO,1)!=ESP_OK || !slot_uart_power_can_restore()) { break; }
        if (now<earliest) { break; }
        if (both(HEXCAN_POWER_RESUME,HEXCAN_POWER_GOOD|HEXCAN_POWER_RO,HEXCAN_POWER_PARKED) &&
            both(HEXCAN_POWER_STATUS,HEXCAN_POWER_GOOD|HEXCAN_POWER_RO,HEXCAN_POWER_PARKED) &&
            slot_uart_power_end()) {
            state=POWER_RUN;
            ignition_off_at=esp_timer_get_time();
            hexcan_diag_info("park","READY_RO A+B");
            if (remote_pending) {
                remote.op=PAIR_WAKE_READY;
                remote_pending=false;
                remote_ready_until=ignition_off_at+REMOTE_REPLY_US;
                (void)pair_radio_wake_send(&remote);
            }
        } else {
            earliest=esp_timer_get_time()+RECOVERY_RETRY_US;
        }
        break;
    }
    return state!=POWER_RUN;
}
#endif
