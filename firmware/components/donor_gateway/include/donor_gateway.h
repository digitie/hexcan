#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Portable Add-on policy. Output has only a donor sink. The board owner supplies
 * a reviewed immutable rule and measured transceiver/gate state for each step. */
typedef enum { DONOR_COPY_CLASSIC, DONOR_PERIODIC_CONSTANT } donor_rule_kind_t;
typedef struct {
    donor_rule_kind_t kind;
    uint16_t vehicle_id, donor_id;
    uint8_t dlc, constant[8];
    uint32_t min_interval_ms, max_source_age_ms;
} donor_rule_t;

typedef struct {
    uint16_t id;
    uint8_t dlc, data[8];
    uint32_t sampled_ms;
    bool vehicle_rx_standard_data; /* owner checked RX channel, IDE/RTR/FD/error/echo */
} donor_input_t;
typedef struct {
    bool tx_enabled, bus_healthy, vehicle_awake;
} donor_gate_t;
typedef struct {
    uint32_t last_emit_ms, last_sample_ms;
    bool emitted;
} donor_schedule_t;
typedef struct { uint16_t id; uint8_t dlc, data[8]; } donor_output_t;

bool donor_gateway_step(const donor_rule_t *rule, const donor_gate_t *gate,
    const donor_input_t *input, uint32_t now_ms, donor_schedule_t *state, donor_output_t *out);
