#include "hexcan_slot.h"
#include <string.h>

void hexcan_slot_lost(hexcan_slot_queue_t *queue)
{
    if (queue && queue->dropped != UINT8_MAX) { ++queue->dropped; }
}

bool hexcan_slot_capture(hexcan_slot_queue_t *queue, const hexcan_slot_sample_t *sample)
{
    if (!queue || !sample) { return false; }
    const canview_wire_can_record_t *r = &sample->record;
    if (r->bus_id > 2U || r->dlc > 8 || (r->flags & ~3U) ||
        r->can_id > ((r->flags & 1U) ? 0x1fffffffU : 0x7ffU)) { return false; }
    if (queue->count >= HEXCAN_SLOT_QUEUE) {
        hexcan_slot_lost(queue);
        return false;
    }
    uint8_t tail = (queue->head + queue->count) % HEXCAN_SLOT_QUEUE;
    queue->samples[tail] = *sample;
    size_t used = (r->flags & 2U) ? 0U : r->dlc;
    memset(queue->samples[tail].record.data + used, 0, 8U - used);
    ++queue->count;
    return true;
}

static size_t encode(uint8_t kind, uint32_t seq, uint32_t correlation,
                     const uint8_t *payload, size_t size, uint8_t *out)
{
    uint8_t raw[HEXCAN_SLOT_PACKET];
    size_t written = 0;
    const canview_wire_header_t header = {
        .message_type = kind, .sequence = seq, .correlation_id = correlation
    };
    return canview_uart_packet_encode(&header, payload, size, raw, sizeof(raw), out,
                                      HEXCAN_SLOT_PACKET, &written) == CANVIEW_OK ? written : 0;
}

size_t hexcan_slot_poll(uint32_t token, uint8_t out[HEXCAN_SLOT_PACKET])
{
    return token && out ? encode(HEXCAN_SLOT_POLL, token, 0, NULL, 0, out) : 0;
}

size_t hexcan_slot_reply(hexcan_slot_queue_t *queue, bool loopback,
                         const canview_wire_view_t *poll, hexcan_slot_response_t *reply)
{
    if (!queue || !poll || !reply || poll->header.message_type != HEXCAN_SLOT_POLL ||
        poll->header.flags || poll->payload_size || !poll->header.sequence ||
        poll->header.correlation_id) { return 0; }
    if (reply->token == poll->header.sequence) { return reply->size; }
    canview_wire_can_batch_t batch = {.dropped_since_last = queue->dropped};
    if (queue->count) { batch.base_time_us = queue->samples[queue->head].time_us; }
    while (batch.count < queue->count && batch.count < CANVIEW_WIRE_CAN_MAX_RECORDS) {
        const hexcan_slot_sample_t *sample =
            &queue->samples[(queue->head + batch.count) % HEXCAN_SLOT_QUEUE];
        uint64_t delta = sample->time_us - batch.base_time_us;
        if (delta > UINT16_MAX) { break; }
        batch.records[batch.count] = sample->record;
        batch.records[batch.count++].delta_us = (uint16_t)delta;
    }
    uint8_t payload[HEXCAN_SLOT_PACKET] = {loopback ? 1U : 0U};
    size_t size = 0;
    if (canview_wire_can_batch_encode(&batch, payload+1, sizeof(payload)-1, &size) != CANVIEW_OK) {
        return 0;
    }
    uint32_t next = reply->sequence == UINT32_MAX ? 1U : reply->sequence + 1U;
    size_t written = encode(HEXCAN_SLOT_SNAPSHOT, next, poll->header.sequence,
                            payload, 1U + size, reply->bytes);
    reply->size = written;
    reply->token = written ? poll->header.sequence : 0U;
    if (written) {
        reply->sequence = next;
        /* A full nonzero sequence cycle must never authorize an old command again. */
        if (next == reply->control_seed) { reply->control_seed = 0; }
        reply->control_armed = reply->control_seed != 0;
        reply->request_size = 0;
        queue->head = (queue->head + batch.count) % HEXCAN_SLOT_QUEUE;
        queue->count -= batch.count;
        queue->dropped = 0;
    }
    return written;
}

