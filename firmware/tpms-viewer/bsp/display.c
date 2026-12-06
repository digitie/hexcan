#include "display.h"
#include "tpms_screen.h"
#include "bsp/esp-bsp.h"
#include "esp_log.h"

bool display_start(void)
{
    if (bsp_display_start() == NULL || !bsp_display_lock(1000)) {
        return false;
    }
    tpms_screen_create();
    bsp_display_unlock();
    if (bsp_display_backlight_on() != ESP_OK) {
        return false;
    }
    ESP_LOGI("tpms", "Viewer ready on %s, touch %s",
             bsp_board_variant_to_name(bsp_board_detect()),
             bsp_display_get_input_dev() != NULL ? "ready" : "unavailable");
    return true;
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
