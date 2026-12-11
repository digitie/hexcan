#pragma once
#include "canview_wire.h"
#include <string.h>

/* Read-only identity from a running, locally healthy G473 application. */
#define HEXCAN_STM_INFO_PACKET 64U
typedef struct {
    uint8_t uid[12];
    uint16_t board, layout;
    uint32_t release;
} hexcan_stm_info_t;

static inline bool hexcan_stm_info_header(const canview_wire_view_t *v, uint8_t type)
{
    return v && v->header.message_type == type && v->header.sequence &&
           !v->header.flags && !v->header.priority && !v->header.session_id && !v->header.sender_time;
}
static inline size_t hexcan_stm_info_frame(uint32_t seq, bool reply, const uint8_t *p,
                                          size_t n, uint8_t out[HEXCAN_STM_INFO_PACKET])
{
    uint8_t raw[HEXCAN_STM_INFO_PACKET];
    size_t wrote = 0;
    canview_wire_header_t h = {.message_type=reply ? 0xf5 : 0xf4, .sequence=seq, .correlation_id=reply ? seq : 0};
    return seq && out && canview_uart_packet_encode(&h,p,n,raw,sizeof(raw),out,
        HEXCAN_STM_INFO_PACKET,&wrote)==CANVIEW_OK ? wrote : 0;
}
static inline size_t hexcan_stm_info_request(uint32_t seq, uint8_t out[HEXCAN_STM_INFO_PACKET])
{
    const uint8_t version = 2;
    return hexcan_stm_info_frame(seq,false,&version,1,out);
}
static inline bool hexcan_stm_info_is_request(const canview_wire_view_t *v, uint32_t *seq)
{
    if (!seq || !hexcan_stm_info_header(v,0xf4) || v->header.correlation_id ||
        v->payload_size!=1 || !v->payload || v->payload[0]!=2) { return false; }
    *seq = v->header.sequence;
    return true;
}
static inline size_t hexcan_stm_info_reply(uint32_t seq, const hexcan_stm_info_t *i,
                                          uint8_t out[HEXCAN_STM_INFO_PACKET])
{
    if (!i) { return 0; }
    uint8_t p[21] = {2};
    memcpy(p+1,i->uid,12);
    p[13]=(uint8_t)i->board; p[14]=(uint8_t)(i->board>>8);
    p[15]=(uint8_t)i->layout; p[16]=(uint8_t)(i->layout>>8);
    for (size_t j=0;j<4;++j) { p[17+j]=(uint8_t)(i->release>>(8*j)); }
    return hexcan_stm_info_frame(seq,true,p,sizeof(p),out);
}
static inline bool hexcan_stm_info_accept(const canview_wire_view_t *v, uint32_t seq, hexcan_stm_info_t *i)
{
    if (!i || !hexcan_stm_info_header(v,0xf5) || v->header.sequence!=seq || v->header.correlation_id!=seq ||
        v->payload_size!=21 || !v->payload || v->payload[0]!=2) { return false; }
    const uint8_t *p=v->payload;
    memcpy(i->uid,p+1,12);
    i->board=(uint16_t)(p[13] | ((uint16_t)p[14]<<8));
    i->layout=(uint16_t)(p[15] | ((uint16_t)p[16]<<8));
    i->release=(uint32_t)p[17] | ((uint32_t)p[18]<<8) | ((uint32_t)p[19]<<16) | ((uint32_t)p[20]<<24);
    return true;
}
