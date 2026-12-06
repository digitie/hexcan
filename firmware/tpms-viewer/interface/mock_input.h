#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "tpms.h"

typedef struct {
    tpms_snapshot_t snapshot;
    int64_t received_ms;
    uint32_t seq;
} mock_input_event_t;

/** Start the receiver after display initialization. */
bool mock_input_start(void);
/** Wait up to 100 ms for the newest valid peer sample. */
bool mock_input_next(mock_input_event_t *event);
/** Receiver-local monotonic time in milliseconds. */
int64_t mock_input_now_ms(void);
