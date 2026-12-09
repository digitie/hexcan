#pragma once
#include "pair_role.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PAIR_PEERS 2
#define PAIR_BINDING_MAX_SIZE 137
typedef struct {
    uint8_t role, mac[6], lmk[16], auth[32];
} pair_peer_config_t;

typedef struct {
    pair_role_t role;
    uint8_t pmk[16];
    unsigned count;
    pair_peer_config_t peers[PAIR_PEERS];
} pair_binding_t;

bool pair_binding_decode(const uint8_t *blob, size_t length, const uint8_t *local, pair_binding_t *out);
