#include "slot_board.h"
#include "slot_boot.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

enum { SLOT_I2C_HZ = 100000, SLOT_I2C_TIMEOUT_MS = 10, SLOT_CONTROL_TIMEOUT_MS = 150 };
static const gpio_num_t irq_pins[] = {GPIO_NUM_3, GPIO_NUM_14};
static SemaphoreHandle_t control;
static i2c_master_dev_handle_t expander;
static unsigned irq_installed;

static bool write_reg(void *unused, uint8_t reg, uint8_t value)
{
    (void)unused;
    const uint8_t payload[] = {reg, value};
    return i2c_master_transmit(expander, payload, sizeof(payload), SLOT_I2C_TIMEOUT_MS) == ESP_OK;
}

static bool read_reg(void *unused, uint8_t reg, uint8_t *value)
{
    (void)unused;
    return i2c_master_transmit_receive(expander, &reg, 1, value, 1, SLOT_I2C_TIMEOUT_MS) == ESP_OK;
}

static const slot_boot_bus_t boot_bus = {.write_reg=write_reg, .read_reg=read_reg};

bool slot_board_init(void)
{
    if (control && expander) { return true; }
    /* Keep both selects high before restoring slot reset outputs. */
    if (gpio_set_level(SLOT_A_NSS, 1) != ESP_OK || gpio_set_level(SLOT_B_NSS, 1) != ESP_OK ||
        gpio_set_direction(SLOT_A_NSS, GPIO_MODE_OUTPUT) != ESP_OK ||
        gpio_set_direction(SLOT_B_NSS, GPIO_MODE_OUTPUT) != ESP_OK) { return false; }

    const gpio_config_t irq = {
        .pin_bit_mask=(1ULL << GPIO_NUM_3) | (1ULL << GPIO_NUM_14),
        .mode=GPIO_MODE_INPUT, .intr_type=GPIO_INTR_DISABLE
    };
    if (gpio_config(&irq) != ESP_OK) { return false; }
    /* The strapping pins are idle through EN sampling. */
    vTaskDelay(pdMS_TO_TICKS(3) + 1);
    control = xSemaphoreCreateMutex();
    if (!control) { return false; }
    const i2c_master_bus_config_t bus_config = {
        .i2c_port=I2C_NUM_0, .scl_io_num=GPIO_NUM_8, .sda_io_num=GPIO_NUM_15,
        .clk_source=I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt=7
    };
    const i2c_device_config_t device_config = {
        .dev_addr_length=I2C_ADDR_BIT_LEN_7, .device_address=SLOT_BOOT_I2C_ADDRESS,
        .scl_speed_hz=SLOT_I2C_HZ
    };
    i2c_master_bus_handle_t bus;
    if (i2c_new_master_bus(&bus_config, &bus) == ESP_OK) {
        if (i2c_master_bus_add_device(bus, &device_config, &expander) == ESP_OK) { return true; }
        (void)i2c_del_master_bus(bus);
    }
    vSemaphoreDelete(control);
    control = NULL;
    return false;
}

bool slot_board_lock(void)
{
    return control && xSemaphoreTake(control, pdMS_TO_TICKS(SLOT_CONTROL_TIMEOUT_MS) + 1) == pdTRUE;
}

void slot_board_unlock(void)
{
    (void)xSemaphoreGive(control);
}

bool slot_board_hold(void) { return slot_boot_hold_both(&boot_bus); }
bool slot_board_reset(char slot, bool asserted) { return slot_boot_reset(&boot_bus, slot, asserted); }
bool slot_board_boot0(char slot, bool high) { return slot_boot_select_rom(&boot_bus, slot, high); }

static void irq_notify(void *arg)
{
    BaseType_t yielded = pdFALSE;
    vTaskNotifyGiveFromISR((TaskHandle_t)arg, &yielded);
    if (yielded) { portYIELD_FROM_ISR(); }
}

bool slot_board_irq_start(unsigned slots)
{
    esp_err_t error = gpio_install_isr_service(0);
    if (error != ESP_OK && error != ESP_ERR_INVALID_STATE) { return false; }
    TaskHandle_t task = xTaskGetCurrentTaskHandle();
    for (unsigned i = 0; i < sizeof(irq_pins) / sizeof(irq_pins[0]); ++i) {
        if (!(slots & (1U << i))) { continue; }
        if (gpio_set_intr_type(irq_pins[i], GPIO_INTR_NEGEDGE) != ESP_OK ||
            gpio_isr_handler_add(irq_pins[i], irq_notify, task) != ESP_OK) {
            slot_board_irq_stop();
            return false;
        }
        irq_installed |= 1U << i;
    }
    return true;
}

void slot_board_irq_stop(void)
{
    for (unsigned i = 0; i < sizeof(irq_pins) / sizeof(irq_pins[0]); ++i) {
        if (!(irq_installed & (1U << i))) { continue; }
        (void)gpio_intr_disable(irq_pins[i]);
        (void)gpio_isr_handler_remove(irq_pins[i]);
    }
    irq_installed = 0;
}

bool slot_board_irq_asserted(char slot)
{
    if (slot != 'A' && slot != 'B') { return false; }
    unsigned index = (unsigned)(slot - 'A');
    return (irq_installed & (1U << index)) && gpio_get_level(irq_pins[index]) == 0;
}
