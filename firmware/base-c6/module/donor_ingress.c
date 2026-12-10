#include "donor_ingress.h"
#include <string.h>

enum { DONOR_WIRE_BUS = 1, DONOR_BROADCAST = 0x593, DONOR_DIAGNOSTIC = 0x7de,
       DIAGNOSTIC_TIMEOUT_US = 65000, DIAGNOSTIC_LOSS_HOLD_US = 250000 };

void donor_ingress_select(donor_ingress_t *state, uint8_t port, uint32_t generation)
{
    *state = (donor_ingress_t){.port=port, .generation=generation};
}

static canview_wire_can_record_t record(const hexcan_gw_frame_t *frame, uint16_t delta_us)
{
    canview_wire_can_record_t value = {.bus_id=DONOR_WIRE_BUS, .can_id=frame->id,
                                      .dlc=frame->len, .delta_us=delta_us};
    memcpy(value.data, frame->data, frame->len);
    return value;
}

bool donor_ingress_receive(donor_ingress_t *state, uint32_t generation, uint32_t rx_lost,
                           const hexcan_gw_frame_t *frame, uint64_t received_us,
                           canview_wire_can_batch_t *out)
{
    if (!generation || generation != state->generation || state->port >= HEXCAN_GW_PORTS ||
        frame->port != state->port || frame->origin != HEXCAN_GW_RAW || frame->flags ||
        (frame->id != DONOR_BROADCAST && frame->id != DONOR_DIAGNOSTIC)) { return false; }

    canview_wire_can_batch_t *batch = &state->pending;
    if (state->rx_lost != rx_lost) {
        state->loss_seen_us = received_us;
        state->loss_seen = true;
        batch->count = 0;
    }
    if (batch->count && (received_us < batch->base_time_us ||
                         received_us - batch->base_time_us > DIAGNOSTIC_TIMEOUT_US)) {
        batch->count = 0;
    }
    if (state->observed && frame->time_us < state->last_stm_us) {
        batch->count = 0;
        return false;
    }
    state->observed = true;
    state->last_stm_us = frame->time_us;
    state->rx_lost = rx_lost;

    if (frame->id == DONOR_BROADCAST) {
        if (frame->len != 6) { return false; }
        *out = (canview_wire_can_batch_t){.count=1, .base_time_us=received_us};
        out->records[0] = record(frame, 0);
        return true;
    }
    /* Loss is reported for a whole POLL, so queued fragments can straddle it. */
    if (state->loss_seen && (received_us < state->loss_seen_us ||
                            received_us - state->loss_seen_us < DIAGNOSTIC_LOSS_HOLD_US)) {
        return false;
    }
    if (frame->len != 8) {
        batch->count = 0;
        return false;
    }
    static const uint8_t start[] = {0x10, 0x12, 0x61, 0x06};
    if (!memcmp(frame->data, start, sizeof(start))) {
        batch->count = 1;
        batch->base_time_us = received_us;
        batch->records[0] = record(frame, 0);
        state->first_stm_us = frame->time_us;
        return false;
    }
    if (!batch->count || frame->time_us - state->first_stm_us > DIAGNOSTIC_TIMEOUT_US ||
        frame->data[0] != (uint8_t)(0x20U + batch->count)) {
        batch->count = 0;
        return false;
    }
    batch->records[batch->count++] = record(frame, (uint16_t)(frame->time_us - state->first_stm_us));
    if (batch->count != 3) { return false; }
    *out = *batch;
    batch->count = 0;
    return true;
}
