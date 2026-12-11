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
