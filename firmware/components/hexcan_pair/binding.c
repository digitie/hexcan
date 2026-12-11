#include "binding.h"
#include <string.h>

enum { HCP1_SIZE = 80, HCP2_HEADER = 27, HCP2_PEER = 55,
       HCP2_SIZE = HCP2_HEADER + PAIR_PEERS * HCP2_PEER };

static bool valid_peer(const uint8_t *peer, const uint8_t *local)
{
    static const uint8_t zero[6];
    return !(peer[0] & 1U) && memcmp(peer, zero, 6) && memcmp(peer, local, 6);
}

bool pair_binding_decode(const uint8_t *blob, size_t length, const uint8_t *local, pair_binding_t *out)
{
    if (length == HCP1_SIZE && !memcmp(blob, "HCP1", 4)) {
        if (memcmp(blob + 4, local, 6) || !valid_peer(blob + 10, local)) { return false; }
        out->count = 1;
        out->role = PAIR_ROLE_LEGACY;
        out->peers[0].role = PAIR_ROLE_LEGACY;
        memcpy(out->peers[0].mac, blob + 10, 6);
        memcpy(out->pmk, blob + 16, 16);
        memcpy(out->peers[0].lmk, blob + 32, 16);
        memcpy(out->peers[0].auth, blob + 48, 32);
        return true;
    }
    if (length != HCP2_SIZE || memcmp(blob, "HCP2", 4) ||
        blob[4] < PAIR_ROLE_CONTROLLER || blob[4] > PAIR_ROLE_DEBUG || memcmp(blob + 5, local, 6)) {
        return false;
    }
    out->role = (pair_role_t)blob[4];
    out->count = PAIR_PEERS;
    memcpy(out->pmk, blob + 11, 16);
    _Static_assert(sizeof(pair_peer_config_t) == HCP2_PEER, "HCP2 peer layout");
    memcpy(out->peers, blob + HCP2_HEADER, sizeof(out->peers));
    const pair_peer_config_t *first = &out->peers[0], *second = &out->peers[1];
    if (first->role == second->role || !memcmp(first->mac, second->mac, 6)) { return false; }
    for (unsigned i = 0; i < out->count; ++i) {
        const pair_peer_config_t *p = &out->peers[i];
        if (p->role < PAIR_ROLE_CONTROLLER || p->role > PAIR_ROLE_DEBUG ||
            p->role == out->role || !valid_peer(p->mac, local)) { return false; }
    }
    return true;
}


_Static_assert(HCP2_SIZE == PAIR_BINDING_MAX_SIZE, "pair binding size");
