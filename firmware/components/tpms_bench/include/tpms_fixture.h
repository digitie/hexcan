#pragma once
#include "canview_wire.h"
#include <stdbool.h>

/* Dedicated lab profile for the provisioned mock only. Raw scale and invalid
 * code are fixture conventions, never a calibration for a donor receiver. */
typedef struct {
    uint16_t pressure[4];
    uint8_t warnings;
    uint8_t missing;
} tpms_bench_sample_t;

void tpms_fixture_record(uint32_t step, canview_wire_can_record_t *record);
bool tpms_fixture_decode(const canview_wire_can_record_t *record, tpms_bench_sample_t *sample);
