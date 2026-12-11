#ifndef HEXCAN_BOOT_I2C_H
#define HEXCAN_BOOT_I2C_H

#include "slot_boot.h"

/* Open-drain board pins. Setting high releases the line to the external pull-up. */
bool boot_i2c_sda(bool high);
bool boot_i2c_scl(bool high);
bool boot_i2c_read_sda(void);
bool boot_i2c_read_scl(void);
void boot_i2c_delay_us(uint32_t us);

/* Pins must already be released and configured for open-drain input/output. */
bool boot_i2c_hold_slots(void);
bool boot_i2c_reset_slot(char slot, bool asserted);
bool boot_i2c_select_rom(char slot, bool high);

#endif
