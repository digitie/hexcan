#pragma once
#include <stdbool.h>

bool addon_spi_start(void);
void addon_spi_service(void);
/* Check under PRIMASK before shallow CPU sleep. */
bool addon_spi_can_idle(void);
#ifdef HEXCAN_PARK_POWER
void addon_spi_wake_latch(void);
void addon_spi_wake_clear(void);
bool addon_spi_wake_pending(void);
#endif
