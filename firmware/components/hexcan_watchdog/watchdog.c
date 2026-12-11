#include "hexcan_watchdog.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "sdkconfig.h"
#include <stdlib.h>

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

void hexcan_watchdog_subscribe(void) { check(esp_task_wdt_add(NULL), "subscribe"); }
void hexcan_watchdog_feed(void) { check(esp_task_wdt_reset(), "feed"); }
void hexcan_watchdog_unsubscribe(void) { check(esp_task_wdt_delete(NULL), "unsubscribe"); }

_Noreturn void hexcan_watchdog_wait_for_reset(void)
{
    check(esp_task_wdt_status(NULL), "verify stalled task subscription");
    for (;;) { vTaskDelay(portMAX_DELAY); }
}
