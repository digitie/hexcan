#include "slot_recovery.h"
#include "slot_guard.h"
#include "hexcan_ota.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "nvs_flash.h"
#include "sdkconfig.h"
#include <stdatomic.h>

/* Absence means no fault this power epoch. A nonzero sequence records the
 * first fault. Setting bit 31 locks both slots after a second fault. */
static const char *const tag = "slot-guard";
static const char *const ns = "slot_guard";
static const char *const key = "fault_release";
static atomic_bool trial_readonly;

static esp_err_t load_guard(uint32_t *value)
{
    esp_err_t e = nvs_flash_init();
    if (e != ESP_OK) { return e; } /* Never erase fleet configuration to recover a guard. */
    nvs_handle_t h;
    e = nvs_open(ns, NVS_READONLY, &h);
    if (e == ESP_ERR_NVS_NOT_FOUND) { *value = 0; return ESP_OK; }
    if (e != ESP_OK) { return e; }
    e = nvs_get_u32(h, key, value);
    nvs_close(h);
    if (e == ESP_ERR_NVS_NOT_FOUND) { *value = 0; return ESP_OK; }
    if (e == ESP_OK && !(*value & ~SLOT_GUARD_HELD)) { return ESP_ERR_INVALID_STATE; }
    return e;
}

static bool store_guard(uint32_t value)
{
    nvs_handle_t h;
    esp_err_t e = nvs_open(ns, NVS_READWRITE, &h);
    if (e == ESP_OK) {
        e = value ? nvs_set_u32(h, key, value) : nvs_erase_key(h, key);
        if (e == ESP_OK) { e = nvs_commit(h); }
        nvs_close(h);
    }
    if (e != ESP_OK) { ESP_LOGE(tag, "guard write failed: %s", esp_err_to_name(e)); }
    return e == ESP_OK;
}

static bool running_state(esp_ota_img_states_t expected)
{
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t state;
    return running && running->subtype != ESP_PARTITION_SUBTYPE_APP_FACTORY &&
           esp_ota_get_state_partition(running, &state) == ESP_OK && state == expected;
}

static slot_reset_class_t classify(esp_reset_reason_t reason)
{
    switch (reason) {
    case ESP_RST_POWERON: return SLOT_RESET_COLD;
    case ESP_RST_SW: return SLOT_RESET_SOFTWARE;
    case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: case ESP_RST_PANIC:
    case ESP_RST_BROWNOUT: return SLOT_RESET_FAULT;
    case ESP_RST_EXT: case ESP_RST_USB: case ESP_RST_JTAG: case ESP_RST_DEEPSLEEP: return SLOT_RESET_OTHER_CLEAN;
    default: return SLOT_RESET_UNKNOWN;
    }
}

slot_boot_policy_t slot_recovery_boot(void)
{
    uint32_t saved = 0;
    esp_err_t e = load_guard(&saved);
    if (e != ESP_OK) {
        ESP_LOGE(tag, "guard unavailable: %s", esp_err_to_name(e));
        return SLOT_BOOT_HOLD;
    }
    slot_reset_class_t cause = classify(esp_reset_reason());
    bool pending = running_state(ESP_OTA_IMG_PENDING_VERIFY);
    bool trusted = (saved & SLOT_GUARD_HELD) && cause == SLOT_RESET_SOFTWARE && pending && hexcan_ota_trust_ready();
    slot_guard_decision_t d = slot_guard_decide(saved, CONFIG_HEXCAN_OTA_SEQUENCE, cause, trusted);
    if (saved != d.next && !store_guard(d.next)) { return SLOT_BOOT_HOLD; }
    if (pending) { atomic_store(&trial_readonly, true); }
    if (d.policy == SLOT_BOOT_TRIAL) { ESP_LOGW(tag, "testing newer signed candidate in RO"); }
    else if (d.policy == SLOT_BOOT_RUN && cause == SLOT_RESET_FAULT) {
        ESP_LOGW(tag, "first fault this power epoch, restarting slots in RO");
    }
    return d.policy;
}

bool slot_recovery_trial_readonly(void)
{
    return atomic_load(&trial_readonly);
}

bool slot_recovery_confirm(bool repair)
{
    if (!running_state(ESP_OTA_IMG_VALID) || (repair && !store_guard(0))) { return false; }
    atomic_store(&trial_readonly, false);
    return true;
}
