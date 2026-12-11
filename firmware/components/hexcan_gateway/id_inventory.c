#include "hexcan_ids.h"

void hexcan_ids_record(hexcan_ids_port_t *port, uint32_t id, bool extended, bool transmitted)
{
    if (extended) {
        if (id > HEXCAN_IDS_ID_MASK) { return; }
        uint32_t direction = transmitted ? HEXCAN_IDS_TX : HEXCAN_IDS_RX;
        for (uint8_t i = 0; i < port->extended_count; ++i) {
            uint32_t *entry = &port->extended[i];
            if ((*entry & HEXCAN_IDS_ID_MASK) == id) {
                if (!(*entry & direction)) { *entry |= direction; ++port->revision; }
                return;
            }
        }
        if (port->extended_count < HEXCAN_IDS_EXT_COUNT) {
            port->extended[port->extended_count++] = id | HEXCAN_IDS_EXT | direction;
            ++port->revision;
        } else if (!port->overflow) {
            port->overflow = true;
            ++port->revision;
        }
    } else if (id < HEXCAN_IDS_STD_COUNT) {
        unsigned shift = (id % 4U) * 2U;
        uint8_t mask = (uint8_t)((transmitted ? 2U : 1U) << shift);
        if (!(port->standard[id / 4U] & mask)) {
            port->standard[id / 4U] |= mask;
            ++port->revision;
        }
    }
}

bool hexcan_ids_snapshot(const hexcan_ids_port_t *ports, uint8_t port, uint16_t cursor, uint32_t boot,
                         hexcan_ids_page_t *out)
{
    if (!ports || !out || !boot || port >= HEXCAN_IDS_PORTS || cursor >= HEXCAN_IDS_END) { return false; }
    const hexcan_ids_port_t *source = &ports[port];
    *out = (hexcan_ids_page_t){.port=port, .cursor=cursor, .boot=boot,
                              .revision=source->revision, .overflow=source->overflow};
    const uint16_t end = (uint16_t)(HEXCAN_IDS_STD_COUNT + source->extended_count);
    while (cursor < end && out->count < HEXCAN_IDS_PAGE_SIZE) {
        uint32_t entry;
        if (cursor < HEXCAN_IDS_STD_COUNT) {
            uint32_t directions = (source->standard[cursor / 4U] >> ((cursor % 4U) * 2U)) & 3U;
            entry = directions ? (cursor | (directions << 30U)) : 0;
        } else {
            entry = source->extended[cursor - HEXCAN_IDS_STD_COUNT];
        }
        if (entry) { out->entries[out->count++] = entry; }
        ++cursor;
    }
    out->next = cursor < end ? cursor : HEXCAN_IDS_END;
    return true;
}
