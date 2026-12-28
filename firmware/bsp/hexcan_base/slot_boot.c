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
    SLOT_BOOT_ALL_OUTPUTS = 0,
    SLOT_BOOT_SENSOR_SELECT = 0x10,
    SLOT_BOOT_PIN_MASK = 0x1f,
    SLOT_BOOT_ROM_OFFSET = 2
};

static bool slot_boot_matches(const slot_boot_bus_t *bus, uint8_t reg, uint8_t expected)
{
    uint8_t actual = 0;
    return bus->read_reg(bus->context, reg, &actual) && actual == expected;
}

/* A fault at the UART/sensor select input must not block NRST or BOOT0.
 * Always verify P0..P3. Verify P4 when explicitly changing the switch. */
static bool slot_boot_pins_match(const slot_boot_bus_t *bus, uint8_t expected,
                                 bool check_select)
{
    uint8_t pins;
    uint8_t mask = check_select ? SLOT_BOOT_PIN_MASK : 0x0f;
    return bus->read_reg(bus->context, SLOT_BOOT_INPUT, &pins) &&
           ((pins ^ expected) & mask) == 0;
}

static bool slot_boot_write_checked(const slot_boot_bus_t *bus, uint8_t reg, uint8_t value)
{
    return bus->write_reg(bus->context, reg, value) && slot_boot_matches(bus, reg, value);
}

static bool slot_boot_bus_valid(const slot_boot_bus_t *bus)
{
    return bus != NULL && bus->write_reg != NULL && bus->read_reg != NULL;
}

bool slot_boot_hold_both(const slot_boot_bus_t *bus)
{
    if (!slot_boot_bus_valid(bus)) {
        return false;
    }

    /* On a host-only reboot the ports may already be outputs. On POR the
     * latch is 0xff, so verify its new value before enabling any output. */
    return slot_boot_write_checked(bus, SLOT_BOOT_OUTPUT, SLOT_BOOT_SAFE_LEVELS) &&
           slot_boot_write_checked(bus, SLOT_BOOT_POLARITY, SLOT_BOOT_NO_INVERSION) &&
           slot_boot_write_checked(bus, SLOT_BOOT_CONFIG, SLOT_BOOT_ALL_OUTPUTS) &&
           slot_boot_pins_match(bus, SLOT_BOOT_SAFE_LEVELS, false);
}

static bool slot_boot_update(const slot_boot_bus_t *bus, uint8_t bit, bool level,
                             uint8_t must_be_low)
{
    uint8_t old_value;
    if (!slot_boot_bus_valid(bus) ||
        !slot_boot_matches(bus, SLOT_BOOT_CONFIG, SLOT_BOOT_ALL_OUTPUTS) ||
        !bus->read_reg(bus->context, SLOT_BOOT_OUTPUT, &old_value) ||
        (old_value & ~SLOT_BOOT_PIN_MASK) || (old_value & must_be_low) ||
        !slot_boot_pins_match(bus, old_value, false)) { return false; }
    uint8_t value = level ? (uint8_t)(old_value | bit) : (uint8_t)(old_value & ~bit);
    return slot_boot_write_checked(bus, SLOT_BOOT_OUTPUT, value) &&
           slot_boot_pins_match(bus, value, bit == SLOT_BOOT_SENSOR_SELECT);
}

static bool slot_boot_change(const slot_boot_bus_t *bus, char slot, bool boot0, bool level)
{
    if (slot != 'A' && slot != 'B') { return false; }
    unsigned index = (unsigned)(slot - 'A');
    uint8_t reset = (uint8_t)(1U << index);
    uint8_t bit = boot0 ? (uint8_t)(reset << SLOT_BOOT_ROM_OFFSET) : reset;
    return slot_boot_update(bus, bit, level, boot0 ? reset : 0);
}

bool slot_boot_select_sensors(const slot_boot_bus_t *bus, bool enabled)
{
    return slot_boot_update(bus, SLOT_BOOT_SENSOR_SELECT, enabled, 0);
}

bool slot_boot_reset(const slot_boot_bus_t *bus, char slot, bool asserted)
{
    return slot_boot_change(bus, slot, false, !asserted);
}

bool slot_boot_select_rom(const slot_boot_bus_t *bus, char slot, bool high)
{
    return slot_boot_change(bus, slot, true, !high);
}
