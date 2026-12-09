#pragma once
#include "hexcan_slot.h"

/** Set the application clocks, TX inhibits, USART2 and HS1 FDCAN. */
bool addon_io_start(void);
/** Called on fatal errors. Leaves HS1 in standby. */
void addon_io_stop(void);
/** Nonblocking, one CAN FIFO element and at most one counted HW loss event. */
void addon_io_capture(hexcan_slot_queue_t *queue);
/** Return one byte or -1 when idle, -2 when stream continuity was lost. */
int32_t addon_io_read(void);
/** Write only when TX FIFO has space. */
bool addon_io_write(uint8_t byte);
/** Poll the internal self-test transmitter. Returns false on a hardware fault. */
bool addon_io_service(void);
/** Report selected target build. */
bool addon_io_loopback(void);
