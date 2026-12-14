#include "hexcan_watchdog.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "sdkconfig.h"
#include <stdlib.h>
#include <stdio.h>
#include <stdatomic.h>
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

enum { HEALTH_TASKS = 16, CHECK_US = 1000000, LATE_US = 5000000 };
static struct {
    TaskHandle_t owner;
    int64_t last, sampled;
} supervised[HEALTH_TASKS];
static portMUX_TYPE health_lock = portMUX_INITIALIZER_UNLOCKED;
static atomic_uint minimum_stack = UINT32_MAX, maximum_gap_ms, first_fault;

static _Atomic(void (*)(unsigned)) fault_callback;
void hexcan_health_observe(void (*callback)(unsigned))
{
    atomic_store(&fault_callback, callback);
}

static void fault(unsigned code)
{
    unsigned empty = 0;
    if (atomic_compare_exchange_strong(&first_fault, &empty, code)) {
        void (*callback)(unsigned) = atomic_load(&fault_callback);
        if (callback) { callback(code); }
    }
}

unsigned hexcan_health_fault(void) { return atomic_load(&first_fault); }

void hexcan_health_format(char *line, size_t capacity)
{
    const unsigned caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    unsigned free_bytes = heap_caps_get_free_size(caps);
    unsigned largest = heap_caps_get_largest_free_block(caps);
    unsigned low = heap_caps_get_minimum_free_size(caps);
    if (largest < 4096) { fault(3); }
    unsigned stack = atomic_load(&minimum_stack);
    snprintf(line, capacity, "mem=%u/%u/%u stk=%u gap=%u err=%u rst=%u", free_bytes, largest, low,
             stack == UINT32_MAX ? 0 : stack, atomic_load(&maximum_gap_ms), atomic_load(&first_fault),
             (unsigned)esp_reset_reason());
}

#if !CONFIG_ESP_INT_WDT || !CONFIG_ESP_TASK_WDT_EN
#error HexCAN requires CONFIG_ESP_INT_WDT and CONFIG_ESP_TASK_WDT_EN in sdkconfig
#endif
#if !CONFIG_ESP_SYSTEM_PANIC_PRINT_REBOOT && !CONFIG_ESP_SYSTEM_PANIC_SILENT_REBOOT
#error Select an automatic reboot panic handler for HexCAN watchdog recovery
#endif

#define HEXCAN_WATCHDOG_MS 30000U
static const char *const tag = "watchdog";

static void check(esp_err_t error, const char *operation)
{
    if (error != ESP_OK) {
        ESP_LOGE(tag, "%s failed: %s", operation, esp_err_to_name(error));
        abort(); /* Also enforce the configured panic policy in NDEBUG builds. */
    }
}

void hexcan_watchdog_start(void)
{
    const esp_task_wdt_config_t config = {
        .timeout_ms = HEXCAN_WATCHDOG_MS, .idle_core_mask = 1U, .trigger_panic = true
    };
#if CONFIG_ESP_TASK_WDT_INIT
    /* IDF owns the startup instance. Apply the same runtime policy to retained
     * sdkconfigs which initialized TWDT at 5 s with diagnostics only. */
    check(esp_task_wdt_reconfigure(&config), "reconfigure");
#else
    check(esp_task_wdt_init(&config), "initialize");
#endif
    ESP_LOGI(tag, "TWDT=%u ms IWDT=%d ms idle=CPU0 policy=panic/reboot reset_reason=%d",
             HEXCAN_WATCHDOG_MS, CONFIG_ESP_INT_WDT_TIMEOUT_MS, (int)esp_reset_reason());
}

void hexcan_watchdog_subscribe(void)
{
    check(esp_task_wdt_add(NULL), "subscribe");
    TaskHandle_t self = xTaskGetCurrentTaskHandle();
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&health_lock);
    unsigned i = 0;
    while (i < HEALTH_TASKS && supervised[i].owner) { ++i; }
    if (i < HEALTH_TASKS) {
        supervised[i].owner = self;
        supervised[i].last = now;
        supervised[i].sampled = now - CHECK_US;
    }
    portEXIT_CRITICAL(&health_lock);
    if (i == HEALTH_TASKS) { fault(4); }
}

void hexcan_watchdog_feed(void)
{
    check(esp_task_wdt_reset(), "feed");
    TaskHandle_t self = xTaskGetCurrentTaskHandle();
    int64_t now = esp_timer_get_time();
    bool sample = false;
    portENTER_CRITICAL(&health_lock);
    for (unsigned i = 0; i < HEALTH_TASKS; ++i) {
        if (supervised[i].owner != self) { continue; }
        int64_t elapsed = now - supervised[i].last;
        supervised[i].last = now;
        if (elapsed > LATE_US) { fault(1); }
        if (elapsed > 1000LL * atomic_load(&maximum_gap_ms)) {
            atomic_store(&maximum_gap_ms, (unsigned)(elapsed / 1000));
        }
        sample = now - supervised[i].sampled >= CHECK_US;
        if (sample) { supervised[i].sampled = now; }
        break;
    }
    portEXIT_CRITICAL(&health_lock);
    if (sample) {
        unsigned stack = uxTaskGetStackHighWaterMark(NULL);
        unsigned prior = atomic_load(&minimum_stack);
        while (stack < prior && !atomic_compare_exchange_weak(&minimum_stack, &prior, stack)) {}
        if (stack < 512) { fault(2); }
    }
}

void hexcan_watchdog_unsubscribe(void)
{
    TaskHandle_t self = xTaskGetCurrentTaskHandle();
    portENTER_CRITICAL(&health_lock);
    for (unsigned i = 0; i < HEALTH_TASKS; ++i) {
        if (supervised[i].owner == self) { supervised[i].owner = NULL; break; }
    }
    portEXIT_CRITICAL(&health_lock);
    check(esp_task_wdt_delete(NULL), "unsubscribe");
}

_Noreturn void hexcan_watchdog_wait_for_reset(void)
{
    check(esp_task_wdt_status(NULL), "verify stalled task subscription");
    for (;;) { vTaskDelay(portMAX_DELAY); }
}
