#pragma once
#include "hexcan_gateway.h"
#include "hexcan_ids.h"
void addon_gateway_health(hexcan_slot_health_t *out);
bool addon_gateway_active(void);
#ifdef HEXCAN_PARK_POWER
void addon_gateway_power_lost(void);
#endif
bool addon_gateway_observing(void);
bool addon_gateway_legacy(void);
bool addon_gateway_timeout(void);
bool addon_gateway_stop(void);
bool addon_gateway_service(uint32_t now);
void addon_gateway_command(void *context,const hexcan_gw_request_t *r,hexcan_gw_result_t *out);
