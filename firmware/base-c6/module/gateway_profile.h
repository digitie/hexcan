#pragma once
#include "hexcan_gateway.h"

#define GATEWAY_PORTS 6U
#define GATEWAY_ALIAS_BYTES 13U
#define GATEWAY_PROFILE_V1_BYTES (2U + GATEWAY_PORTS * (11U + GATEWAY_ALIAS_BYTES))
#define GATEWAY_PROFILE_V2_BYTES (GATEWAY_PROFILE_V1_BYTES + 1U)
#define GATEWAY_PROFILE_BYTES (GATEWAY_PROFILE_V2_BYTES + GATEWAY_PORTS * HEXCAN_GW_FILTER_BYTES)

typedef struct {
    hexcan_gw_config_t config;
    hexcan_gw_filter_t filter[GATEWAY_PORTS];
    char alias[GATEWAY_PORTS][GATEWAY_ALIAS_BYTES];
    uint8_t donor; /* 0 disabled, 1..6 selects a physical port. */
} gateway_profile_t;

extern const char *const gateway_port_names[GATEWAY_PORTS];
void gateway_profile_default(gateway_profile_t *profile);
int gateway_profile_port(const gateway_profile_t *profile, const char *name);
bool gateway_profile_alias(gateway_profile_t *profile, unsigned port, const char *alias);
bool gateway_profile_pack(const gateway_profile_t *p, uint8_t out[GATEWAY_PROFILE_BYTES]);
bool gateway_profile_unpack(gateway_profile_t *p, const uint8_t *in, size_t size);

typedef struct {
    uint8_t bytes[GATEWAY_PROFILE_BYTES];
    size_t size, used;
    uint32_t checksum;
} gateway_import_t;

uint32_t gateway_profile_crc(const uint8_t *bytes, size_t size);
bool gateway_profile_begin(gateway_import_t *session, size_t size, uint32_t crc);
bool gateway_profile_write(gateway_import_t *session, size_t offset, const uint8_t *block, size_t size);
bool gateway_profile_finish(gateway_import_t *session, gateway_profile_t *draft);