bool hexcan_slot_accept(const canview_wire_view_t *reply, uint32_t token, bool *loopback,
                        canview_wire_can_batch_t *batch)
{
    if (!reply || !batch || !loopback || !token || reply->header.flags ||
        reply->header.message_type != HEXCAN_SLOT_SNAPSHOT || reply->header.correlation_id != token ||
        !reply->payload || reply->payload_size < 1 || reply->payload[0] > 1 ||
        canview_wire_can_batch_decode(reply->payload+1, reply->payload_size-1, batch) != CANVIEW_OK) {
        return false;
    }
    for (uint8_t i = 0; i < batch->count; ++i) {
        if (batch->records[i].bus_id > 2U || (batch->records[i].flags & ~3U)) { return false; }
    }
    *loopback = reply->payload[0] == 1;
    return true;
}

void hexcan_slot_control_init(hexcan_slot_response_t *reply, uint32_t boot_seed)
{
    if (reply && !reply->size && !reply->token) {
        reply->sequence = boot_seed;
        reply->control_seed = boot_seed;
    }
}

void hexcan_slot_control_expire(hexcan_slot_response_t *reply)
{
    if (reply) {
        reply->control_armed = false;
        reply->request_size = 0;
    }
}

static bool tx_valid(const canview_wire_can_record_t *tx)
{
    return tx->bus_id <= 2U && tx->flags <= 1U && tx->dlc <= sizeof(tx->data) &&
           !tx->delta_us && tx->can_id <= (tx->flags ? 0x1fffffffU : 0x7ffU);
}

/* GET: op. SET: op, mask. TX: op, bus, IDE, DLC, LE32 CAN ID, exactly DLC bytes. */
#define SLOT_TX_PREFIX 8U
size_t hexcan_slot_command_encode(uint32_t poll_token, uint32_t snapshot_seq,
                                  const hexcan_slot_command_t *command, uint8_t out[HEXCAN_SLOT_PACKET])
{
    if (!poll_token || !snapshot_seq || !command || !out) { return 0; }
    uint8_t payload[HEXCAN_SLOT_COMMAND_MAX] = {command->op};
    size_t len = 1U;
    switch (command->op) {
    case HEXCAN_SLOT_GET_MODE:
        break;
    case HEXCAN_SLOT_SET_MODE:
        if (command->rw_mask & ~HEXCAN_SLOT_BUS_MASK) { return 0; }
        payload[len++] = command->rw_mask;
        break;
    case HEXCAN_SLOT_TX: {
        const canview_wire_can_record_t *tx = &command->tx;
        if (!tx_valid(tx)) { return 0; }
        payload[1] = tx->bus_id;
        payload[2] = tx->flags;
        payload[3] = tx->dlc;
        for (size_t i = 0; i < 4U; ++i) { payload[4U+i] = (uint8_t)(tx->can_id >> (8U*i)); }
        memcpy(payload + SLOT_TX_PREFIX, tx->data, tx->dlc);
        len = SLOT_TX_PREFIX + tx->dlc;
        break;
    }
    default:
        return 0;
    }
    return encode(HEXCAN_SLOT_CONTROL, snapshot_seq, poll_token, payload, len, out);
}

static bool decode_command(const uint8_t *payload, size_t len, hexcan_slot_command_t *cmd)
{
    if (!payload || !len || len > HEXCAN_SLOT_COMMAND_MAX) { return false; }
    cmd->op = payload[0];
    switch (cmd->op) {
    case HEXCAN_SLOT_GET_MODE:
        return len == 1U;
    case HEXCAN_SLOT_SET_MODE:
        if (len != 2U || (payload[1] & ~HEXCAN_SLOT_BUS_MASK)) { return false; }
        cmd->rw_mask = payload[1];
        return true;
    case HEXCAN_SLOT_TX: {
        canview_wire_can_record_t *tx = &cmd->tx;
        if (len < SLOT_TX_PREFIX || len != SLOT_TX_PREFIX + payload[3]) { return false; }
        tx->bus_id = payload[1];
        tx->flags = payload[2];
        tx->dlc = payload[3];
        for (size_t i = 0; i < 4U; ++i) { tx->can_id |= (uint32_t)payload[4U+i] << (8U*i); }
        if (!tx_valid(tx)) { return false; }
        memcpy(tx->data, payload + SLOT_TX_PREFIX, tx->dlc);
        return true;
    }
    default:
        return false;
    }
}

