#include "base_startup.h"
#include "boot_i2c.h"

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_rom_sys.h"

static const char *const tag = "slot_boot";
enum {
    BASE_SCL = GPIO_NUM_8,
    BASE_SDA = GPIO_NUM_15,
    BASE_A_NSS = GPIO_NUM_18,
    BASE_B_NSS = GPIO_NUM_22,
    BASE_STRAP_HOLD_US = 3000
};

bool boot_i2c_sda(bool high) { return gpio_set_level(BASE_SDA, high) == ESP_OK; }
bool boot_i2c_scl(bool high) { return gpio_set_level(BASE_SCL, high) == ESP_OK; }
bool boot_i2c_read_sda(void) { return gpio_get_level(BASE_SDA) != 0; }
bool boot_i2c_read_scl(void) { return gpio_get_level(BASE_SCL) != 0; }
void boot_i2c_delay_us(uint32_t us) { esp_rom_delay_us(us); }

bool base_startup_hold_slots(void)
{
    const gpio_config_t nss = {
        .pin_bit_mask = (1ULL << BASE_A_NSS) | (1ULL << BASE_B_NSS),
        .mode = GPIO_MODE_OUTPUT,
    };
    const gpio_config_t i2c = {
        .pin_bit_mask = (1ULL << BASE_SCL) | (1ULL << BASE_SDA),
        .mode = GPIO_MODE_INPUT_OUTPUT_OD,
    };
    /* Preload inactive levels before enabling the output drivers. */
    bool nss_ready = gpio_set_level(BASE_A_NSS, 1) == ESP_OK &&
                     gpio_set_level(BASE_B_NSS, 1) == ESP_OK && gpio_config(&nss) == ESP_OK;
    esp_rom_delay_us(BASE_STRAP_HOLD_US);
    /* On a CPU-only reset a pad may still drive low. Observe both
     * pins before touching their output latches or changing the mux. */
    if (gpio_input_enable(BASE_SDA) != ESP_OK || gpio_input_enable(BASE_SCL) != ESP_OK ||
        !boot_i2c_read_sda() || !boot_i2c_read_scl()) {
        ESP_LOGE(tag, "I2C not idle before GPIO setup; slot state unknown. Reset Base EN");
        return false;
    }
    if (!boot_i2c_sda(true) || !boot_i2c_scl(true) || gpio_config(&i2c) != ESP_OK ||
        !boot_i2c_hold_slots()) {
        ESP_LOGE(tag, "U111 state unknown; slot service inhibited. Check bus and reset Base EN");
        return false;
    }
    if (!nss_ready) {
        ESP_LOGE(tag, "U111 resets requested; SPI deselect failed. Slot service inhibited");
        return false;
    }
    ESP_LOGI(tag, "U111 verified: both slot resets requested, both BOOT0 requests inactive");
    return true;
}
