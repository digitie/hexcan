#include "hexcan_ota.h"
#include "profile.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_ota_ops.h"
#include "esp_random.h"
#include "bootloader_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "sdkconfig.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static const char *const tag = "ota";
static esp_timer_handle_t trial_timer;
static const char home[] =
    "<!doctype html><meta charset=utf-8><title>HexCAN update</title>"
    "<h1>HexCAN firmware update</h1><p>" HEXCAN_BOARD "</p>"
    "<input id=f type=file accept=.cvota><button id=b>Install signed update</button><pre id=r></pre>"
    "<script>b.onclick=async()=>{if(!f.files.length)return;b.disabled=true;try{"
    "let v=await fetch('/update',{method:'POST',headers:{'Content-Type':'application/octet-stream',"
    "'X-HexCAN-Update':'CVOTA002'},body:f.files[0]});r.textContent=await v.text()}"
    "catch(e){r.textContent=e}b.disabled=false}</script>";

static void reset(void *unused)
{
    (void)unused;
    esp_restart();
}

static esp_timer_handle_t reset_after(uint64_t microseconds)
{
    esp_timer_handle_t timer;
    const esp_timer_create_args_t args = {.callback = reset, .name = "ota-deadline"};
    ESP_ERROR_CHECK(esp_timer_create(&args, &timer));
    ESP_ERROR_CHECK(esp_timer_start_once(timer, microseconds));
    return timer;
}

static esp_err_t page(httpd_req_t *request)
{
    httpd_resp_set_type(request, "text/html; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_send(request, home, HTTPD_RESP_USE_STRLEN);
}

static void service(void)
{
    uint32_t random[5];
    bootloader_random_enable();
    esp_fill_random(random, sizeof(random));
    bootloader_random_disable();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    ESP_ERROR_CHECK(esp_netif_create_default_wifi_ap() ? ESP_OK : ESP_FAIL);
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    init.nvs_enable = false;
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    uint8_t mac[6];
    ESP_ERROR_CHECK(esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP));
    wifi_config_t config = {.ap = {.channel = 1, .max_connection = 1, .authmode = WIFI_AUTH_WPA2_PSK}};
    snprintf((char *)config.ap.ssid, sizeof(config.ap.ssid), "HexCAN-%02X%02X%02X-%04" PRIx32, mac[3], mac[4], mac[5], random[4] & UINT32_C(0xffff));
    snprintf((char *)config.ap.password, sizeof(config.ap.password), "%08" PRIx32 "%08" PRIx32 "%08" PRIx32 "%08" PRIx32,
             random[0], random[1], random[2], random[3]);
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &config));
    ESP_ERROR_CHECK(esp_wifi_start());
    httpd_config_t server_config = HTTPD_DEFAULT_CONFIG();
    server_config.stack_size = 16384;
    server_config.recv_wait_timeout = 5;
    server_config.max_open_sockets = 2;
    httpd_handle_t server;
    ESP_ERROR_CHECK(httpd_start(&server, &server_config));
    const httpd_uri_t index = {.uri = "/", .method = HTTP_GET, .handler = page};
    const httpd_uri_t update = {.uri = "/update", .method = HTTP_POST, .handler = hexcan_ota_upload};
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &index));
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &update));
    (void)reset_after(600ULL * 1000000ULL);
    printf("OTA_AP ssid=%s password=%s url=http://192.168.4.1/\n", config.ap.ssid, config.ap.password);
}

bool hexcan_ota_boot(void)
{
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t state;
    ESP_LOGI(tag, "board=%s slot=%s release=%d", HEXCAN_BOARD, running->label, CONFIG_HEXCAN_OTA_SEQUENCE);
    if (esp_ota_get_state_partition(running, &state) == ESP_OK && state == ESP_OTA_IMG_PENDING_VERIFY) {
        ESP_LOGI(tag, "trial pending");
        trial_timer = reset_after(30ULL * 1000000ULL);
        return false;
    }
    if (!hexcan_ota_trust_ready()) { return false; }
    ESP_LOGI(tag, "USB service window: type OTA and Enter within 3 seconds");
    unsigned matched = 0;
    const int64_t deadline = esp_timer_get_time() + 3000000;
    while (esp_timer_get_time() < deadline) {
        char c;
        if (read(STDIN_FILENO, &c, 1) == 1) {
            if (matched == 3 && (c == '\r' || c == '\n')) {
                service();
                return true;
            }
            matched = (c == "OTA"[matched]) ? matched + 1 : (c == 'O');
            if (matched > 3) { matched = 0; }
        } else {
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }
    return false;
}

static esp_err_t retain_floor(void)
{
    nvs_handle_t handle;
    uint64_t retained = 0;
    esp_err_t err = nvs_flash_init();
    if (err == ESP_OK) { err = nvs_open("cvota", NVS_READWRITE, &handle); }
    if (err != ESP_OK) { return err; }
    err = nvs_get_u64(handle, "floor", &retained);
    bool first_factory_boot = err == ESP_ERR_NVS_NOT_FOUND &&
                              esp_ota_get_running_partition()->subtype == ESP_PARTITION_SUBTYPE_APP_FACTORY;
    if (err == ESP_OK && retained > CONFIG_HEXCAN_OTA_SEQUENCE && trial_timer != NULL) {
        err = ESP_ERR_INVALID_STATE;
    }
    if (first_factory_boot || (err == ESP_OK && retained < CONFIG_HEXCAN_OTA_SEQUENCE)) {
        err = nvs_set_u64(handle, "floor", CONFIG_HEXCAN_OTA_SEQUENCE);
        if (err == ESP_OK) { err = nvs_commit(handle); }
    }
    nvs_close(handle);
    return err;
}

void hexcan_ota_health(bool passed)
{
    if (trial_timer != NULL && !hexcan_ota_trust_ready()) { passed = false; }
    if (passed && trial_timer != NULL) {
        vTaskDelay(pdMS_TO_TICKS(2000)); // Keep reset/watchdog rollback armed during peripheral startup.
    }
    if (passed && sizeof(CONFIG_HEXCAN_OTA_ROOT) == 131) {
        esp_err_t err = retain_floor();
        if (err != ESP_OK) {
            ESP_LOGE(tag, "floor unavailable: %s", esp_err_to_name(err));
            passed = false;
        }
    }
    if (trial_timer == NULL) { return; }
    if (!passed) {
        ESP_LOGE(tag, "trial diagnostics or floor commit failed");
        ESP_ERROR_CHECK(esp_ota_mark_app_invalid_rollback_and_reboot());
        return;
    }
    ESP_ERROR_CHECK(esp_ota_mark_app_valid_cancel_rollback());
    ESP_ERROR_CHECK(esp_timer_stop(trial_timer));
    ESP_ERROR_CHECK(esp_timer_delete(trial_timer));
    trial_timer = NULL;
    ESP_LOGI(tag, "trial confirmed");
}