static bool valid_status(uint8_t op, uint8_t status)
{
    if (op != HEXCAN_SLOT_GET_MODE && op != HEXCAN_SLOT_SET_MODE && op != HEXCAN_SLOT_TX) { return false; }
    return status == HEXCAN_SLOT_REFUSED || status == HEXCAN_SLOT_FAULT || status == HEXCAN_SLOT_BUSY ||
           status == (op == HEXCAN_SLOT_TX ? HEXCAN_SLOT_QUEUED : HEXCAN_SLOT_OK);
}

static hexcan_slot_result_t execute(const hexcan_slot_command_t *cmd, const hexcan_slot_ops_t *ops)
{
    hexcan_slot_result_t result = {.op = cmd->op, .status = HEXCAN_SLOT_REFUSED};
    uint8_t mask = ops->get_mask(ops->ctx);
    if (!(mask & ~HEXCAN_SLOT_BUS_MASK)) {
        if (cmd->op == HEXCAN_SLOT_GET_MODE) {
            result.status = HEXCAN_SLOT_OK;
        } else if (cmd->op == HEXCAN_SLOT_SET_MODE && ops->set_mask) {
            result.status = ops->set_mask(ops->ctx, cmd->rw_mask);
            mask = ops->get_mask(ops->ctx);
            if (result.status == HEXCAN_SLOT_OK && mask != cmd->rw_mask) { result.status = HEXCAN_SLOT_FAULT; }
        } else if (cmd->op == HEXCAN_SLOT_TX && ops->queue_tx && (mask & (1U << cmd->tx.bus_id))) {
            result.status = ops->queue_tx(ops->ctx, &cmd->tx);
            mask = ops->get_mask(ops->ctx);
        }
    }
    if ((mask & ~HEXCAN_SLOT_BUS_MASK) || !valid_status(cmd->op, result.status)) {
        result.status = HEXCAN_SLOT_FAULT;
    }
    result.rw_mask = mask & HEXCAN_SLOT_BUS_MASK;
    return result;
}

size_t hexcan_slot_control_reply(hexcan_slot_response_t *reply, const canview_wire_view_t *request,
                                 const hexcan_slot_ops_t *ops, uint8_t out[HEXCAN_SLOT_PACKET])
{
    if (!reply || !reply->control_armed || !request || !out || out == reply->bytes || !ops || !ops->get_mask ||
        request->header.message_type != HEXCAN_SLOT_CONTROL || request->header.flags || request->header.sender_time ||
        request->header.sequence != reply->sequence || request->header.correlation_id != reply->token) { return 0; }
    hexcan_slot_command_t cmd = {0};
    if (!decode_command(request->payload, request->payload_size, &cmd)) { return 0; }
    if (reply->request_size) {
        if (request->payload_size != reply->request_size ||
            memcmp(reply->request, request->payload, reply->request_size)) { return 0; }
    } else {
        memcpy(reply->request, request->payload, request->payload_size);
        reply->request_size = (uint8_t)request->payload_size;
        reply->result = execute(&cmd, ops);
    }
    const uint8_t payload[] = {reply->result.op, reply->result.status, reply->result.rw_mask};
    return encode(HEXCAN_SLOT_RESULT, reply->sequence, reply->token, payload, sizeof(payload), out);
}

bool hexcan_slot_result_accept(const canview_wire_view_t *view, uint32_t poll_token, uint32_t snapshot_seq,
                               uint8_t expected_op, hexcan_slot_result_t *result)
{
    if (!view || !result || !poll_token || !snapshot_seq || view->header.message_type != HEXCAN_SLOT_RESULT ||
        view->header.flags || view->header.sender_time || view->header.sequence != snapshot_seq ||
        view->header.correlation_id != poll_token || !view->payload || view->payload_size != 3U ||
        view->payload[0] != expected_op || !valid_status(expected_op, view->payload[1]) ||
        (view->payload[2] & ~HEXCAN_SLOT_BUS_MASK)) { return false; }
    *result = (hexcan_slot_result_t){.op = expected_op, .status = view->payload[1], .rw_mask = view->payload[2]};
    return true;
}
