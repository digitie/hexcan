#pragma once
#include "stream_wire.h"

bool hexcan_stream_start(pair_role_t role);
void hexcan_stream_input(pair_role_t source, const uint8_t *bytes, size_t length, int64_t received);
bool hexcan_stream_send(pair_role_t peer, const stream_packet_t *packet);
