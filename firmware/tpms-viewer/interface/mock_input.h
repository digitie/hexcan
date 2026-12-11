#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "tpms.h"

typedef struct {
    tpms_snapshot_t snapshot;
    int64_t received_ms;
    uint32_t seq;
} mock_input_event_t;

typedef enum { MOCK_INPUT_READY, MOCK_INPUT_UNAVAILABLE, MOCK_INPUT_NO_MEMORY } mock_input_status_t;
/** Start the receiver after display initialization. Missing commissioning can require operator action. */
mock_input_status_t mock_input_start(void);
/** Wait up to 100 ms for the newest valid peer sample. */
bool mock_input_next(mock_input_event_t *event);
/** Receiver-local monotonic time in milliseconds. */
int64_t mock_input_now_ms(void);
