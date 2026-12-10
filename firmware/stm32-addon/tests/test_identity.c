#include "identity.h"
#include <assert.h>
#include <string.h>

static bool healthy;
static const uint8_t hardware_uid[12]={1,2,3,4,5,6,7,8,9,10,11,12};
bool addon_io_healthy_uid(uint8_t uid[12])
{
    memcpy(uid,hardware_uid,12);
    return healthy;
}
static void decode(const uint8_t *bytes,size_t size,canview_uart_stream_t *stream,canview_wire_view_t *view)
{
    assert(size && canview_uart_stream_reset(stream)==CANVIEW_OK);
    for (size_t i=0;i<size;i++) {
        canview_status_t result=canview_uart_stream_feed(stream,bytes[i],view);
        if(i+1==size) { assert(result==CANVIEW_OK); }
    }
}
int main(void)
{
    uint8_t bytes[HEXCAN_STM_INFO_PACKET];
    canview_uart_stream_t request_stream,reply_stream;
    canview_wire_view_t request,reply;
    size_t size=hexcan_stm_info_request(0x12345678U,bytes);
    decode(bytes,size,&request_stream,&request);
    assert(!addon_identity_reply(&request,bytes));
    healthy=true;
    size=addon_identity_reply(&request,bytes); decode(bytes,size,&reply_stream,&reply);
    hexcan_stm_info_t info;
    assert(!hexcan_stm_info_accept(&reply,0x12345677U,&info));
    assert(hexcan_stm_info_accept(&reply,0x12345678U,&info));
    assert(info.release==HEXCAN_STM_RELEASE && info.board==0x473U && info.layout==2);
    assert(!memcmp(hardware_uid,info.uid,sizeof(hardware_uid)));
    request.header.correlation_id=1; assert(!addon_identity_reply(&request,bytes));
    request.header.correlation_id=0; request.header.flags=1; assert(!addon_identity_reply(&request,bytes));
    request.header.flags=0; request.payload_size=2; assert(!addon_identity_reply(&request,bytes));
    assert(!addon_identity_reply(&reply,bytes));
    return 0;
}
