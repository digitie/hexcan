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
} model_t;

static const uint8_t sequence[] = {1, 1, 2, 2, 3, 3, 0};

static bool model_write(void *context, uint8_t reg, uint8_t value)
{
    model_t *model = context;
    assert(model->step < sizeof(sequence));
    assert(reg == sequence[model->step]);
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
    assert(model->step < sizeof(sequence));
    assert(reg == sequence[model->step]);
    /* Inputs P0/P1 are pulled low and P2/P3 high by the board.
     * Model unused, undriven inputs high to catch incomplete configuration. */
    uint8_t direction = model->reg[3];
    uint8_t pins = (model->reg[1] & (uint8_t)~direction) | (0xfcu & direction);
    *value = reg == 0 ? (pins ^ model->reg[2]) : model->reg[reg];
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
            model = (model_t){.reg = {0, (uint8_t)latch, 0xff, (uint8_t)direction}};
            assert(slot_boot_hold_both(&bus));
            assert(model.reg[3] == 0 && model.reg[1] == 0x0c);
        }
    }
    for (uint8_t step = 1; step <= sizeof(sequence); ++step) {
        for (uint8_t corrupt = 0; corrupt < 2; ++corrupt) {
            model = (model_t){.fail_step = step, .corrupt_read = corrupt != 0};
            assert(!slot_boot_hold_both(&bus));
            assert(model.step == step);
        }
    }
    model = (model_t){.pin_fault = true};
    assert(!slot_boot_hold_both(&bus));
    assert(!slot_boot_hold_both(NULL));
    return 0;
}
