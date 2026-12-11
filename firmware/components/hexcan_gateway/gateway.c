#include "hexcan_gateway.h"
#include <string.h>

void hexcan_gw_defaults(hexcan_gw_config_t *c)
{
    if (!c) { return; }
    memset(c, 0, sizeof(*c));
    for (unsigned i = 0; i < HEXCAN_GW_PORTS; ++i) {
        c->port[i].nominal_bps = i % 3 == 2 ? 125000U : 500000U;
    }
}

static bool port_valid(unsigned i, const hexcan_gw_port_t *p)
{
    uint32_t nominal = p->nominal_bps, data = p->data_bps;
    if (p->mode > HEXCAN_GW_RW || p->format > HEXCAN_GW_FORMAT_AUTO) { return false; }
    if (i % 3 == 2) {
        return p->format == HEXCAN_GW_FORMAT_CLASSIC && !data &&
               (!nominal || nominal == 50000 || nominal == 100000 || nominal == 125000);
    }
    if (nominal && nominal != 125000 && nominal != 250000 && nominal != 500000 && nominal != 1000000) {
        return false;
    }
    if (p->format < HEXCAN_GW_FORMAT_BRS) { return !data; }
    return !data || ((data == 1000000 || data == 2000000 || data == 4000000) && data >= nominal);
}

static unsigned capacity(uint8_t format)
{
    return format == HEXCAN_GW_FORMAT_AUTO ? HEXCAN_GW_FORMAT_BRS : format;
}

bool hexcan_gw_config_valid(const hexcan_gw_config_t *c)
{
    if (!c) { return false; }
    uint8_t paths[HEXCAN_GW_PORTS];
    for (unsigned i = 0; i < HEXCAN_GW_PORTS; ++i) {
        uint8_t edges = c->routes[i];
        if (!port_valid(i, &c->port[i]) || (edges & 0xc0U) || (edges & (1U << i))) { return false; }
        for (unsigned dest = 0; dest < HEXCAN_GW_PORTS; ++dest) {
            if ((edges & (1U << dest)) && (c->port[dest].mode != HEXCAN_GW_RW ||
                capacity(c->port[i].format) > capacity(c->port[dest].format))) { return false; }
        }
        paths[i] = edges;
    }
    /* A reciprocal pair may also feed a downstream monitor. A third port
     * reachable in both directions would introduce another feedback path. */
    for (unsigned via = 0; via < HEXCAN_GW_PORTS; ++via) {
        for (unsigned from = 0; from < HEXCAN_GW_PORTS; ++from) {
            if (paths[from] & (1U << via)) { paths[from] |= paths[via]; }
        }
    }
    for (unsigned i = 0; i < HEXCAN_GW_PORTS; ++i) {
        unsigned reciprocal = 0;
        for (unsigned j = 0; j < HEXCAN_GW_PORTS; ++j) {
            if (i != j && (paths[i] & (1U << j)) && (paths[j] & (1U << i))) { ++reciprocal; }
        }
        if (reciprocal > 1) { return false; }
    }
    return true;
}

bool hexcan_gw_frame_valid(const hexcan_gw_frame_t *f)
{
    if (!f || f->port >= HEXCAN_GW_PORTS || f->origin > HEXCAN_GW_ECHO || (f->flags & 0xe0U) ||
        f->id > ((f->flags & HEXCAN_GW_IDE) ? 0x1fffffffUL : 0x7ffUL)) { return false; }
    if (!(f->flags & HEXCAN_GW_FD)) { return f->len <= 8 && !(f->flags & (HEXCAN_GW_BRS | HEXCAN_GW_ESI)); }
    if ((f->flags & HEXCAN_GW_RTR) || f->port % 3 == 2) { return false; }
    return f->len <= 8 || f->len == 12 || f->len == 16 || f->len == 20 || f->len == 24 ||
           f->len == 32 || f->len == 48 || f->len == 64;
}

bool hexcan_gw_frame_fits(const hexcan_gw_port_t *p, const hexcan_gw_frame_t *f)
{
    if (!p || p->format > HEXCAN_GW_FORMAT_AUTO || !hexcan_gw_frame_valid(f)) { return false; }
    if (f->flags & HEXCAN_GW_BRS) { return capacity(p->format) >= HEXCAN_GW_FORMAT_BRS; }
    return !(f->flags & HEXCAN_GW_FD) || capacity(p->format) >= HEXCAN_GW_FORMAT_FD;
}

bool hexcan_gw_filter_valid(const hexcan_gw_filter_t *filter)
{
    if (!filter || filter->mode > HEXCAN_GW_FILTER_OFF || filter->count > HEXCAN_GW_FILTER_RULES ||
        (filter->mode == HEXCAN_GW_FILTER_MATCH) != (filter->count != 0)) { return false; }
    for (unsigned i = 0; i < filter->count; ++i) {
        const hexcan_gw_filter_rule_t *rule = &filter->rule[i];
        uint32_t limit = (rule->flags & HEXCAN_GW_IDE) ? 0x1fffffffU : 0x7ffU;
        const uint8_t supported = HEXCAN_GW_IDE | HEXCAN_GW_RTR | HEXCAN_GW_FD | HEXCAN_GW_BRS;
        if (!(rule->flag_mask & HEXCAN_GW_IDE) || (rule->flag_mask & ~supported) ||
            (rule->flags & ~rule->flag_mask) || rule->origin > HEXCAN_GW_ORIGIN_ECHO ||
            rule->id > limit || rule->mask > limit) { return false; }
    }
    return true;
}

bool hexcan_gw_filter_matches(const hexcan_gw_filter_t *filter, const hexcan_gw_frame_t *frame)
{
    if (filter->mode == HEXCAN_GW_FILTER_ALL) { return true; }
    for (unsigned i = 0; i < filter->count; ++i) {
        const hexcan_gw_filter_rule_t *rule = &filter->rule[i];
        if ((!rule->origin || rule->origin == frame->origin + 1U) &&
            ((frame->flags ^ rule->flags) & rule->flag_mask) == 0 &&
            ((frame->id ^ rule->id) & rule->mask) == 0) { return true; }
    }
    return false;
}

bool hexcan_gw_filters_enabled(const hexcan_gw_filter_t filters[HEXCAN_GW_SLOT_PORTS])
{
    for (unsigned i = 0; i < HEXCAN_GW_SLOT_PORTS; ++i) {
        if (filters[i].mode != HEXCAN_GW_FILTER_ALL) { return true; }
    }
    return false;
}

uint8_t hexcan_gw_destinations(const hexcan_gw_config_t *c, const hexcan_gw_frame_t *f)
{
    if (!c || !hexcan_gw_frame_valid(f) || f->origin != HEXCAN_GW_RAW ||
        !hexcan_gw_frame_fits(&c->port[f->port], f)) { return 0; }
    uint8_t result = 0;
    for (unsigned dest = 0; dest < HEXCAN_GW_PORTS; ++dest) {
        if (dest != f->port && (c->routes[f->port] & (1U << dest)) && c->port[dest].mode == HEXCAN_GW_RW &&
            (dest % 3 != 2 || !(f->flags & HEXCAN_GW_FD)) &&
            hexcan_gw_frame_fits(&c->port[dest], f)) { result |= (uint8_t)(1U << dest); }
    }
    return result;
}
