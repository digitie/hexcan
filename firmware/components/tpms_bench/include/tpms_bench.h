#pragma once
#include "esp_err.h"
#include "tpms_fixture.h"

typedef struct {
    uint32_t sequence;
    int64_t captured_ms;
    tpms_bench_sample_t sample;
    bool donor, diagnostic;
    uint8_t raw[6];
    int8_t temperature[4];
} tpms_bench_event_t;

/* Starts a single owner task. Only the compile-time board role and its USB
 * provisioned peer can establish the read-only bench session. */
esp_err_t tpms_bench_start(bool sender);
bool tpms_bench_receive(tpms_bench_event_t *event);
void tpms_bench_source(bool donor);
/* Epoch zero is reserved for standalone mock input. Changing the epoch
 * retires queued batches with the previous epoch. */
void tpms_bench_donor_epoch(uint32_t epoch);
bool tpms_bench_donor_publish(const canview_wire_can_batch_t *batch, uint32_t epoch);
bool tpms_bench_donor_records(const uint8_t *bytes, size_t length);
