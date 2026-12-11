#include "hexcan_gateway.h"
#include <string.h>

enum { VERSION = 1, REQUEST_HEADER = 8, RESULT_HEADER = 9, STATUS_BYTES = 28, FRAME_HEADER = 16,
       CONFIG_BYTES = 11 * HEXCAN_GW_PORTS, FILTER_BYTES = HEXCAN_GW_SLOT_PORTS * HEXCAN_GW_FILTER_BYTES,
       FILTER_COUNTER_BYTES = 4 * HEXCAN_GW_SLOT_PORTS,
       MAX_RESULT = RESULT_HEADER + 3*STATUS_BYTES + HEXCAN_GW_BATCH*(FRAME_HEADER + 64) + FILTER_COUNTER_BYTES };
_Static_assert(REQUEST_HEADER + FRAME_HEADER + 64 <= sizeof(((hexcan_gw_cache_t *)0)->request), "request capacity");
_Static_assert(MAX_RESULT + 40 <= HEXCAN_GW_PACKET, "result envelope capacity");

static void put32(uint8_t *p, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) { p[i] = (uint8_t)(value >> (i * 8)); }
}
static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

bool hexcan_gw_filter_pack(const hexcan_gw_filter_t *filter, uint8_t out[HEXCAN_GW_FILTER_BYTES])
{
    if (!out || !hexcan_gw_filter_valid(filter)) { return false; }
    memset(out, 0, HEXCAN_GW_FILTER_BYTES);
    out[0] = filter->mode;
    out[1] = filter->count;
    for (unsigned i = 0; i < filter->count; ++i) {
        const hexcan_gw_filter_rule_t *rule = &filter->rule[i];
        uint8_t *p = out + 2U + 11U * i;
        put32(p, rule->id);
        put32(p + 4, rule->mask);
        p[8] = rule->flags;
        p[9] = rule->flag_mask;
        p[10] = rule->origin;
    }
    return true;
}

bool hexcan_gw_filter_unpack(hexcan_gw_filter_t *filter, const uint8_t in[HEXCAN_GW_FILTER_BYTES])
{
    if (!filter || !in || in[1] > HEXCAN_GW_FILTER_RULES) { return false; }
    hexcan_gw_filter_t decoded = {.mode=in[0], .count=in[1]};
    for (unsigned i = 0; i < decoded.count; ++i) {
        const uint8_t *p = in + 2U + 11U * i;
        decoded.rule[i] = (hexcan_gw_filter_rule_t){.id=get32(p), .mask=get32(p + 4),
                                                   .flags=p[8], .flag_mask=p[9], .origin=p[10]};
    }
    if (!hexcan_gw_filter_valid(&decoded)) { return false; }
    for (unsigned i = 2U + 11U * decoded.count; i < HEXCAN_GW_FILTER_BYTES; ++i) {
        if (in[i]) { return false; }
    }
    *filter = decoded;
    return true;
}

static size_t frame_write(uint8_t *p, const hexcan_gw_frame_t *f)
{
    if (!hexcan_gw_frame_valid(f)) { return 0; }
    put32(p, (uint32_t)f->time_us); put32(p+4, (uint32_t)(f->time_us >> 32)); put32(p+8, f->id);
    p[12] = f->port; p[13] = f->flags; p[14] = f->len; p[15] = f->origin;
    size_t data = (f->flags & HEXCAN_GW_RTR) ? 0 : f->len;
    memcpy(p + FRAME_HEADER, f->data, data);
    return FRAME_HEADER + data;
}
static size_t frame_read(const uint8_t *p, size_t size, hexcan_gw_frame_t *f)
{
    if (size < FRAME_HEADER) { return 0; }
    *f = (hexcan_gw_frame_t){.time_us=(uint64_t)get32(p) | ((uint64_t)get32(p+4) << 32), .id=get32(p+8),
                             .port=p[12], .flags=p[13], .len=p[14], .origin=p[15]};
    if (!hexcan_gw_frame_valid(f)) { return 0; }
    size_t data = (f->flags & HEXCAN_GW_RTR) ? 0 : f->len;
    if (data > size - FRAME_HEADER) { return 0; }
    memcpy(f->data, p + FRAME_HEADER, data);
    return FRAME_HEADER + data;
}

