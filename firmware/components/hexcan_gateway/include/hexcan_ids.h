#pragma once
#include "canview_wire.h"

#define HEXCAN_IDS_REQUEST 0xf8U
#define HEXCAN_IDS_RESULT 0xf9U
#define HEXCAN_IDS_PACKET 160U
#define HEXCAN_IDS_PAGE_SIZE 24U
#define HEXCAN_IDS_PORTS 3U
#define HEXCAN_IDS_STD_COUNT 2048U
#define HEXCAN_IDS_EXT_COUNT 64U
#define HEXCAN_IDS_END (HEXCAN_IDS_STD_COUNT + HEXCAN_IDS_EXT_COUNT)
#define HEXCAN_IDS_ID_MASK UINT32_C(0x1fffffff)
#define HEXCAN_IDS_EXT UINT32_C(0x20000000)
#define HEXCAN_IDS_RX UINT32_C(0x40000000)
#define HEXCAN_IDS_TX UINT32_C(0x80000000)

typedef struct {
    uint8_t standard[HEXCAN_IDS_STD_COUNT / 4U]; /* Two direction bits per identifier. */
    uint32_t extended[HEXCAN_IDS_EXT_COUNT];     /* Insertion order, stable for paging. */
    uint32_t revision;
    uint8_t extended_count;
    bool overflow;
} hexcan_ids_port_t;

typedef struct {
    uint32_t entries[HEXCAN_IDS_PAGE_SIZE];
    uint32_t boot, revision;
    uint16_t cursor, next;
    uint8_t port, count;
    bool overflow;
} hexcan_ids_page_t;

void hexcan_ids_record(hexcan_ids_port_t *port, uint32_t id, bool extended, bool transmitted);
bool hexcan_ids_snapshot(const hexcan_ids_port_t *ports, uint8_t port, uint16_t cursor, uint32_t boot,
                         hexcan_ids_page_t *out);
size_t hexcan_ids_request(uint32_t token, uint32_t sequence, uint8_t port, uint16_t cursor,
                          uint8_t out[HEXCAN_IDS_PACKET]);
size_t hexcan_ids_reply(const canview_wire_view_t *request, uint32_t token, uint32_t sequence,
                        uint32_t boot, const hexcan_ids_port_t *ports, uint8_t out[HEXCAN_IDS_PACKET]);
bool hexcan_ids_accept(const canview_wire_view_t *response, uint32_t token, uint32_t sequence,
                       uint8_t port, uint16_t cursor, hexcan_ids_page_t *out);

#define HEXCAN_HEALTH_REQUEST 0xfcU
#define HEXCAN_HEALTH_RESULT 0xfdU
typedef struct {
    uint32_t rx_full, evicted, expired, tx_full, tx_expired, bus_lost;
    uint8_t rx_depth, rx_peak, tx_depth, tx_peak;
} hexcan_port_health_t;
typedef struct {
    uint32_t generation, stack_free, first_fault, max_gap_ms;
    hexcan_port_health_t port[HEXCAN_IDS_PORTS];
} hexcan_slot_health_t;
size_t hexcan_health_request(uint32_t token, uint32_t sequence, uint8_t out[HEXCAN_IDS_PACKET]);
size_t hexcan_health_reply(const canview_wire_view_t *request, uint32_t token, uint32_t sequence,
                           const hexcan_slot_health_t *health, uint8_t out[HEXCAN_IDS_PACKET]);
bool hexcan_health_accept(const canview_wire_view_t *response, uint32_t token, uint32_t sequence,
                          hexcan_slot_health_t *out);
