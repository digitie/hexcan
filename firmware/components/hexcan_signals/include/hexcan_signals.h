#pragma once
#include "hexcan_gateway.h"

typedef struct {
    const char *name, *unit;
    uint32_t id, timeout_ms;
    uint16_t bit;
    uint8_t port, length, width;
    bool extended, little, negative;
    double scale, offset, min, max;
} hexcan_signal_t;

typedef enum { SIGNAL_WAIT, SIGNAL_OK, SIGNAL_INVALID, SIGNAL_STALE } hexcan_quality_t;
typedef struct {
    double value;
    int64_t received_ms;
    hexcan_quality_t quality;
} hexcan_reading_t;

/* A matching but malformed frame invalidates the old value. Other sources leave it unchanged. */
bool hexcan_signal_update(const hexcan_signal_t *definition, hexcan_reading_t *reading,
                          const hexcan_gw_frame_t *frame, int64_t received_ms);
hexcan_quality_t hexcan_signal_quality(const hexcan_signal_t *definition,
                                       const hexcan_reading_t *reading, int64_t now_ms);
