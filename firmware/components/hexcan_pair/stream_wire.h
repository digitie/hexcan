#pragma once
#include "can_stream.h"

enum { STREAM_SUB = 1, STREAM_CHALLENGE, STREAM_CONFIRM, STREAM_DATA, STREAM_ACK, STREAM_RELIABLE_SUB, STREAM_RESUME, STREAM_HEADER = 32,
       STREAM_MAX = STREAM_HEADER + 16 + 64 };
typedef struct {
    uint8_t kind;
    uint64_t cookie, challenge;
    hexcan_subscription_t filter;
    hexcan_sample_t sample;
} stream_packet_t;

bool stream_valid_filter(hexcan_subscription_t filter);
bool stream_matches(hexcan_subscription_t filter, const hexcan_gw_frame_t *frame);
size_t stream_encode(const stream_packet_t *packet, uint8_t out[STREAM_MAX]);
bool stream_decode(pair_role_t receiver, pair_role_t sender, const uint8_t *data, size_t length,
                   stream_packet_t *packet);
