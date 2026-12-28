#ifndef HEXCAN_BASE_SLOT_BOOT_H
#define HEXCAN_BASE_SLOT_BOOT_H

#include <stdbool.h>
#include <stdint.h>

/* Bind these bounded register transactions to Base U111 (7-bit address 0x70). */
#define SLOT_BOOT_I2C_ADDRESS 0x70u

typedef struct {
    void *context;
    bool (*write_reg)(void *context, uint8_t reg, uint8_t value);
    bool (*read_reg)(void *context, uint8_t reg, uint8_t *value);
} slot_boot_bus_t;

/* Call exclusively after strap sampling and before servicing either slot.
 * True means the expander's pins read back the reset-held, normal-boot state.
 * On false the physical slot state is unknown. Inhibit all slot operations.
 */
bool slot_boot_hold_both(const slot_boot_bus_t *bus);

/* Serialize calls across both slots. A false return from a bus transaction
 * leaves the hardware state uncertain. BOOT0 changes require NRST held. */
bool slot_boot_reset(const slot_boot_bus_t *bus, char slot, bool asserted);
bool slot_boot_select_rom(const slot_boot_bus_t *bus, char slot, bool high);

/* Serialize with reset/BOOT0 writes. Release GPIO16/17 before switching.
 * False for enabled selects J105. On failure keep the pins high impedance. */
bool slot_boot_select_sensors(const slot_boot_bus_t *bus, bool enabled);

#endif
