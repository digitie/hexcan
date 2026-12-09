#include "hexcan_slot.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <string.h>

static canview_uart_stream_t stm, esp;
static uint8_t poll_bytes[HEXCAN_SLOT_PACKET];

static canview_status_t feed(canview_uart_stream_t *stream, const uint8_t *bytes, size_t size,
                             canview_wire_view_t *view)
{
    canview_status_t result = CANVIEW_INCOMPLETE;
    for (size_t i = 0; i < size; ++i) { result = canview_uart_stream_feed(stream, bytes[i], view); }
    return result;
}

static canview_wire_view_t poll(uint32_t token)
{
    canview_wire_view_t view;
    size_t size = hexcan_slot_poll(token, poll_bytes);
    assert(size && feed(&stm, poll_bytes, size, &view) == CANVIEW_OK);
    return view;
}

static void snapshots(void)
{
    hexcan_slot_queue_t q = {0};
    hexcan_slot_sample_t sample = {.time_us = 9000000, .record = {
        .can_id = 0x12345678, .flags = 1, .dlc = 3, .data = {0, 42, 0xff, 0xaa}}};
    for (size_t i = 0; i < HEXCAN_SLOT_QUEUE; ++i) {
        assert(hexcan_slot_capture(&q, &sample));
        ++sample.time_us;
    }
    for (size_t i = 0; i < 300; ++i) { assert(!hexcan_slot_capture(&q, &sample)); }
    assert(q.dropped == UINT8_MAX);
    canview_wire_can_batch_t batch;
    hexcan_slot_response_t reply = {0};
    bool mode;
    for (uint32_t n = 1; n <= 4; ++n) {
        canview_wire_view_t request = poll(n), response;
        size_t size = hexcan_slot_reply(&q, true, &request, &reply);
        assert(size && size <= HEXCAN_SLOT_PACKET);
        uint8_t remaining = q.count;
        uint8_t expected[HEXCAN_SLOT_PACKET];
        memcpy(expected, reply.bytes, size);
        assert(hexcan_slot_reply(&q, true, &request, &reply) == size);
        assert(q.count == remaining && !memcmp(expected, reply.bytes, size));
        assert(feed(&esp, reply.bytes, size, &response) == CANVIEW_OK);
        assert(!hexcan_slot_accept(&response, n+1, &mode, &batch));
        assert(hexcan_slot_accept(&response, n, &mode, &batch) && mode);
        assert(batch.count == (n <= 2 ? 12 : n == 3 ? 8 : 0));
        assert(batch.dropped_since_last == (n == 1 ? 255 : 0));
        for (size_t i = 0; i < batch.count; ++i) {
            assert(batch.base_time_us == 9000000 + (n-1)*12);
            assert(batch.records[i].delta_us == i);
            assert(batch.records[i].can_id == sample.record.can_id);
            assert(!memcmp(batch.records[i].data, (uint8_t[]){0,42,255,0,0,0,0,0}, 8));
        }
    }
}

static void boundaries(void)
{
    hexcan_slot_queue_t q = {0};
    hexcan_slot_sample_t sample = {.time_us = 10, .record = {.dlc = 8, .flags = 2, .data = {0xff}}};
    assert(hexcan_slot_capture(&q, &sample));
    sample.time_us += 65536;
    assert(hexcan_slot_capture(&q, &sample));
    canview_wire_view_t request = poll(19), response;
    hexcan_slot_response_t reply = {0};
    request.header.flags = 1;
    assert(hexcan_slot_reply(&q, false, &request, &reply) == 0 && q.count == 2);
    request.header.flags = 0;
    request.header.message_type = HEXCAN_SLOT_SNAPSHOT;
    assert(hexcan_slot_reply(&q, false, &request, &reply) == 0 && q.count == 2);
    request = poll(20);
    size_t size = hexcan_slot_reply(&q, false, &request, &reply);
    assert(size && q.count == 1);
    uint8_t corrupt[HEXCAN_SLOT_PACKET];
    memcpy(corrupt, reply.bytes, size);
    corrupt[size-2] ^= 0x40;
    assert(feed(&esp, corrupt, size, &response) != CANVIEW_OK);
    assert(feed(&esp, reply.bytes, size, &response) == CANVIEW_OK);
    bool loopback = true;
    canview_wire_can_batch_t batch;
    assert(hexcan_slot_accept(&response, 20, &loopback, &batch));
    assert(!loopback && batch.count == 1 && batch.records[0].data[0] == 0);
    sample.record.flags = 4;
    assert(!hexcan_slot_capture(&q, &sample));
    sample.record.flags = 0;
    sample.record.can_id = 0x800;
    assert(!hexcan_slot_capture(&q, &sample));
    assert(!hexcan_slot_poll(0, poll_bytes));
}

int main(void)
{
    assert(canview_uart_stream_reset(&esp) == CANVIEW_OK);
    assert(canview_uart_stream_reset(&stm) == CANVIEW_OK);
    snapshots();
    boundaries();
    return 0;
}
