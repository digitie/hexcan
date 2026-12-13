#pragma once
#include "hexcan_gateway.h"
#include "pair_role.h"

typedef struct {
    uint32_t id, mask;
    uint8_t ports, format; /* 0 any, 1 standard, 2 extended */
} hexcan_subscription_t;

typedef struct {
    hexcan_gw_frame_t frame;
    uint32_t generation, sequence, dropped, local_dropped;
    int64_t received_us;
} hexcan_sample_t;

bool hexcan_stream_subscribe(hexcan_subscription_t filter);
bool hexcan_stream_command(const char *line);
bool hexcan_stream_next(hexcan_sample_t *sample);
void hexcan_stream_publish(uint32_t generation, const hexcan_gw_frame_t *frame);
void hexcan_stream_generation(uint32_t generation);
