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
    if (r->bus_id != 0 || r->dlc > 8 || (r->flags & ~3U) ||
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
    size_t written = encode(HEXCAN_SLOT_SNAPSHOT, reply->sequence + 1U, poll->header.sequence,
                            payload, 1U + size, reply->bytes);
    reply->size = written;
    reply->token = written ? poll->header.sequence : 0U;
    if (written) {
        ++reply->sequence;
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
        if (batch->records[i].bus_id != 0 || (batch->records[i].flags & ~3U)) { return false; }
    }
    *loopback = reply->payload[0] == 1;
    return true;
}
