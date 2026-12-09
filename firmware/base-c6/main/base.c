#include "hexcan_ota.h"
#include "pair_radio.h"
#include "tpms_bench.h"
#include "slot_uart.h"
#include "esp_timer.h"
#include <inttypes.h>

/* Runs only on the UART1 worker. Expose one raw sample per second for bring-up. */
static void observe(char slot, bool loopback, const canview_wire_can_batch_t *batch)
{
    static uint32_t frames, losses, reported_losses;
    static int64_t next;
    frames += batch->count;
    losses += batch->dropped_since_last;
    int64_t now = esp_timer_get_time();
    if (batch->count && now >= next) {
        const canview_wire_can_record_t *r = &batch->records[0];
        hexcan_diag_info("slot", "%c HS1 %s n=%" PRIu32 " lost>=%" PRIu32
                         " id=%" PRIx32 " dlc=%u data0=%02x", slot,
                         loopback ? "loopback" : "monitor", frames, losses,
                         r->can_id, (unsigned)r->dlc, (unsigned)r->data[0]);
        next = now + 1000000;
        reported_losses = losses;
    } else if (!batch->count && now >= next && losses != reported_losses) {
        hexcan_diag_info("slot", "%c HS1 %s empty n=%" PRIu32 " lost>=%" PRIu32, slot,
                         loopback ? "loopback" : "monitor", frames, losses);
        next = now + 1000000;
        reported_losses = losses;
    }
}

void app_main(void)
{
    if (!hexcan_ota_boot()) {
        bool ready = hexcan_ota_receiver_start();
        if (ready && pair_radio_local_role() == PAIR_ROLE_CONTROLLER) {
            /* Establish the Display session. Only real donor records supplied
             * by an ingress adapter can populate the default telemetry queue. */
            ready = tpms_bench_start(true) == ESP_OK;
        }
        bool slot_ready = slot_uart_start(observe);
        hexcan_ota_health(ready && slot_ready);
    }
}
