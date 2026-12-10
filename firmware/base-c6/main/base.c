#include "hexcan_ota.h"
#include "pair_radio.h"
#include "tpms_bench.h"
#include "slot_uart.h"
#include "can_console.h"
#include "esp_timer.h"
#include <inttypes.h>

/* The UART worker serializes callbacks from both ports. Throttle samples independently
 * so traffic on a busy HS1 cannot hide another bus. Loss is aggregate per Add-on. */
static void observe(char slot, bool loopback, const canview_wire_can_batch_t *batch)
{
    typedef struct {
        uint32_t frames[3], losses;
        int64_t next[3], loss_report_at;
        uint32_t reported_losses;
    } counters_t;
    static counters_t counts[2];
    counters_t *s = &counts[slot == 'A' ? 0 : 1];
    int64_t now = esp_timer_get_time();
    s->losses += batch->dropped_since_last;
    for (size_t i = 0; i < batch->count; i++) {
        const canview_wire_can_record_t *r = &batch->records[i];
        uint8_t bus = r->bus_id;
        if (bus >= 3) { continue; }
        ++s->frames[bus];
        if (now < s->next[bus]) { continue; }
        hexcan_diag_info("slot", "%c bus=%u %s n=%" PRIu32 " id=%" PRIx32 " dlc=%u data0=%02x",
                         slot, (unsigned)bus, loopback ? "loopback" : "rx", s->frames[bus],
                         r->can_id, (unsigned)r->dlc, (unsigned)r->data[0]);
        s->next[bus] = now + 1000000;
    }
    if (s->losses != s->reported_losses && now >= s->loss_report_at) {
        hexcan_diag_info("slot", "%c lost>=%" PRIu32, slot, s->losses);
        s->reported_losses = s->losses;
        s->loss_report_at = now + 1000000;
    }
}

void app_main(void)
{
    hexcan_ota_set_stage_hook(slot_uart_inhibit);
    if (!hexcan_ota_boot()) {
        bool ready = hexcan_ota_receiver_start_with_console(hexcan_can_console);
        if (ready && pair_radio_local_role() == PAIR_ROLE_CONTROLLER) {
            /* Establish the Display session. Only real donor records supplied
             * by an ingress adapter can populate the default telemetry queue. */
            ready = tpms_bench_start(true) == ESP_OK;
        }
        bool slot_ready = slot_uart_start(observe);
        hexcan_ota_health(ready && slot_ready);
    }
}
