#pragma once
#include <stdbool.h>

/** Start the board display and mount the TPMS screen under the LVGL lock. */
bool display_start(void);

/** True once per observed LVGL timer advance, including with a static screen. Single reader. */
bool display_take_progress(void);

#include "tpms.h"

/** Apply the receiver state on the LVGL thread boundary. */
bool display_update(const tpms_snapshot_t *snapshot);
