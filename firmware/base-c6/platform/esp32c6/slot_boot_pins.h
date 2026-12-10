#pragma once
#include "sdkconfig.h"
#ifndef CONFIG_HEXCAN_SLOT_A_BOOT0_GPIO
#define CONFIG_HEXCAN_SLOT_A_BOOT0_GPIO (-1)
#endif
#ifndef CONFIG_HEXCAN_SLOT_B_BOOT0_GPIO
#define CONFIG_HEXCAN_SLOT_B_BOOT0_GPIO (-1)
#endif

/* Production Base-netlist.xml has zero released independent BOOT0 nets.
 * Replace this board map only after validating the actual PCB, including
 * defaults at reset. Kconfig alone must never repurpose an unrelated signal. */
enum { SLOT_A_REVIEWED_BOOT0=-1, SLOT_B_REVIEWED_BOOT0=-1 };
static inline int slot_boot_gpio(char slot)
{
    int pin=slot=='A' ? CONFIG_HEXCAN_SLOT_A_BOOT0_GPIO :
            slot=='B' ? CONFIG_HEXCAN_SLOT_B_BOOT0_GPIO : -1;
    int reviewed=slot=='A' ? SLOT_A_REVIEWED_BOOT0 : SLOT_B_REVIEWED_BOOT0;
    if (pin<0 || pin>23 || pin!=reviewed ||
        CONFIG_HEXCAN_SLOT_A_BOOT0_GPIO==CONFIG_HEXCAN_SLOT_B_BOOT0_GPIO) { return -1; }
    return pin;
}