static void config_write(uint8_t *p, const hexcan_gw_config_t *c)
{
    for (unsigned i = 0; i < HEXCAN_GW_PORTS; ++i, p += 11) {
        put32(p, c->port[i].nominal_bps); put32(p+4, c->port[i].data_bps);
        p[8] = c->port[i].mode; p[9] = c->port[i].format; p[10] = c->routes[i];
    }
}
static void config_read(const uint8_t *p, hexcan_gw_config_t *c)
{
    for (unsigned i = 0; i < HEXCAN_GW_PORTS; ++i, p += 11) {
        c->port[i] = (hexcan_gw_port_t){.nominal_bps=get32(p), .data_bps=get32(p+4), .mode=p[8], .format=p[9]};
        c->routes[i] = p[10];
    }
}

static bool request_valid(const hexcan_gw_request_t *r)
{
    if (r->slot > 1) { return false; }
    switch (r->op) {
    case HEXCAN_GW_POLL:
    case HEXCAN_GW_STOP:
        return r->dest == 0;
    case HEXCAN_GW_APPLY:
        for (unsigned i = 0; i < HEXCAN_GW_SLOT_PORTS; ++i) {
            if (!hexcan_gw_filter_valid(&r->filter[i])) { return false; }
        }
        return !r->dest && r->generation && hexcan_gw_config_valid(&r->config);
    case HEXCAN_GW_TX:
    case HEXCAN_GW_SEND:
        if (!r->generation || r->dest >= HEXCAN_GW_PORTS || r->dest / 3 != r->slot ||
            !hexcan_gw_frame_valid(&r->frame) || r->frame.origin != HEXCAN_GW_RAW ||
            ((r->frame.flags & HEXCAN_GW_FD) && r->dest % 3 == 2)) { return false; }
        return r->op == HEXCAN_GW_TX ? (r->frame.port / 3 != r->slot) :
                                      (r->frame.port == r->dest && !(r->frame.flags & HEXCAN_GW_ESI));
    default:
        return false;
    }
}

static size_t packet(uint8_t type, uint32_t token, uint32_t seq, const uint8_t *p, size_t n,
                     uint8_t out[HEXCAN_GW_PACKET])
{
    uint8_t scratch[HEXCAN_GW_PACKET];
    size_t size = 0;
    canview_wire_header_t h = {.message_type=type, .sequence=seq, .correlation_id=token};
    if (!out || !seq || !token || canview_uart_packet_encode(&h, p, n, scratch, sizeof(scratch),
        out, HEXCAN_GW_PACKET, &size) != CANVIEW_OK) { return 0; }
    return size;
}
static bool matches(const canview_wire_view_t *v, uint8_t type, uint32_t token, uint32_t seq)
{
    return v && v->payload && token && seq && v->header.message_type == type && v->header.sequence == seq &&
           v->header.correlation_id == token && !v->header.priority && !v->header.flags &&
           !v->header.sender_time && !v->header.session_id;
}

size_t hexcan_gw_encode(uint32_t token, uint32_t seq, const hexcan_gw_request_t *r, uint8_t out[HEXCAN_GW_PACKET])
{
    if (!r || !request_valid(r)) { return 0; }
    uint8_t p[HEXCAN_GW_REQUEST_BYTES] = {VERSION, r->op, r->slot, r->dest};
    put32(p+4, r->generation);
    size_t size = REQUEST_HEADER;
    if (r->op == HEXCAN_GW_APPLY) {
        config_write(p+size, &r->config);
        size += CONFIG_BYTES;
        if (hexcan_gw_filters_enabled(r->filter)) {
            for (unsigned i = 0; i < HEXCAN_GW_SLOT_PORTS; ++i, size += HEXCAN_GW_FILTER_BYTES) {
                if (!hexcan_gw_filter_pack(&r->filter[i], p + size)) { return 0; }
            }
        }
    }
    if (r->op == HEXCAN_GW_TX || r->op == HEXCAN_GW_SEND) { size += frame_write(p+size, &r->frame); }
    return packet(HEXCAN_GW_REQUEST, token, seq, p, size, out);
}

