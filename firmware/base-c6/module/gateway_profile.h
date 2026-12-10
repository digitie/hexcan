#pragma once
#include "hexcan_gateway.h"

#define GATEWAY_PORTS 6U
#define GATEWAY_ALIAS_BYTES 13U
#define GATEWAY_PROFILE_BYTES (2U + GATEWAY_PORTS * (10U + 1U + GATEWAY_ALIAS_BYTES))

typedef struct {
    hexcan_gw_config_t config;
    char alias[GATEWAY_PORTS][GATEWAY_ALIAS_BYTES];
} gateway_profile_t;

extern const char *const gateway_port_names[GATEWAY_PORTS];
void gateway_profile_default(gateway_profile_t *profile);
int gateway_profile_port(const gateway_profile_t *profile, const char *name);
bool gateway_profile_alias(gateway_profile_t *profile, unsigned port, const char *alias);
bool gateway_profile_pack(const gateway_profile_t *p, uint8_t out[GATEWAY_PROFILE_BYTES]);
bool gateway_profile_unpack(gateway_profile_t *p, const uint8_t in[GATEWAY_PROFILE_BYTES]);
