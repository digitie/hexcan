#include "boot_i2c.h"

#include <stddef.h>

enum {
    BOOT_I2C_HALF_US = 5,
    BOOT_I2C_DATA_HOLD_US = 1,
    BOOT_I2C_SCL_WAIT_US = 1000,
    BOOT_I2C_WRITE_ADDR = SLOT_BOOT_I2C_ADDRESS << 1,
    BOOT_I2C_READ_ADDR = BOOT_I2C_WRITE_ADDR | 1
};

static bool boot_i2c_lower_clock(void)
{
    if (!boot_i2c_scl(false)) {
        return false;
    }
    boot_i2c_delay_us(BOOT_I2C_DATA_HOLD_US);
    return true;
}

static bool boot_i2c_raise_clock(void)
{
    if (!boot_i2c_scl(true)) {
        return false;
    }
    for (uint32_t us = 0; us < BOOT_I2C_SCL_WAIT_US; ++us) {
        if (boot_i2c_read_scl()) {
            boot_i2c_delay_us(BOOT_I2C_HALF_US);
            return boot_i2c_read_scl();
        }
        boot_i2c_delay_us(1);
    }
    return false;
}

/* Also handles a repeated START after the register-pointer ACK. */
static bool boot_i2c_start(void)
{
    if (!boot_i2c_sda(true)) {
        return false;
    }
    boot_i2c_delay_us(BOOT_I2C_HALF_US);
    if (!boot_i2c_read_sda() || !boot_i2c_raise_clock() ||
        !boot_i2c_read_sda() || !boot_i2c_sda(false)) {
        return false;
    }
    boot_i2c_delay_us(BOOT_I2C_HALF_US);
    return boot_i2c_lower_clock();
}

static bool boot_i2c_stop(void)
{
    if (!boot_i2c_sda(false)) {
        return false;
    }
    boot_i2c_delay_us(BOOT_I2C_HALF_US);
    if (!boot_i2c_raise_clock() || !boot_i2c_sda(true)) {
        return false;
    }
    boot_i2c_delay_us(BOOT_I2C_HALF_US);
    return boot_i2c_read_sda() && boot_i2c_read_scl();
}

/* Leave SCL released on a bad bit or NACK. Cleanup must not clock another bit. */
static bool boot_i2c_bit(bool release_sda, bool expected, bool *read_bit)
{
    if (!boot_i2c_sda(release_sda)) {
        return false;
    }
    boot_i2c_delay_us(BOOT_I2C_HALF_US);
    if (!boot_i2c_raise_clock()) {
        return false;
    }
    bool level = boot_i2c_read_sda();
    if (read_bit != NULL) {
        *read_bit = level;
    } else if (level != expected) {
        return false;
    }
    return boot_i2c_lower_clock();
}

static bool boot_i2c_send(uint8_t value)
{
    for (uint8_t mask = 0x80; mask != 0; mask >>= 1) {
        bool high = (value & mask) != 0;
        if (!boot_i2c_bit(high, high, NULL)) {
            return false;
        }
    }
    return boot_i2c_bit(true, false, NULL); /* Target ACK */
}

static bool boot_i2c_write_reg(void *context, uint8_t reg, uint8_t value)
{
    (void)context;
    return boot_i2c_start() && boot_i2c_send(BOOT_I2C_WRITE_ADDR) &&
           boot_i2c_send(reg) && boot_i2c_send(value) && boot_i2c_stop();
}

static bool boot_i2c_read_reg(void *context, uint8_t reg, uint8_t *value)
{
    (void)context;
    if (!boot_i2c_start() || !boot_i2c_send(BOOT_I2C_WRITE_ADDR) ||
        !boot_i2c_send(reg) || !boot_i2c_start() || !boot_i2c_send(BOOT_I2C_READ_ADDR)) {
        return false;
    }
    uint8_t byte = 0;
    for (uint8_t i = 0; i < 8; ++i) {
        bool bit;
        if (!boot_i2c_bit(true, false, &bit)) {
            return false;
        }
        byte = (uint8_t)((byte << 1) | bit);
    }
    if (!boot_i2c_bit(true, true, NULL) || !boot_i2c_stop()) { /* Host NACK */
        return false;
    }
    *value = byte;
    return true;
}

static const slot_boot_bus_t bus = {
    .write_reg = boot_i2c_write_reg,
    .read_reg = boot_i2c_read_reg,
};

static bool boot_i2c_idle(void)
{
    return boot_i2c_read_sda() && boot_i2c_read_scl();
}

static bool boot_i2c_finish(bool ok)
{
    if (!ok) {
        /* Leave SCL as-is. Releasing a low SCL here could finish an
         * interrupted write. A common EN reset releases both pins. */
        (void)boot_i2c_sda(true);
    }
    return ok;
}

bool boot_i2c_hold_slots(void)
{
    return boot_i2c_idle() && boot_i2c_finish(slot_boot_hold_both(&bus));
}

bool boot_i2c_reset_slot(char slot, bool asserted)
{
    return boot_i2c_idle() && boot_i2c_finish(slot_boot_reset(&bus, slot, asserted));
}

bool boot_i2c_select_rom(char slot, bool high)
{
    return boot_i2c_idle() && boot_i2c_finish(slot_boot_select_rom(&bus, slot, high));
}
