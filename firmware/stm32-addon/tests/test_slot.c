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

typedef struct {
    uint8_t actual_mask, status;
    bool keep_mode;
    unsigned int set_count, tx_count;
    canview_wire_can_record_t last_tx;
} board_t;

static uint8_t get_mask(void *ctx)
{
    return ((board_t *)ctx)->actual_mask;
}

static uint8_t set_mask(void *ctx, uint8_t mask)
{
    board_t *board = ctx;
    ++board->set_count;
    if (!board->keep_mode) { board->actual_mask = mask; }
    return board->status;
}

static uint8_t queue_tx(void *ctx, const canview_wire_can_record_t *frame)
{
    board_t *board = ctx;
    ++board->tx_count;
    board->last_tx = *frame;
    return board->status;
}

static void next_poll(hexcan_slot_response_t *cache, uint32_t token)
{
    hexcan_slot_queue_t q = {0};
    canview_wire_view_t p = poll(token);
    assert(hexcan_slot_reply(&q, false, &p, cache));
}

static canview_wire_view_t command_view(const hexcan_slot_response_t *cache, const hexcan_slot_command_t *cmd)
{
    uint8_t bytes[HEXCAN_SLOT_PACKET];
    size_t n = hexcan_slot_command_encode(cache->token, cache->sequence, cmd, bytes);
    canview_wire_view_t view;
    assert(n && feed(&stm, bytes, n, &view) == CANVIEW_OK);
    return view;
}

static hexcan_slot_result_t process(hexcan_slot_response_t *cache, const hexcan_slot_ops_t *ops,
                                    const canview_wire_view_t *request, uint8_t op)
{
    uint8_t result_bytes[HEXCAN_SLOT_PACKET];
    size_t n = hexcan_slot_control_reply(cache, request, ops, result_bytes);
    canview_wire_view_t view;
    hexcan_slot_result_t result;
    assert(n && feed(&esp, result_bytes, n, &view) == CANVIEW_OK);
    assert(!hexcan_slot_result_accept(&view, cache->token+1, cache->sequence, op, &result));
    assert(!hexcan_slot_result_accept(&view, cache->token, cache->sequence+1, op, &result));
    assert(!hexcan_slot_result_accept(&view, cache->token, cache->sequence, op+1, &result));
    assert(hexcan_slot_result_accept(&view, cache->token, cache->sequence, op, &result));
    return result;
}

