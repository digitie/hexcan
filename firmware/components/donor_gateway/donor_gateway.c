#include "donor_gateway.h"
#include <string.h>

bool donor_gateway_step(const donor_rule_t *r, const donor_gate_t *gate, const donor_input_t *in,
                        uint32_t now, donor_schedule_t *state, donor_output_t *out)
{
    if (!r || !gate || !state || !out || !gate->tx_enabled || !gate->bus_healthy ||
        !gate->vehicle_awake || !r->dlc || r->dlc > 8 || r->donor_id > 0x7ff ||
        !r->min_interval_ms || r->min_interval_ms > INT32_MAX ||
        (state->emitted && now - state->last_emit_ms < r->min_interval_ms)) {
        return false;
    }
    const uint8_t *data;
    if (r->kind == DONOR_COPY_CLASSIC) {
        if (!in || !in->vehicle_rx_standard_data || in->id != r->vehicle_id || in->id > 0x7ff ||
            in->dlc != r->dlc || !r->max_source_age_ms || r->max_source_age_ms > INT32_MAX ||
            now - in->sampled_ms > r->max_source_age_ms ||
            (state->emitted && (in->sampled_ms - state->last_sample_ms == 0 ||
                                in->sampled_ms - state->last_sample_ms > INT32_MAX))) {
            return false;
        }
        state->last_sample_ms = in->sampled_ms;
        data = in->data;
    } else if (r->kind == DONOR_PERIODIC_CONSTANT) {
        data = r->constant;
    } else {
        return false;
    }
    *out = (donor_output_t){.id=r->donor_id, .dlc=r->dlc};
    memcpy(out->data, data, r->dlc);
    state->emitted = true;
    state->last_emit_ms = now;
    return true;
}
