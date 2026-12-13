#pragma once
#include "hexcan_slot.h"

/** Isolate CAN first, classify the reset and start the independent watchdog. */
bool addon_io_boot_watchdog(void);
void addon_io_stack_mark(void);
uint32_t addon_io_stack_free(void);
/** Call only after one complete healthy foreground iteration, including lease checks. */
void addon_io_watchdog_progress(void);
#ifdef HEXCAN_STM_RELEASE
/** Read the physical 96-bit UID after healthy foreground and watchdog progress. */
bool addon_io_healthy_uid(uint8_t uid[12]);
#endif
/** Park with CAN hardware inhibited until a new external reset or power cycle. */
void addon_io_quarantine(void);
/** Set application clocks, TX inhibits, SPI1 slave and all three FDCAN controllers. */
bool addon_io_start(void);
/** Called on fatal errors. Disconnects all CAN transmitters. */
void addon_io_stop(void);
/** Set the three-bit RW mask. Failure must remove TX permission for all channels. */
bool addon_io_set_modes(uint8_t mask);
/** Report active feedback-checked RW channels (logical channels in loopback). */
uint8_t addon_io_modes(void);
/** Submit one authorized classic data frame, without automatic retransmission. */
bool addon_io_send(const canview_wire_can_record_t *record);
/** Monotonic milliseconds, wraps at UINT32_MAX. */
uint32_t addon_io_now_ms(void);
/** Obtain a nonzero, random per-boot seed for control token freshness. */
bool addon_io_seed(uint32_t *seed);
/** Drain at most one CAN frame per port. A NULL queue records RX IDs without exporting frame data. */
void addon_io_capture(hexcan_slot_queue_t *queue);
/** Return one byte or -1 when idle, -2 when stream continuity was lost. */
int32_t addon_io_read(void);
/** Append one byte to the response for the current SPI mailbox. */
bool addon_io_write(uint8_t byte);
/** Poll the internal self-test transmitter. Returns false on a hardware fault. */
bool addon_io_service(void);
/** May sleep the core until an IRQ when the CAN and SPI foreground have no immediate work. */
void addon_io_idle(void);
#ifdef HEXCAN_PARK_POWER
bool addon_io_power_park(void);
bool addon_io_power_resume(void);
bool addon_io_power_running(void);
uint8_t addon_io_power_status(void);
void addon_io_power_host_poll(void);
#endif
/** Report selected target build. */
bool addon_io_loopback(void);
