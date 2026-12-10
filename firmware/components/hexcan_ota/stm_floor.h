#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t release;
    uint8_t digest[32];
} stm_floor_t;
/* Per physical UID, shared by sockets. All callers hold the OTA transaction lock. */
bool hexcan_stm_floor_read(const uint8_t uid[12], stm_floor_t *out);
bool hexcan_stm_floor_confirm(const uint8_t uid[12], const stm_floor_t *verified);
