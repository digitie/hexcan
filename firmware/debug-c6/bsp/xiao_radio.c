#include "xiao_radio.h"
#include "driver/gpio.h"
#include "sdkconfig.h"

bool xiao_radio_prepare(void)
{
#if defined(CONFIG_HEXCAN_DEBUG_M5STACK_NANOC6) || defined(CONFIG_HEXCAN_DEBUG_FIXED_ANTENNA_TEST_FIXTURE)
    return true;
#else
    const gpio_num_t enable_n = GPIO_NUM_3;
    const gpio_num_t antenna = GPIO_NUM_14;
    return gpio_set_level(antenna, 0) == ESP_OK &&
           gpio_set_direction(antenna, GPIO_MODE_OUTPUT) == ESP_OK &&
           gpio_set_level(enable_n, 0) == ESP_OK &&
           gpio_set_direction(enable_n, GPIO_MODE_OUTPUT) == ESP_OK;
#endif
}
