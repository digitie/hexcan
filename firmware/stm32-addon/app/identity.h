#pragma once
#include "hexcan_stm_info.h"
/** Reply only to a read-only inventory request once local watchdog health is established. */
size_t addon_identity_reply(const canview_wire_view_t *view,uint8_t out[HEXCAN_STM_INFO_PACKET]);
