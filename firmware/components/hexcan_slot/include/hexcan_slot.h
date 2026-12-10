#pragma once
#include "canview_wire.h"

#define HEXCAN_SLOT_QUEUE 32U
#define HEXCAN_SLOT_PACKET 256U
#define HEXCAN_SLOT_POLL 0xf0U
#define HEXCAN_SLOT_SNAPSHOT 0xf1U
#define HEXCAN_SLOT_CONTROL 0xf2U
#define HEXCAN_SLOT_RESULT 0xf3U
#define HEXCAN_SLOT_BUS_MASK 0x07U
#define HEXCAN_SLOT_COMMAND_MAX 16U

enum {
    HEXCAN_SLOT_GET_MODE = 1, HEXCAN_SLOT_SET_MODE, HEXCAN_SLOT_TX
};
enum {
    HEXCAN_SLOT_OK = 0, HEXCAN_SLOT_REFUSED, HEXCAN_SLOT_QUEUED, HEXCAN_SLOT_BUSY, HEXCAN_SLOT_FAULT
};

typedef struct {
    uint8_t op, rw_mask;
    canview_wire_can_record_t tx;
} hexcan_slot_command_t;

typedef struct {
    uint8_t op, status, rw_mask;
} hexcan_slot_result_t;

/** Single-owner board callbacks. Report the actual mask even after a partial hardware failure. */
typedef struct {
    void *ctx;
    uint8_t (*get_mask)(void *ctx);
    uint8_t (*set_mask)(void *ctx, uint8_t mask);
    uint8_t (*queue_tx)(void *ctx, const canview_wire_can_record_t *frame);
} hexcan_slot_ops_t;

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
    uint32_t control_seed;
    bool control_armed;
    uint8_t request_size, request[HEXCAN_SLOT_COMMAND_MAX];
    hexcan_slot_result_t result;
} hexcan_slot_response_t;

/** Count at least one lost CAN frame; saturates at 255 per batch. */
void hexcan_slot_lost(hexcan_slot_queue_t *queue);
/** Single-owner producer. Bus 0..2; classic receive frames only. */
bool hexcan_slot_capture(hexcan_slot_queue_t *queue, const hexcan_slot_sample_t *sample);
/** Encode a fresh, read-only poll; zero means encoding failed. */
size_t hexcan_slot_poll(uint32_t token, uint8_t out[HEXCAN_SLOT_PACKET]);
/** Prepare a snapshot or replay the last response to a repeated poll without consuming CAN data. */
size_t hexcan_slot_reply(hexcan_slot_queue_t *queue, bool loopback,
                         const canview_wire_view_t *poll, hexcan_slot_response_t *reply);
/** Accept a snapshot once for the pending nonzero poll; caller clears token after acceptance. */
bool hexcan_slot_accept(const canview_wire_view_t *reply, uint32_t token, bool *loopback,
                        canview_wire_can_batch_t *batch);

/** Call once before the first poll, using a fresh nonzero boot seed. Zero leaves control disabled. */
void hexcan_slot_control_init(hexcan_slot_response_t *reply, uint32_t boot_seed);
/** Invalidate control on loss of the host poll lease; the board separately disables RW in hardware. */
void hexcan_slot_control_expire(hexcan_slot_response_t *reply);
/** Encode one command tied to an accepted snapshot. On retry use exactly the same tuple and payload. */
size_t hexcan_slot_command_encode(uint32_t poll_token, uint32_t snapshot_seq,
                                  const hexcan_slot_command_t *command, uint8_t out[HEXCAN_SLOT_PACKET]);
/** Execute at most once for the current snapshot; replay the cached result for an exact retry.
 *  Returns encoded length or zero for a malformed, conflicting or stale request. out is separate
 *  from reply->bytes so the original read-only snapshot stays available on POLL retry. */
size_t hexcan_slot_control_reply(hexcan_slot_response_t *reply, const canview_wire_view_t *request,
                                 const hexcan_slot_ops_t *ops, uint8_t out[HEXCAN_SLOT_PACKET]);
/** Accept only a matching result. QUEUED indicates controller acceptance into its hardware queue. */
bool hexcan_slot_result_accept(const canview_wire_view_t *view, uint32_t poll_token,
                               uint32_t snapshot_seq, uint8_t expected_op, hexcan_slot_result_t *result);