static void controls(void)
{
    board_t board = {0};
    hexcan_slot_ops_t ops = {.ctx = &board, .get_mask = get_mask, .set_mask = set_mask, .queue_tx = queue_tx};
    hexcan_slot_response_t cache = {0};
    hexcan_slot_command_t cmd = {.op = HEXCAN_SLOT_SET_MODE, .rw_mask = 5};
    uint8_t out[HEXCAN_SLOT_PACKET];
    next_poll(&cache, 9);
    canview_wire_view_t req = command_view(&cache, &cmd);
    assert(!hexcan_slot_control_reply(&cache, &req, &ops, out) && !board.set_count);

    cache = (hexcan_slot_response_t){0};
    hexcan_slot_control_init(&cache, UINT32_MAX);
    next_poll(&cache, 9);
    assert(cache.sequence == 1);
    req = command_view(&cache, &cmd);
    hexcan_slot_result_t result = process(&cache, &ops, &req, cmd.op);
    assert(result.rw_mask == 5 && result.status == HEXCAN_SLOT_OK && board.set_count == 1);
    next_poll(&cache, 9);
    req = command_view(&cache, &cmd);
    result = process(&cache, &ops, &req, cmd.op);
    assert(result.rw_mask == 5 && result.status == HEXCAN_SLOT_OK && board.set_count == 1);
    cmd.rw_mask = 0;
    req = command_view(&cache, &cmd);
    assert(!hexcan_slot_control_reply(&cache, &req, &ops, out) && board.set_count == 1);

    next_poll(&cache, 10);
    cmd = (hexcan_slot_command_t){.op = HEXCAN_SLOT_TX, .tx = {
        .bus_id = 2, .flags = 1, .can_id = 0x1fffffff, .dlc = 8, .data = {0,1,2,3,4,5,6,7}}};
    board.status = HEXCAN_SLOT_QUEUED;
    req = command_view(&cache, &cmd);
    assert(req.payload_size == 16 &&
           !memcmp(req.payload, (uint8_t[]){3,2,1,8,255,255,255,31,0,1,2,3,4,5,6,7}, 16));
    assert(process(&cache, &ops, &req, cmd.op).status == HEXCAN_SLOT_QUEUED);
    assert(process(&cache, &ops, &req, cmd.op).status == HEXCAN_SLOT_QUEUED);
    assert(board.tx_count == 1 && board.last_tx.can_id == cmd.tx.can_id &&
           board.last_tx.bus_id == 2 && !memcmp(board.last_tx.data, cmd.tx.data, 8));
    uint32_t old_seq = cache.sequence;
    next_poll(&cache, 11);
    next_poll(&cache, 10); /* Old poll token returns a NEW responder sequence. */
    req = command_view(&cache, &cmd);
    req.header.sequence = old_seq;
    assert(!hexcan_slot_control_reply(&cache, &req, &ops, out) && board.tx_count == 1);
    req.header.sequence = cache.sequence;
    hexcan_slot_control_expire(&cache);
    assert(!hexcan_slot_control_reply(&cache, &req, &ops, out));
    next_poll(&cache, 10);
    req = command_view(&cache, &cmd);
    assert(!hexcan_slot_control_reply(&cache, &req, &ops, out) && board.tx_count == 1);

    next_poll(&cache, 12);
    cmd.tx.bus_id = 1;
    req = command_view(&cache, &cmd);
    result = process(&cache, &ops, &req, cmd.op);
    assert(result.status == HEXCAN_SLOT_REFUSED && result.rw_mask == 5 && board.tx_count == 1);
    next_poll(&cache, 13);
    cmd.tx.bus_id = 0;
    cmd.tx.can_id = 0x7ff;
    cmd.tx.flags = 0;
    cmd.tx.dlc = 0;
    board.status = HEXCAN_SLOT_BUSY;
    req = command_view(&cache, &cmd);
    assert(process(&cache, &ops, &req, cmd.op).status == HEXCAN_SLOT_BUSY && board.tx_count == 2);
    assert(board.last_tx.dlc == 0 && !memcmp(board.last_tx.data, (uint8_t[8]){0}, 8));
    next_poll(&cache, 14);
    cmd.op = HEXCAN_SLOT_GET_MODE;
    req = command_view(&cache, &cmd);
    result = process(&cache, &ops, &req, cmd.op);
    assert(result.status == HEXCAN_SLOT_OK && result.rw_mask == 5);
    next_poll(&cache, 15);
    cmd.op = HEXCAN_SLOT_SET_MODE;
    cmd.rw_mask = 2;
    board.keep_mode = true;
    board.status = HEXCAN_SLOT_OK;
    req = command_view(&cache, &cmd);
    result = process(&cache, &ops, &req, cmd.op);
    assert(result.status == HEXCAN_SLOT_FAULT && result.rw_mask == 5 && board.set_count == 2);
    cache.sequence = UINT32_MAX-1U; /* Final sequence of a simulated full boot epoch. */
    next_poll(&cache, 16);
    req = command_view(&cache, &cmd);
    assert(!hexcan_slot_control_reply(&cache, &req, &ops, out));
    next_poll(&cache, 17);
    req = command_view(&cache, &cmd);
    assert(!hexcan_slot_control_reply(&cache, &req, &ops, out) && board.set_count == 2);
    cache = (hexcan_slot_response_t){0};
    hexcan_slot_control_init(&cache, 12345);
    next_poll(&cache, 10);
    req = command_view(&cache, &cmd);
    req.header.sequence = old_seq; /* Old command after a reboot with a new seed. */
    assert(!hexcan_slot_control_reply(&cache, &req, &ops, out) && board.set_count == 2);
}

