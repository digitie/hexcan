#include "display.h"
#include "tpms_screen.h"
#include "signal_view.h"
#include "bsp/esp-bsp.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"
#include <stdatomic.h>

static atomic_bool lvgl_progress;

static void lvgl_tick_observed(lv_timer_t *timer)
{
    (void)timer;
    atomic_store(&lvgl_progress, true);
}

bool display_take_progress(void)
{
    return atomic_exchange(&lvgl_progress, false);
}

bool display_start(void)
{
    if (bsp_display_start() == NULL || !bsp_display_lock(1000)) {
        return false;
    }
#ifdef HEXCAN_SIGNAL_VIEWER
    if (!signal_screen_create()) { bsp_display_unlock(); return false; }
#else
    tpms_screen_create();
#endif
    lv_timer_t *heartbeat = lv_timer_create(lvgl_tick_observed, 500, NULL);
    bsp_display_unlock();
    if (!heartbeat || bsp_display_backlight_on() != ESP_OK) {
        return false;
    }
    /* Require an actual LVGL dispatch before declaring a trial image healthy. */
    TickType_t started = xTaskGetTickCount();
    while (xTaskGetTickCount() - started < pdMS_TO_TICKS(2000)) {
        if (display_take_progress()) {
            ESP_LOGI("tpms", "Viewer ready on %s, touch %s",
                     bsp_board_variant_to_name(bsp_board_detect()),
                     bsp_display_get_input_dev() != NULL ? "ready" : "unavailable");
            return true;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    ESP_LOGE("tpms", "LVGL did not dispatch its first timer within 2000 ms");
    return false;
}

bool display_update(const tpms_snapshot_t *snapshot)
{
    if (!snapshot || !bsp_display_lock(100)) {
        return false;
    }
    tpms_screen_update(snapshot);
    bsp_display_unlock();
    return true;
}
