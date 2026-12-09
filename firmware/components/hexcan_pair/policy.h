#pragma once
#include "pair_role.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* HXU1 kinds from the relay are OFFER, DATA_REPLY and CLOSE; the target
 * replies with READ and RESULT. The HCP1 bench can assume either service role. */
static inline bool pair_update_direction(pair_role_t role, const uint8_t *frame, size_t size, bool outgoing)
{
    if (size < 32) { return false; }
    uint32_t kind;
    memcpy(&kind, frame + 4, sizeof(kind));
    if (kind < 1 || kind > 5) { return false; }
    if (role == PAIR_ROLE_LEGACY) { return true; }
    bool from_debug = outgoing ? role == PAIR_ROLE_DEBUG : role != PAIR_ROLE_DEBUG;
    return from_debug == (kind == 1 || kind == 3 || kind == 5);
}
