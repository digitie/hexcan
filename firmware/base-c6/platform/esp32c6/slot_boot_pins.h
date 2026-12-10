#pragma once
/* Active-low open-drain Q110/Q111 inputs are pulled up while the C6 is reset. */
static inline int slot_boot_gpio(char slot)
{
    return slot=='A' ? 8 : slot=='B' ? 15 : -1;
}
