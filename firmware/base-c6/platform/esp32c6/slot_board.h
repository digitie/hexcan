#pragma once
#include <stdbool.h>

#define SLOT_A_NSS 18
#define SLOT_B_NSS 22

bool slot_board_init(void);
bool slot_board_lock(void);
void slot_board_unlock(void);
/* The caller holds the slot board lock for these operations. */
bool slot_board_hold(void);
bool slot_board_reset(char slot, bool asserted);
bool slot_board_boot0(char slot, bool high);
/* Called by the SPI worker. If registration fails, the worker can still poll. */
bool slot_board_irq_start(unsigned slots);
void slot_board_irq_stop(void);
/* Mask idle/maintenance edges. The active-low level remains readable. */
void slot_board_irq_watch(char slot, bool waiting);
bool slot_board_irq_asserted(char slot);
