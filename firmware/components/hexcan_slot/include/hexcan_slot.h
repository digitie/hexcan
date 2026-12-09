#pragma once
#include "canview_wire.h"

#define HEXCAN_SLOT_QUEUE 32U
#define HEXCAN_SLOT_PACKET 256U
#define HEXCAN_SLOT_POLL 0xf0U
#define HEXCAN_SLOT_SNAPSHOT 0xf1U

typedef struct {
    canview_wire_can_record_t record;
    uint64_t time_us;
} hexcan_slot_sample_t;

typedef struct {
    hexcan_slot_sample_t samples[HEXCAN_SLOT_QUEUE];
    uint8_t head, count, dropped;
} hexcan_slot_queue_t;

/** Single-owner replay cache. Zero initialize on boot. Reuse only after UART TX finishes. */
typedef struct {
    uint32_t token, sequence;
    size_t size;
    uint8_t bytes[HEXCAN_SLOT_PACKET];
} hexcan_slot_response_t;

/** Count at least one lost CAN frame; saturates at 255 per batch. */
void hexcan_slot_lost(hexcan_slot_queue_t *queue);
/** Single-owner producer. Record must be a canonical classic HS1 receive frame. */
bool hexcan_slot_capture(hexcan_slot_queue_t *queue, const hexcan_slot_sample_t *sample);
/** Encode a fresh, read-only poll; zero means encoding failed. */
size_t hexcan_slot_poll(uint32_t token, uint8_t out[HEXCAN_SLOT_PACKET]);
/** Prepare a snapshot or replay the last response to a repeated poll without consuming CAN data. */
size_t hexcan_slot_reply(hexcan_slot_queue_t *queue, bool loopback,
                         const canview_wire_view_t *poll, hexcan_slot_response_t *reply);
/** Accept a snapshot once for the pending nonzero poll; caller clears token after acceptance. */
bool hexcan_slot_accept(const canview_wire_view_t *reply, uint32_t token, bool *loopback,
                        canview_wire_can_batch_t *batch);
