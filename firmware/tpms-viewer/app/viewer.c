#include "hexcan_ota.h"
#include "hexcan_watchdog.h"
#include "display.h"
#include "mock_input.h"
#include "esp_log.h"
#include "sdkconfig.h"
#include <inttypes.h>
#ifdef HEXCAN_SIGNAL_VIEWER
#include "signal_view.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif

#define TPMS_STALE_MS 2000
#define TPMS_UNAVAILABLE_MS 10000

/** ESP-IDF entry point and single consumer of the mock receiver queue. */
void app_main(void)
{
    hexcan_watchdog_start();
    hexcan_watchdog_subscribe();
    if (hexcan_ota_boot()) {
        hexcan_watchdog_unsubscribe();
        return;
    }
    if (!display_start()) {
        ESP_LOGE("tpms", "Display initialization failed; waiting for watchdog recovery");
        hexcan_ota_health(false);
        hexcan_watchdog_wait_for_reset();
    }
#ifdef HEXCAN_SIGNAL_VIEWER
    bool ready = signal_view_start() && hexcan_ota_display_start();
    hexcan_ota_health(ready);
    if (!ready) { hexcan_watchdog_wait_for_reset(); }
    for (;;) {
        if (display_take_progress()) { hexcan_watchdog_feed(); }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
#else
    mock_input_status_t input = mock_input_start();
    if (input != MOCK_INPUT_READY) {
        ESP_LOGE("tpms", "Radio initialization failed");
        hexcan_ota_health(false);
        if (input == MOCK_INPUT_NO_MEMORY) { hexcan_watchdog_wait_for_reset(); }
        hexcan_watchdog_unsubscribe();
        return;
    }
    bool services = hexcan_ota_display_start();
    hexcan_ota_health(services);
    if (!services) {
        ESP_LOGE("tpms", "Display service task creation failed; waiting for watchdog recovery");
        hexcan_watchdog_wait_for_reset();
    }
    mock_input_event_t last = {0};
    mock_input_event_t raw = {0};
    bool have_raw = false;
    bool received = false;
    bool pending = false;
    uint8_t placard_low = 0U;
    for (;;) {
        /* Both the receiver loop and LVGL must advance, even on the waiting screen.
         * A pending update that continually fails to acquire the lock must time out. */
        if (!pending && display_take_progress()) { hexcan_watchdog_feed(); }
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
#endif
}
