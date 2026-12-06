#pragma once
#include "tpms.h"

/** Mount once at startup. Caller owns the LVGL lock. */
void tpms_screen_create(void);

/** Copy the latest receiver snapshot. Call from the UI context after screen creation. */
void tpms_screen_update(const tpms_snapshot_t *snapshot);
