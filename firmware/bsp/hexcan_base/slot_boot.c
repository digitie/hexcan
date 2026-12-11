#include "slot_boot.h"

#include <stddef.h>

enum {
    SLOT_BOOT_INPUT = 0,
    SLOT_BOOT_OUTPUT = 1,
    SLOT_BOOT_POLARITY = 2,
    SLOT_BOOT_CONFIG = 3,
    /* P0/P1 low hold NRST. P2/P3 high turn the BOOT0 switches off. */
    SLOT_BOOT_SAFE_LEVELS = 0x0c,
    SLOT_BOOT_NO_INVERSION = 0,
    SLOT_BOOT_ALL_OUTPUTS = 0
};

static bool slot_boot_matches(const slot_boot_bus_t *bus, uint8_t reg, uint8_t expected)
{
    uint8_t actual = 0;
    return bus->read_reg(bus->context, reg, &actual) && actual == expected;
}

static bool slot_boot_write_checked(const slot_boot_bus_t *bus, uint8_t reg, uint8_t value)
{
    return bus->write_reg(bus->context, reg, value) && slot_boot_matches(bus, reg, value);
}

bool slot_boot_hold_both(const slot_boot_bus_t *bus)
{
    if (bus == NULL || bus->write_reg == NULL || bus->read_reg == NULL) {
        return false;
    }

    /* On a host-only reboot the ports may already be outputs. On POR the
     * latch is 0xff, so verify its new value before enabling any output. */
    return slot_boot_write_checked(bus, SLOT_BOOT_OUTPUT, SLOT_BOOT_SAFE_LEVELS) &&
           slot_boot_write_checked(bus, SLOT_BOOT_POLARITY, SLOT_BOOT_NO_INVERSION) &&
           slot_boot_write_checked(bus, SLOT_BOOT_CONFIG, SLOT_BOOT_ALL_OUTPUTS) &&
           slot_boot_matches(bus, SLOT_BOOT_INPUT, SLOT_BOOT_SAFE_LEVELS);
}
