#pragma once
#include "hexcan_gateway.h"
#include "hexcan_ids.h"
typedef struct { uint32_t nominal, data; uint8_t format; } addon_timing_t;
/* Physical local channel 0..2. The runtime owns these APIs in its foreground loop. */
const hexcan_ids_port_t *addon_io_ids(void);
uint32_t addon_io_gateway_tx_lost(uint8_t bus);
bool addon_io_gateway_barrier(uint32_t lost[3]);
bool addon_io_retime(uint8_t bus,const addon_timing_t *timing);
bool addon_io_gateway_receive(uint8_t bus,hexcan_gw_frame_t *frame,uint32_t *lost,bool *protocol_error);
uint8_t addon_io_gateway_send(uint8_t bus,const hexcan_gw_frame_t *frame);
