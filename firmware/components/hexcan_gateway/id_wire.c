#include "hexcan_ids.h"

enum { VERSION=1, REQUEST_BYTES=4, RESULT_HEADER=16 };
_Static_assert(RESULT_HEADER + HEXCAN_IDS_PAGE_SIZE * 4U + 40U <= HEXCAN_IDS_PACKET, "ID packet capacity");

static uint16_t read16(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8U));
}

static uint32_t read32(const uint8_t *p)
{
    return read16(p) | ((uint32_t)read16(p + 2) << 16U);
}

static void write16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8U);
}

static void write32(uint8_t *p, uint32_t value)
{
    write16(p, (uint16_t)value);
    write16(p + 2, (uint16_t)(value >> 16U));
}

static bool matches(const canview_wire_view_t *v, uint8_t type, uint32_t token, uint32_t sequence)
{
    return v && v->payload && token && sequence && v->header.message_type == type &&
           v->header.correlation_id == token && v->header.sequence == sequence &&
           !v->header.flags && !v->header.priority && !v->header.sender_time && !v->header.session_id;
}

static size_t encode(uint8_t type, uint32_t token, uint32_t sequence, const uint8_t *payload, size_t length,
                     uint8_t out[HEXCAN_IDS_PACKET])
{
    uint8_t scratch[HEXCAN_IDS_PACKET];
    size_t size = 0;
    canview_wire_header_t h={.message_type=type, .correlation_id=token, .sequence=sequence};
    if (!out || !token || !sequence || canview_uart_packet_encode(&h, payload, length, scratch,
        sizeof(scratch), out, HEXCAN_IDS_PACKET, &size) != CANVIEW_OK) { return 0; }
    return size;
}

size_t hexcan_ids_request(uint32_t token, uint32_t sequence, uint8_t port, uint16_t cursor,
                          uint8_t out[HEXCAN_IDS_PACKET])
{
    if (port >= HEXCAN_IDS_PORTS || cursor >= HEXCAN_IDS_END) { return 0; }
    uint8_t p[REQUEST_BYTES]={VERSION, port};
    write16(p + 2, cursor);
    return encode(HEXCAN_IDS_REQUEST, token, sequence, p, sizeof(p), out);
}

size_t hexcan_ids_reply(const canview_wire_view_t *request, uint32_t token, uint32_t sequence,
                        uint32_t boot, const hexcan_ids_port_t *ports, uint8_t out[HEXCAN_IDS_PACKET])
{
    if (!matches(request, HEXCAN_IDS_REQUEST, token, sequence) || request->payload_size != REQUEST_BYTES ||
        request->payload[0] != VERSION) { return 0; }
    hexcan_ids_page_t page;
    if (!hexcan_ids_snapshot(ports, request->payload[1], read16(request->payload + 2), boot, &page)) { return 0; }
    uint8_t p[RESULT_HEADER + 4U * HEXCAN_IDS_PAGE_SIZE]={VERSION, page.port, page.count, page.overflow};
    write16(p + 4, page.cursor);
    write16(p + 6, page.next);
    write32(p + 8, page.revision);
    write32(p + 12, page.boot);
    for (uint8_t i = 0; i < page.count; ++i) { write32(p + RESULT_HEADER + 4U * i, page.entries[i]); }
    return encode(HEXCAN_IDS_RESULT, token, sequence, p, RESULT_HEADER + 4U * page.count, out);
}

