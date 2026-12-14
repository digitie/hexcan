#pragma once
#include "hexcan_gateway.h"
#include "hexcan_ids.h"

typedef struct {
    bool active, online, supported, filters_active;
    uint32_t generation, accepted, dropped, refused;
    int64_t sampled_us;
    uint32_t spi_blocks, route_us[8];
    uint32_t queue_full, expired;
    uint8_t queued, peak, capacity; /* C6 pending TX, excluding the in-flight request. */
    hexcan_slot_health_t health;
    bool health_valid;
    hexcan_gw_status_t port[3];
    uint32_t filtered[HEXCAN_GW_SLOT_PORTS];
} slot_gateway_status_t;

typedef void (*slot_gateway_frame_fn)(char slot, uint32_t generation, const hexcan_gw_frame_t *frame);
/** Register before startup. Callback borrows a frame for this call on the SPI worker. */
void slot_uart_gateway_listen(slot_gateway_frame_fn receive);
/** Local task only. Bounded wait for the actual applied generation and modes. */
bool slot_uart_gateway_apply(char slot, uint32_t generation, const hexcan_gw_config_t *config,
                             const hexcan_gw_filter_t filters[HEXCAN_GW_SLOT_PORTS],
                             slot_gateway_status_t *out);
bool slot_uart_gateway_status(char slot, slot_gateway_status_t *out);
/** Local task only. Requests one live, read-only page by physical port. */
bool slot_uart_gateway_ids(uint8_t port, uint16_t cursor, hexcan_ids_page_t *out);
/** Nonblocking. Source remains the original global port. Destination is also global. */
bool slot_uart_gateway_forward(char source, char destination, uint8_t dest_global_port,
                               uint32_t generation, const hexcan_gw_frame_t *original);
/** Nonblocking explicit local submission, accepted/refused counters reflect the STM response. */
bool slot_uart_gateway_send(uint32_t generation, const hexcan_gw_frame_t *frame);
/** Local task only. Drop local authority and wait out any in-flight STM lease. */
void slot_uart_gateway_stop(void);
/** Local task only. Retire a socket and any peer joined by a cross-slot route. */
void slot_uart_gateway_stop_slot(char slot);
