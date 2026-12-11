#include "base_startup.h"
#include "boot_i2c.h"
#include "driver/gpio.h"
#include "esp_rom_sys.h"

#undef NDEBUG
#include <assert.h>

static bool level[23], input_enabled[23], configured, attempted;
static unsigned i2c_writes;

int gpio_set_level(int pin, uint32_t value)
{
    if (pin == GPIO_NUM_8 || pin == GPIO_NUM_15) {
        assert(input_enabled[GPIO_NUM_8] && input_enabled[GPIO_NUM_15]);
        ++i2c_writes;
    }
    level[pin] = value != 0;
    return ESP_OK;
}

int gpio_get_level(int pin)
{
    assert(input_enabled[pin]);
    return level[pin];
}

int gpio_input_enable(int pin)
{
    input_enabled[pin] = true;
    return ESP_OK;
}

int gpio_config(const gpio_config_t *config)
{
    if (config->mode == GPIO_MODE_INPUT_OUTPUT_OD) {
        assert(config->pin_bit_mask == ((1ULL << GPIO_NUM_8) | (1ULL << GPIO_NUM_15)));
        assert(i2c_writes == 2);
        configured = true;
    }
    return ESP_OK;
}

void esp_rom_delay_us(uint32_t us) { assert(us >= 3000); }
bool boot_i2c_hold_slots(void)
{
    assert(configured);
    attempted = true;
    return true;
}

int main(void)
{
    for (unsigned state = 0; state < 4; ++state) {
        bool scl = (state & 1) != 0, sda = (state & 2) != 0;
        level[GPIO_NUM_8] = scl;
        level[GPIO_NUM_15] = sda;
        input_enabled[GPIO_NUM_8] = input_enabled[GPIO_NUM_15] = false;
        i2c_writes = 0;
        configured = attempted = false;
        assert(base_startup_hold_slots() == (scl && sda));
        assert(attempted == (scl && sda));
        if (!attempted) {
            assert(!configured && i2c_writes == 0);
            assert(level[GPIO_NUM_8] == scl && level[GPIO_NUM_15] == sda);
        }
    }
    return 0;
}
