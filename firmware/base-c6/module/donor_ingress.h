#pragma once
#include "hexcan_gateway.h"

#define DONOR_INGRESS_OFF UINT8_MAX

typedef struct {
    uint32_t generation, rx_lost;
    uint64_t last_stm_us, first_stm_us, loss_seen_us;
    uint8_t port;
    bool observed, loss_seen;
    canview_wire_can_batch_t pending;
} donor_ingress_t;

void donor_ingress_select(donor_ingress_t *state, uint8_t port, uint32_t generation);
/* Copies a complete donor broadcast or passive diagnostic result into out.
 * Controller and STM clocks remain distinct. Only STM deltas cross the wire. */
bool donor_ingress_receive(donor_ingress_t *state, uint32_t generation, uint32_t rx_lost,
                           const hexcan_gw_frame_t *frame, uint64_t received_us,
                           canview_wire_can_batch_t *out);
