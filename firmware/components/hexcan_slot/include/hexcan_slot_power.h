#pragma once
#include "canview_wire.h"
#include <stdbool.h>

enum {
    HEXCAN_POWER_REQUEST=0xfa, HEXCAN_POWER_REPLY=0xfb, HEXCAN_POWER_PACKET=40,
    HEXCAN_POWER_PARK=1, HEXCAN_POWER_STATUS, HEXCAN_POWER_RESUME,
    HEXCAN_POWER_PARKED=1, HEXCAN_POWER_GOOD=2, HEXCAN_POWER_RO=4, HEXCAN_POWER_WAKE=8,
    HEXCAN_POWER_ACCEPTED=16
};

static inline size_t hexcan_power_packet(bool reply, uint32_t seq, uint8_t op,
                                         uint8_t flags, uint8_t out[HEXCAN_POWER_PACKET])
{
    uint8_t raw[HEXCAN_POWER_PACKET];
    const uint8_t payload[] = {op, flags};
    size_t size = 0;
    const canview_wire_header_t header = {.message_type=reply ? HEXCAN_POWER_REPLY : HEXCAN_POWER_REQUEST,
        .sequence=seq, .correlation_id=reply ? seq : 0};
    return canview_uart_packet_encode(&header,payload,sizeof(payload),raw,sizeof(raw),out,
                                     HEXCAN_POWER_PACKET,&size)==CANVIEW_OK ? size : 0;
}

static inline bool hexcan_power_message(const canview_wire_view_t *view, bool reply)
{
    return view->header.message_type==(reply ? HEXCAN_POWER_REPLY : HEXCAN_POWER_REQUEST) &&
           view->header.sequence && !view->header.flags &&
           view->header.correlation_id==(reply ? view->header.sequence : 0) &&
           view->payload_size==2 && view->payload[0]>=HEXCAN_POWER_PARK &&
           view->payload[0]<=HEXCAN_POWER_RESUME &&
           (reply ? !(view->payload[1]&~31U) : !view->payload[1]);
}
