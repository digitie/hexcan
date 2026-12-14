#pragma once
#include "hexcan_gateway.h"

typedef struct { int64_t raw; const char *label; } hexcan_choice_t;

typedef struct {
    const char *name, *unit;
    uint32_t id, timeout_ms;
    uint16_t bit;
    uint8_t port, length, width;
    bool extended, little, negative;
    double scale, offset, min, max;
    uint16_t mux_bit, mux_width, mux_value, choice_count;
    const hexcan_choice_t *choices;
} hexcan_signal_t;

typedef enum { SIGNAL_WAIT, SIGNAL_OK, SIGNAL_INVALID, SIGNAL_STALE } hexcan_quality_t;
typedef struct {
    double value;
    const char *label;
    int64_t received_ms;
    hexcan_quality_t quality;
} hexcan_reading_t;

/* A matching but malformed frame invalidates the old value. Other sources leave it unchanged. */
bool hexcan_signal_update(const hexcan_signal_t *definition, hexcan_reading_t *reading,
                          const hexcan_gw_frame_t *frame, int64_t received_ms);
hexcan_quality_t hexcan_signal_quality(const hexcan_signal_t *definition,
                                       const hexcan_reading_t *reading, int64_t now_ms);
