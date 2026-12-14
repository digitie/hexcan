#include "stream_wire.h"
#include <string.h>

static void put(uint8_t *p, uint64_t value, unsigned bytes)
{
    for (unsigned i = 0; i < bytes; ++i) { p[i] = (uint8_t)(value >> (8U * i)); }
}

static uint64_t get(const uint8_t *p, unsigned bytes)
{
    uint64_t value = 0;
    for (unsigned i = 0; i < bytes; ++i) { value |= (uint64_t)p[i] << (8U * i); }
    return value;
}

bool stream_valid_filter(hexcan_subscription_t f)
{
    uint32_t limit = f.format == 1 ? 0x7ffU : 0x1fffffffU;
    return f.ports <= 0x3f && f.format <= 2 && f.id <= limit && f.mask <= limit &&
           (f.ports || (!f.format && !f.id && !f.mask));
}

bool stream_matches(hexcan_subscription_t f, const hexcan_gw_frame_t *frame)
{
    return hexcan_gw_frame_valid(frame) && frame->origin == HEXCAN_GW_RAW &&
           (f.ports & (1U << frame->port)) && (!f.format || f.format == ((frame->flags & HEXCAN_GW_IDE) ? 2 : 1)) &&
           !((f.id ^ frame->id) & f.mask);
}

/* HXC1 is authenticated by the same commissioned pair transport as the OTA and log packets. */
size_t stream_encode(const stream_packet_t *p, uint8_t out[STREAM_MAX])
{
    if (!p || !out || !p->cookie || p->kind < STREAM_SUB || p->kind > STREAM_RESUME ||
        (p->kind == STREAM_SUB || p->kind == STREAM_RELIABLE_SUB) != (p->challenge == 0)) { return 0; }
    memset(out, 0, STREAM_HEADER);
    memcpy(out, "HXC1", 4);
    out[4] = p->kind;
    put(out + 8, p->cookie, 8);
    put(out + 16, p->challenge, 8);
    if (p->kind == STREAM_ACK) {
        if (!p->sample.sequence) { return 0; }
        put(out + 24, p->sample.sequence, 4);
        return STREAM_HEADER;
    }
    if (p->kind != STREAM_DATA) {
        if (!stream_valid_filter(p->filter)) { return 0; }
        out[5] = p->filter.ports;
        out[6] = p->filter.format;
        put(out + 24, p->filter.id, 4);
        put(out + 28, p->filter.mask, 4);
        return STREAM_HEADER;
    }
    const hexcan_gw_frame_t *f = &p->sample.frame;
    if (!hexcan_gw_frame_valid(f) || f->origin != HEXCAN_GW_RAW ||
        !p->sample.sequence || !p->sample.generation) { return 0; }
    out[5] = f->port;
    out[6] = f->flags;
    out[7] = f->len;
    put(out + 24, p->sample.generation, 4);
    put(out + 28, p->sample.sequence, 4);
    put(out + 32, p->sample.dropped, 4);
    put(out + 36, f->id, 4);
    put(out + 40, f->time_us, 8);
    unsigned n = (f->flags & HEXCAN_GW_RTR) ? 0 : f->len;
    memcpy(out + 48, f->data, n);
    return 48 + n;
}

bool stream_decode(pair_role_t receiver, pair_role_t sender, const uint8_t *d, size_t n, stream_packet_t *out)
{
    if (!out || !d || n < STREAM_HEADER || memcmp(d, "HXC1", 4)) { return false; }
    bool sub = d[4] == STREAM_SUB || d[4] == STREAM_RELIABLE_SUB;
    bool request = sub || d[4] == STREAM_CONFIRM || d[4] == STREAM_ACK;
    pair_role_t client = request ? sender : receiver;
    if ((request ? receiver : sender) != PAIR_ROLE_CONTROLLER ||
        (client != PAIR_ROLE_DISPLAY && client != PAIR_ROLE_DEBUG)) { return false; }
    stream_packet_t p = {.kind = d[4], .cookie = get(d + 8, 8), .challenge = get(d + 16, 8)};
    if (!p.cookie || sub != (p.challenge == 0)) { return false; }
    if (p.kind == STREAM_ACK) {
        if (n != STREAM_HEADER || d[5] || d[6] || d[7] || get(d + 28, 4)) { return false; }
        p.sample.sequence = get(d + 24, 4);
        if (!p.sample.sequence) { return false; }
    } else if (p.kind == STREAM_DATA) {
        if (n < 48) { return false; }
        hexcan_gw_frame_t *f = &p.sample.frame;
        f->port = d[5];
        f->flags = d[6];
        f->len = d[7];
        f->id = get(d + 36, 4);
        f->time_us = get(d + 40, 8);
        p.sample.generation = get(d + 24, 4);
        p.sample.sequence = get(d + 28, 4);
        p.sample.dropped = get(d + 32, 4);
        unsigned bytes = (f->flags & HEXCAN_GW_RTR) ? 0 : f->len;
        if (!hexcan_gw_frame_valid(f) || n != 48 + bytes || !p.sample.sequence || !p.sample.generation) {
            return false;
        }
        memcpy(f->data, d + 48, bytes);
    } else {
        if ((!request && p.kind != STREAM_CHALLENGE && p.kind != STREAM_RESUME) || n != STREAM_HEADER || d[7]) { return false; }
        p.filter = (hexcan_subscription_t){.ports = d[5], .format = d[6],
            .id = get(d + 24, 4), .mask = get(d + 28, 4)};
        if (!stream_valid_filter(p.filter)) { return false; }
    }
    *out = p;
    return true;
}
