#include "slot_boot.h"

#undef NDEBUG
#include <assert.h>
#include <stddef.h>

typedef struct {
    uint8_t reg[4];
    uint8_t step;
    uint8_t fail_step;
    bool corrupt_read;
    bool pin_fault;
    bool select_stuck_high;
    bool check_startup;
} model_t;

static const uint8_t sequence[] = {1, 1, 2, 2, 3, 3, 0};

static bool model_write(void *context, uint8_t reg, uint8_t value)
{
    model_t *model = context;
    if (model->check_startup) {
        assert(model->step < sizeof(sequence));
        assert(reg == sequence[model->step]);
    }
    if (++model->step == model->fail_step) {
        return false;
    }
    if (reg == 3) {
        assert(model->reg[1] == 0x0c);
    }
    model->reg[reg] = value;
    return true;
}

static bool model_read(void *context, uint8_t reg, uint8_t *value)
{
    model_t *model = context;
    if (model->check_startup) {
        assert(model->step < sizeof(sequence));
        assert(reg == sequence[model->step]);
    }
    /* Inputs P0/P1 are pulled low and P2/P3 high and P4 low by the board.
     * Model unused, undriven inputs high to catch incomplete configuration. */
    uint8_t direction = model->reg[3];
    uint8_t pins = (model->reg[1] & (uint8_t)~direction) | (0xecu & direction);
    *value = reg == 0 ? (pins ^ model->reg[2]) : model->reg[reg];
    if (reg == 0 && model->select_stuck_high) {
        *value |= 0x10;
    }
    if (reg == 0 && model->pin_fault) {
        *value ^= 1;
    }
    if (++model->step == model->fail_step) {
        *value ^= 1;
        return model->corrupt_read;
    }
    return true;
}

int main(void)
{
    model_t model = {0};
    slot_boot_bus_t bus = {&model, model_write, model_read};
    for (uint16_t latch = 0; latch <= UINT8_MAX; ++latch) {
        for (uint16_t direction = 0; direction <= UINT8_MAX; ++direction) {
            model = (model_t){.check_startup = true, .reg = {0, (uint8_t)latch, 0xff, (uint8_t)direction}};
            assert(slot_boot_hold_both(&bus));
            assert(model.reg[3] == 0 && model.reg[1] == 0x0c);
        }
    }
    for (uint8_t step = 1; step <= sizeof(sequence); ++step) {
        for (uint8_t corrupt = 0; corrupt < 2; ++corrupt) {
            model = (model_t){.check_startup = true, .fail_step = step, .corrupt_read = corrupt != 0};
            assert(!slot_boot_hold_both(&bus));
            assert(model.step == step);
        }
    }
    model = (model_t){.pin_fault = true};
    assert(!slot_boot_hold_both(&bus));
    assert(!slot_boot_hold_both(NULL));

    model = (model_t){.reg = {0, 0xfe, 0, 0}};
    assert(slot_boot_hold_both(&bus) && model.reg[1] == 0x0c);
    assert(slot_boot_reset(&bus, 'B', false) && model.reg[1] == 0x0e);
    assert(slot_boot_select_rom(&bus, 'A', true) && model.reg[1] == 0x0a);
    assert(slot_boot_reset(&bus, 'A', false) && model.reg[1] == 0x0b);
    assert(!slot_boot_select_rom(&bus, 'A', false) && model.reg[1] == 0x0b);
    assert(slot_boot_reset(&bus, 'A', true) && slot_boot_select_rom(&bus, 'A', false));
    assert(model.reg[1] == 0x0e);
    assert(!slot_boot_reset(&bus, 'X', false) && model.reg[1] == 0x0e);
    model.reg[3] = 0xff;
    assert(!slot_boot_reset(&bus, 'A', false) && model.reg[1] == 0x0e);
    for (uint8_t step = 1; step <= 6; ++step) {
        model = (model_t){.reg = {0, 0x0e, 0, 0}, .fail_step=step};
        assert(!slot_boot_reset(&bus, 'A', false));
        assert((model.reg[1] & 0x0e) == 0x0e); /* The other slot stays released and in flash mode. */
    }
    for (uint8_t pins = 0; pins < 16; ++pins) {
        model = (model_t){.reg = {0, pins, 0, 0}};
        assert(slot_boot_select_sensors(&bus, true));
        assert(model.reg[1] == (pins | 0x10));
        assert(slot_boot_reset(&bus, 'A', true));
        assert(model.reg[1] == ((pins & ~1u) | 0x10));
        assert(slot_boot_select_rom(&bus, 'A', true));
        assert(model.reg[1] == ((pins & ~5u) | 0x10));
        assert(slot_boot_reset(&bus, 'B', true));
        assert(model.reg[1] == ((pins & ~7u) | 0x10));
        assert(slot_boot_select_sensors(&bus, false));
        assert(model.reg[1] == (pins & ~7u));
    }
    model = (model_t){.reg = {0, 0x2c, 0, 0}};
    assert(!slot_boot_select_sensors(&bus, true) && model.reg[1] == 0x2c);
    assert(!slot_boot_reset(&bus, 'A', false));
    model = (model_t){.select_stuck_high = true};
    assert(slot_boot_hold_both(&bus));
    assert(!slot_boot_select_sensors(&bus, false));
    assert(slot_boot_reset(&bus, 'A', false) && model.reg[1] == 0x0d);
    assert(slot_boot_reset(&bus, 'B', false) && model.reg[1] == 0x0f);
    assert(slot_boot_reset(&bus, 'A', true) && model.reg[1] == 0x0e);
    assert(slot_boot_reset(&bus, 'B', true) && model.reg[1] == 0x0c);
    return 0;
}
