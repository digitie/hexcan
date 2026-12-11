#pragma once
#include <stdbool.h>

bool addon_spi_start(void);
void addon_spi_service(void);
/* Check under PRIMASK before shallow CPU sleep. */
bool addon_spi_can_idle(void);
