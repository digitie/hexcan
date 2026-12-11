#include "slot_board.h"
#include "base_startup.h"
#include "boot_i2c.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

enum { SLOT_CONTROL_TIMEOUT_MS = 150 };
static const gpio_num_t irq_pins[] = {GPIO_NUM_3, GPIO_NUM_14};
static SemaphoreHandle_t control;
static bool startup_attempted, control_fault;
static unsigned irq_installed;

bool slot_board_init(void)
{
    if (control) { return true; }
    const gpio_config_t irq = {
        .pin_bit_mask=(1ULL << GPIO_NUM_3) | (1ULL << GPIO_NUM_14),
        .mode=GPIO_MODE_INPUT, .intr_type=GPIO_INTR_DISABLE
    };
    if (gpio_config(&irq) != ESP_OK) { return false; }
    control = xSemaphoreCreateMutex();
    return control != NULL;
}

bool slot_board_lock(void)
{
    return control && xSemaphoreTake(control, pdMS_TO_TICKS(SLOT_CONTROL_TIMEOUT_MS) + 1) == pdTRUE;
}

void slot_board_unlock(void)
{
    (void)xSemaphoreGive(control);
}

/* An interrupted I2C write must not be followed with more clocks, even
 * for a recovery attempt. EN resets U111 and clears this software latch. */
static bool slot_board_checked(bool ok)
{
    if (!ok) { control_fault = true; }
    return ok;
}

bool slot_board_hold(void)
{
    if (!startup_attempted) {
        startup_attempted = true;
        return slot_board_checked(base_startup_hold_slots());
    }
    return !control_fault && slot_board_checked(boot_i2c_hold_slots());
}

bool slot_board_reset(char slot, bool asserted)
{
    return startup_attempted && !control_fault && slot_board_checked(boot_i2c_reset_slot(slot, asserted));
}

bool slot_board_boot0(char slot, bool high)
{
    return startup_attempted && !control_fault && slot_board_checked(boot_i2c_select_rom(slot, high));
}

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
