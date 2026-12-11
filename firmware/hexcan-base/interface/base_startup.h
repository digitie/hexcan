#ifndef HEXCAN_BASE_STARTUP_H
#define HEXCAN_BASE_STARTUP_H

#include <stdbool.h>

/* Single caller, once per boot. A failure leaves the slot state unknown. */
bool base_startup_hold_slots(void);

#endif
