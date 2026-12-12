#pragma once
#include "sdkconfig.h"
#include <stdbool.h>

#ifdef CONFIG_HEXCAN_PARK_POWER
bool park_power_init(void);
/* The SPI worker calls this before its normal service pass. */
bool park_power_service(void);
bool slot_uart_power_begin(void);
bool slot_uart_power_can_restore(void);
bool slot_uart_power_end(void);
#else
static inline bool park_power_init(void) { return true; }
static inline bool park_power_service(void) { return false; }
#endif
