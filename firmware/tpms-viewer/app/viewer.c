#include "hexcan_ota.h"
#include "display.h"
#include "mock_input.h"
#include "esp_log.h"
#include "sdkconfig.h"
#include <inttypes.h>

#define TPMS_STALE_MS 2000
#define TPMS_UNAVAILABLE_MS 10000

/** ESP-IDF entry point and single consumer of the mock receiver queue. */
void app_main(void)
{
    if (hexcan_ota_boot()) { return; }
    if (!display_start() || !mock_input_start()) {
        hexcan_ota_health(false);
        ESP_LOGE("tpms", "Display or radio startup failed");
        return;
    }
    hexcan_ota_health(hexcan_ota_display_start());
    mock_input_event_t last = {0};
    mock_input_event_t raw = {0};
    bool have_raw = false;
    bool received = false;
    bool pending = false;
    uint8_t placard_low = 0U;
    for (;;) {
        mock_input_event_t event;
        /* The raw and decoded queues can deliver captures out of time order.
         * At the same millisecond prefer the decoded measurement. */
        if (mock_input_next(&event) &&
            (!received || event.received_ms > last.received_ms ||
             (event.received_ms == last.received_ms && !event.snapshot.donor_raw))) {
            if (received && event.received_ms - last.received_ms >= TPMS_STALE_MS) {
                placard_low = 0U;
            }
            if (event.snapshot.donor_raw) {
                raw = event;
                have_raw = true;
            } else {
                last = event;
                have_raw = false;
                received = pending = true;
            }
        }
        if (have_raw && (!received || !last.snapshot.donor_diag ||
                        mock_input_now_ms() - last.received_ms >= TPMS_STALE_MS)) {
            if (mock_input_now_ms() - raw.received_ms < TPMS_STALE_MS) {
                last = raw;
                received = pending = true;
            }
            have_raw = false;
        }
        if (!received) {
            continue;
        }
        const int64_t age = mock_input_now_ms() - last.received_ms;
        tpms_quality_t quality = last.snapshot.quality;
        if (age >= TPMS_UNAVAILABLE_MS) {
            quality = TPMS_UNAVAILABLE;
        } else if (age >= TPMS_STALE_MS) {
            quality = TPMS_STALE;
        }
        if (last.snapshot.quality != quality) {
            last.snapshot.quality = quality;
            pending = true;
        }
        placard_low = tpms_placard_low_mask(&last.snapshot, placard_low,
                                            CONFIG_HEXCAN_PLACARD_FRONT_TENTH_PSI,
                                            CONFIG_HEXCAN_PLACARD_REAR_TENTH_PSI);
        last.snapshot.placard_low_mask = placard_low;
        if (pending && display_update(&last.snapshot)) {
            const uint16_t *p = last.snapshot.tenth_psi;
            hexcan_diag_info("tpms", "UI seq=%" PRIu32 " quality=%d age_ms=%" PRId64
                     " psi10=%u,%u,%u,%u warn=%u missing=%u temp=%d,%d,%d,%d raw=%d diag=%d placard=%u",
                     last.seq, quality, age, p[0], p[1], p[2], p[3],
                     last.snapshot.warning_mask, last.snapshot.unavailable_mask,
                     last.snapshot.temperature[0], last.snapshot.temperature[1],
                     last.snapshot.temperature[2], last.snapshot.temperature[3],
                     last.snapshot.donor_raw, last.snapshot.donor_diag, placard_low);
            pending = false;
        }
    }
}
