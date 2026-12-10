#pragma once
#include "hexcan_slot.h"

typedef enum { SLOT_UART_QUERY, SLOT_UART_MODE, SLOT_UART_TX } slot_uart_op_t;
typedef enum {
    SLOT_UART_IDLE, SLOT_UART_PENDING, SLOT_UART_REPLIED, SLOT_UART_INVALID,
    SLOT_UART_OFFLINE, SLOT_UART_BUSY, SLOT_UART_TIMEOUT, SLOT_UART_INHIBITED,
    SLOT_UART_IO_ERROR, SLOT_UART_NOT_ARMED
} slot_uart_state_t;

typedef struct {
    slot_uart_op_t op;
    uint8_t rw_mask;
    canview_wire_can_record_t frame;
} slot_uart_request_t;

typedef struct {
    bool online, mask_known;
    uint8_t rw_mask, wire_status;
    uint32_t request_id;
    slot_uart_state_t state;
} slot_uart_status_t;

/** Called serially on the UART worker. Batch storage is borrowed until return. */
typedef void (*slot_batch_fn)(char slot, bool loopback, const canview_wire_can_batch_t *batch);
bool slot_uart_start(slot_batch_fn consume);
/** Snapshot of the latest local request and last observed STM mode; false for an absent slot. */
bool slot_uart_status(char slot, slot_uart_status_t *out);
/** Bounded local task call. One operation per slot at a time. TIMEOUT means unknown outcome.
 * Only REPLIED has a wire_status. QUEUED acknowledges submission to the STM CAN peripheral. */
void slot_uart_control(char slot, const slot_uart_request_t *request, slot_uart_status_t *out);
/** Permanently inhibit both configured slots until reset, including concurrent startup. */
bool slot_uart_inhibit(void);
