#pragma once
#include <stdint.h>
enum { ESP_OK, GPIO_MODE_OUTPUT, GPIO_MODE_INPUT_OUTPUT_OD };
enum { GPIO_NUM_8 = 8, GPIO_NUM_15 = 15, GPIO_NUM_18 = 18, GPIO_NUM_22 = 22 };
typedef struct { uint64_t pin_bit_mask; int mode; } gpio_config_t;
int gpio_config(const gpio_config_t *config);
int gpio_input_enable(int pin);
int gpio_set_level(int pin, uint32_t level);
int gpio_get_level(int pin);
