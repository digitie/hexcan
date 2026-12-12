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

/** Called serially on the SPI worker. Batch storage is borrowed until return. */
typedef void (*slot_batch_fn)(char slot, bool loopback, const canview_wire_can_batch_t *batch);
bool slot_uart_hold_at_boot(void);
bool slot_uart_start(slot_batch_fn consume);
/** Verify a local POLL FIFO write and an RX driver pass per selected port within 200 ms. */
bool slot_uart_local_ready(void);
typedef enum {
    SLOT_DISABLED, SLOT_PROBING, SLOT_ONLINE, SLOT_NO_REPLY, SLOT_INHIBITED, SLOT_MAINTENANCE
} slot_presence_t;
typedef struct {
    slot_presence_t a, b;
    unsigned count;
} slot_inventory_t;
/** One passive snapshot of both physical UARTs, including profiles that disable a slot. */
slot_inventory_t slot_uart_inventory(void);
const char *slot_presence_name(slot_presence_t state);
/** Snapshot of the latest local request and last observed STM mode; false for an unconfigured slot. */
bool slot_uart_status(char slot, slot_uart_status_t *out);
/** Bounded local task call. One operation per slot at a time. TIMEOUT means unknown outcome.
 * Only REPLIED has a wire_status. QUEUED acknowledges submission to the STM CAN peripheral. */
void slot_uart_control(char slot, const slot_uart_request_t *request, slot_uart_status_t *out);
/** Hold both physical reset lines and inhibit configured slots until the next boot. */
bool slot_uart_inhibit(void);
bool slot_uart_ota_inhibit(void);
