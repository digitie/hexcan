#pragma once
#include "hexcan_slot.h"

/** Batch and record timestamps are borrowed for this call on the single UART1 worker.
 * Slot is 'A' or 'B'. Mode is true only for STM internal loopback snapshots. */
typedef void (*slot_batch_fn)(char slot, bool loopback, const canview_wire_can_batch_t *batch);
/** Start the configured runtime slot. A service-only build leaves both resets untouched. */
bool slot_uart_start(slot_batch_fn consume);