bool hexcan_ids_accept(const canview_wire_view_t *response, uint32_t token, uint32_t sequence,
                       uint8_t port, uint16_t cursor, hexcan_ids_page_t *out)
{
    if (!out || !matches(response, HEXCAN_IDS_RESULT, token, sequence) ||
        response->payload_size < RESULT_HEADER || port >= HEXCAN_IDS_PORTS || cursor >= HEXCAN_IDS_END) { return false; }
    const uint8_t *p = response->payload;
    hexcan_ids_page_t page={.port=p[1], .count=p[2], .overflow=p[3] != 0,
        .cursor=read16(p + 4), .next=read16(p + 6), .revision=read32(p + 8), .boot=read32(p + 12)};
    if (p[0] != VERSION || page.port != port || page.cursor != cursor || p[3] > 1 || !page.boot ||
        page.next <= cursor || page.next > HEXCAN_IDS_END || page.count > HEXCAN_IDS_PAGE_SIZE ||
        page.count > page.next - cursor ||
        (page.next < HEXCAN_IDS_END && page.count != HEXCAN_IDS_PAGE_SIZE) ||
        response->payload_size != RESULT_HEADER + 4U * page.count) { return false; }
    for (uint8_t i = 0; i < page.count; ++i) {
        uint32_t entry = read32(p + RESULT_HEADER + 4U * i);
        if (!(entry & (HEXCAN_IDS_RX | HEXCAN_IDS_TX)) ||
            (!(entry & HEXCAN_IDS_EXT) && (entry & HEXCAN_IDS_ID_MASK) >= HEXCAN_IDS_STD_COUNT)) { return false; }
        page.entries[i] = entry;
    }
    *out = page;
    return true;
}

enum { HEALTH_HEADER = 17, HEALTH_PORT = 28, HEALTH_LENGTH = HEALTH_HEADER + 3 * HEALTH_PORT };
_Static_assert(HEALTH_LENGTH + 40 <= HEXCAN_IDS_PACKET, "health response capacity");

size_t hexcan_health_request(uint32_t token, uint32_t sequence, uint8_t out[HEXCAN_IDS_PACKET])
{
    const uint8_t version = VERSION;
    return encode(HEXCAN_HEALTH_REQUEST, token, sequence, &version, 1, out);
}

size_t hexcan_health_reply(const canview_wire_view_t *request, uint32_t token, uint32_t sequence,
                           const hexcan_slot_health_t *health, uint8_t out[HEXCAN_IDS_PACKET])
{
    if (!health || !matches(request, HEXCAN_HEALTH_REQUEST, token, sequence) ||
        request->payload_size != 1 || request->payload[0] != VERSION) { return 0; }
    uint8_t data[HEALTH_LENGTH] = {VERSION};
    write32(data + 1, health->generation);
    write32(data + 5, health->stack_free);
    write32(data + 9, health->first_fault);
    write32(data + 13, health->max_gap_ms);
    for (unsigned i = 0; i < HEXCAN_IDS_PORTS; ++i) {
        const hexcan_port_health_t *h = &health->port[i];
        uint8_t *p = data + HEALTH_HEADER + i * HEALTH_PORT;
        write32(p, h->rx_full);
        write32(p + 4, h->evicted);
        write32(p + 8, h->expired);
        write32(p + 12, h->tx_full);
        write32(p + 16, h->tx_expired);
        write32(p + 20, h->bus_lost);
        p[24] = h->rx_depth;
        p[25] = h->rx_peak;
        p[26] = h->tx_depth;
        p[27] = h->tx_peak;
    }
    return encode(HEXCAN_HEALTH_RESULT, token, sequence, data, sizeof(data), out);
}

bool hexcan_health_accept(const canview_wire_view_t *response, uint32_t token, uint32_t sequence,
                          hexcan_slot_health_t *out)
{
    if (!out || !matches(response, HEXCAN_HEALTH_RESULT, token, sequence) ||
        response->payload_size != HEALTH_LENGTH || response->payload[0] != VERSION) { return false; }
    const uint8_t *data = response->payload;
    hexcan_slot_health_t health = {.generation = read32(data + 1), .stack_free = read32(data + 5),
        .first_fault = read32(data + 9), .max_gap_ms = read32(data + 13)};
    unsigned queued = 0;
    for (unsigned i = 0; i < HEXCAN_IDS_PORTS; ++i) {
        const uint8_t *p = data + HEALTH_HEADER + i * HEALTH_PORT;
        if (p[24] > p[25] || p[25] > 12 || p[26] > p[27] || p[27] > 3) { return false; }
        queued += p[24];
        health.port[i] = (hexcan_port_health_t){.rx_full = read32(p), .evicted = read32(p + 4),
            .expired = read32(p + 8), .tx_full = read32(p + 12), .tx_expired = read32(p + 16),
            .bus_lost = read32(p + 20), .rx_depth = p[24], .rx_peak = p[25],
            .tx_depth = p[26], .tx_peak = p[27]};
    }
    if (queued > 12) { return false; }
    *out = health;
    return true;
}
