#pragma once
#include "addon_gateway_io.h"

/* The board clock can represent these nominal/data bitrates exactly. All scanning
 * operates in listen-only. A BRS data rate needs its own valid BRS evidence. */
typedef struct {
    hexcan_gw_port_t request;
    addon_timing_t programmed;
    uint32_t since, last_rx, last_brs, nominal, data;
    uint8_t channel, index, count, good, brs_good, observed;
    uint8_t nominal_evidence, brs_evidence[4], seen[4];
    bool automatic, locked, data_scan, tainted, ambiguous;
} addon_detect_t;
void addon_detect_start(addon_detect_t *d, uint8_t channel, const hexcan_gw_port_t *request, uint32_t now);
void addon_detect_observe(addon_detect_t *d, uint8_t frame_flags, uint32_t now);
void addon_detect_error(addon_detect_t *d);
bool addon_detect_step(addon_detect_t *d, uint32_t now);
bool addon_detect_armable(const addon_detect_t *d);
void addon_detect_status(const addon_detect_t *d, hexcan_gw_status_t *out);