static bool request_read(const uint8_t *p, size_t size, hexcan_gw_request_t *r)
{
    if (size < REQUEST_HEADER || p[0] != VERSION) { return false; }
    *r = (hexcan_gw_request_t){.op=p[1], .slot=p[2], .dest=p[3], .generation=get32(p+4)};
    size -= REQUEST_HEADER; p += REQUEST_HEADER;
    if (r->op == HEXCAN_GW_APPLY) {
        if (size != CONFIG_BYTES && size != CONFIG_BYTES + FILTER_BYTES) { return false; }
        config_read(p, &r->config);
        if (size > CONFIG_BYTES) {
            for (unsigned i = 0; i < HEXCAN_GW_SLOT_PORTS; ++i) {
                if (!hexcan_gw_filter_unpack(&r->filter[i], p + CONFIG_BYTES + i * HEXCAN_GW_FILTER_BYTES)) {
                    return false;
                }
            }
            if (!hexcan_gw_filters_enabled(r->filter)) { return false; }
        }
    } else if (r->op == HEXCAN_GW_TX || r->op == HEXCAN_GW_SEND) {
        if (size < FRAME_HEADER || frame_read(p, size, &r->frame) != size) { return false; }
    } else if (size) { return false; }
    return request_valid(r);
}

static bool status_valid(const hexcan_gw_status_t *s)
{
    return s->mode <= HEXCAN_GW_RW && s->format <= HEXCAN_GW_FORMAT_AUTO &&
           s->state <= HEXCAN_GW_AMBIGUOUS && !(s->observed & 0xf8U);
}
static void status_write(uint8_t *p, const hexcan_gw_status_t *s)
{
    put32(p,s->nominal_bps); put32(p+4,s->data_bps); put32(p+8,s->rx_count); put32(p+12,s->tx_count);
    put32(p+16,s->rx_lost); put32(p+20,s->tx_lost); p[24]=s->mode; p[25]=s->format; p[26]=s->state; p[27]=s->observed;
}
static void status_read(const uint8_t *p, hexcan_gw_status_t *s)
{
    *s = (hexcan_gw_status_t){.nominal_bps=get32(p), .data_bps=get32(p+4), .rx_count=get32(p+8), .tx_count=get32(p+12),
        .rx_lost=get32(p+16), .tx_lost=get32(p+20), .mode=p[24], .format=p[25], .state=p[26], .observed=p[27]};
}
static bool outcome_valid(uint8_t op, uint8_t status)
{
    if (op < HEXCAN_GW_POLL || op > HEXCAN_GW_SEND || status > HEXCAN_GW_FAILED) { return false; }
    if (op == HEXCAN_GW_TX || op == HEXCAN_GW_SEND) { return status != HEXCAN_GW_OK; }
    return status != HEXCAN_GW_QUEUED;
}
static size_t result_encode(uint32_t token, uint32_t seq, const hexcan_gw_result_t *r, uint8_t out[HEXCAN_GW_PACKET])
{
    if (r->slot > 1 || r->count > HEXCAN_GW_BATCH || !outcome_valid(r->op,r->status)) { return 0; }
    uint8_t p[MAX_RESULT] = {VERSION, r->op, r->slot, r->status};
    put32(p+4,r->generation); p[8]=r->count;
    size_t size = RESULT_HEADER;
    for (unsigned i = 0; i < 3; ++i, size += STATUS_BYTES) {
        if (!status_valid(&r->port[i])) { return 0; }
        status_write(p+size,&r->port[i]);
    }
    for (unsigned i = 0; i < r->count; ++i) {
        if (r->frames[i].port / 3 != r->slot) { return 0; }
        size_t n = frame_write(p+size,&r->frames[i]);
        if (!n) { return 0; }
        size += n;
    }
    if (r->filters_active) {
        for (unsigned i = 0; i < HEXCAN_GW_SLOT_PORTS; ++i, size += 4) { put32(p + size, r->filtered[i]); }
    }
    return packet(HEXCAN_GW_RESULT,token,seq,p,size,out);
}