static void malformed_controls(void)
{
    const uint8_t invalid[][9] = {
        {HEXCAN_SLOT_GET_MODE,0}, {HEXCAN_SLOT_SET_MODE,8}, {HEXCAN_SLOT_TX,3,0,0},
        {HEXCAN_SLOT_TX,0,2,0}, {HEXCAN_SLOT_TX,0,0,0,0,8}, {HEXCAN_SLOT_TX,0,1,0,0,0,0,32},
        {HEXCAN_SLOT_TX,0,0,2,0,0,0,0,1}, {HEXCAN_SLOT_TX,0,0,0,0,0,0,0,1},
        {HEXCAN_SLOT_TX,0,1,9}, {0xff}
    };
    const uint8_t lengths[] = {2,2,8,8,8,8,9,9,8,1};
    board_t board = {.actual_mask = 7};
    hexcan_slot_ops_t ops = {.ctx = &board, .get_mask = get_mask, .set_mask = set_mask, .queue_tx = queue_tx};
    hexcan_slot_response_t cache = {0};
    hexcan_slot_control_init(&cache, 42);
    next_poll(&cache, 100);
    hexcan_slot_command_t cmd = {.op = HEXCAN_SLOT_GET_MODE};
    canview_wire_view_t req = command_view(&cache, &cmd);
    uint8_t out[HEXCAN_SLOT_PACKET];
    for (size_t i = 0; i < sizeof(lengths); ++i) {
        req.payload = invalid[i];
        req.payload_size = lengths[i];
        assert(!hexcan_slot_control_reply(&cache, &req, &ops, out));
    }
    req = command_view(&cache, &cmd);
    assert(process(&cache, &ops, &req, cmd.op).status == HEXCAN_SLOT_OK);
    assert(!board.set_count && !board.tx_count);
    cmd.op = HEXCAN_SLOT_TX;
    cmd.tx.flags = 2;
    assert(!hexcan_slot_command_encode(1, 2, &cmd, out));
    cmd.tx.flags = 1;
    cmd.tx.dlc = 9;
    assert(!hexcan_slot_command_encode(1, 2, &cmd, out));
    cmd.op = HEXCAN_SLOT_SET_MODE;
    cmd.rw_mask = 8;
    assert(!hexcan_slot_command_encode(1, 2, &cmd, out));

    const uint8_t invalid_results[][3] = {
        {HEXCAN_SLOT_GET_MODE,HEXCAN_SLOT_QUEUED,0},
        {HEXCAN_SLOT_TX,HEXCAN_SLOT_OK,0},
        {HEXCAN_SLOT_TX,HEXCAN_SLOT_QUEUED,8},
        {HEXCAN_SLOT_SET_MODE,0xff,0}
    };
    canview_wire_view_t result_view = {.header={.message_type=HEXCAN_SLOT_RESULT, .sequence=2, .correlation_id=1},
                                       .payload_size=3};
    hexcan_slot_result_t result = {0};
    for (size_t i = 0; i < sizeof(invalid_results)/sizeof(invalid_results[0]); ++i) {
        result_view.payload = invalid_results[i];
        assert(!hexcan_slot_result_accept(&result_view, 1, 2, invalid_results[i][0], &result));
    }
}

static void three_bus_snapshot(void)
{
    hexcan_slot_queue_t q = {0};
    hexcan_slot_response_t cache = {0};
    hexcan_slot_sample_t sample = {0};
    for (uint8_t bus = 0; bus <= 2; ++bus) {
        sample.record.bus_id = bus;
        assert(hexcan_slot_capture(&q, &sample));
    }
    sample.record.bus_id = 3;
    assert(!hexcan_slot_capture(&q, &sample));
    canview_wire_view_t request = poll(16), reply;
    assert(hexcan_slot_reply(&q, true, &request, &cache));
    assert(feed(&esp, cache.bytes, cache.size, &reply) == CANVIEW_OK);
    canview_wire_can_batch_t batch;
    bool loopback;
    assert(hexcan_slot_accept(&reply, 16, &loopback, &batch) && loopback && batch.count == 3);
    for (uint8_t i = 0; i < 3; ++i) { assert(batch.records[i].bus_id == i); }
}

int main(void)
{
    assert(canview_uart_stream_reset(&esp) == CANVIEW_OK);
    assert(canview_uart_stream_reset(&stm) == CANVIEW_OK);
    snapshots();
    boundaries();
    three_bus_snapshot();
    controls();
    malformed_controls();
    return 0;
}