size_t hexcan_gw_reply(hexcan_gw_cache_t *cache, uint32_t token, uint32_t seq, const canview_wire_view_t *view,
                       hexcan_gw_handler_t handle, void *ctx, uint8_t out[HEXCAN_GW_PACKET])
{
    if (!cache) { return 0; }
    cache->fresh = false;
    if (!out || !handle || !matches(view,HEXCAN_GW_REQUEST,token,seq) ||
        view->payload_size > sizeof(cache->request)) { return 0; }
    if (cache->token == token && cache->sequence == seq) {
        if (cache->request_len != view->payload_size || memcmp(cache->request,view->payload,cache->request_len)) { return 0; }
        if (out != cache->result) { memcpy(out,cache->result,cache->result_len); }
        return cache->result_len;
    }
    hexcan_gw_request_t request;
    if (!request_read(view->payload,view->payload_size,&request)) { return 0; }
    cache->token=token; cache->sequence=seq; cache->request_len=view->payload_size; cache->result_len=0;
    memcpy(cache->request,view->payload,view->payload_size);
    hexcan_gw_result_t result = {.op=request.op, .slot=request.slot, .status=HEXCAN_GW_REFUSED};
    handle(ctx,&request,&result);
    cache->fresh=true;
    if (result.op == request.op && result.slot == request.slot) {
        cache->result_len=result_encode(token,seq,&result,cache->result);
        if (out != cache->result) { memcpy(out,cache->result,cache->result_len); }
    }
    return cache->result_len;
}

bool hexcan_gw_accept(const canview_wire_view_t *v, uint32_t token, uint32_t seq,
                      uint8_t op, hexcan_gw_result_t *out)
{
    if (!out) { return false; }
    *out=(hexcan_gw_result_t){0};
    if (!matches(v,HEXCAN_GW_RESULT,token,seq) || v->payload_size < RESULT_HEADER + 3*STATUS_BYTES ||
        v->payload_size > MAX_RESULT) { return false; }
    const uint8_t *p=v->payload;
    hexcan_gw_result_t r={.op=p[1], .slot=p[2], .status=p[3], .generation=get32(p+4), .count=p[8]};
    if (p[0] != VERSION || r.op != op || r.slot > 1 || !outcome_valid(op,r.status) || r.count > HEXCAN_GW_BATCH) {
        return false;
    }
    size_t used=RESULT_HEADER;
    for (unsigned i = 0; i < 3; ++i, used += STATUS_BYTES) {
        status_read(p+used,&r.port[i]);
        if (!status_valid(&r.port[i])) { return false; }
    }
    for (unsigned i = 0; i < r.count; ++i) {
        size_t n=frame_read(p+used,v->payload_size-used,&r.frames[i]);
        if (!n || r.frames[i].port / 3 != r.slot) { return false; }
        used += n;
    }
    if (v->payload_size - used == FILTER_COUNTER_BYTES) {
        r.filters_active = true;
        for (unsigned i = 0; i < HEXCAN_GW_SLOT_PORTS; ++i, used += 4) { r.filtered[i] = get32(p + used); }
    }
    if (used != v->payload_size) { return false; }
    *out=r;
    return true;
}
