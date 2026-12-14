#include "hexcan_ota.h"
#include "history.h"
#include "hexcan_watchdog.h"
#include "pair_radio.h"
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
#include "esp_wifi_default.h"
#include <stdatomic.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "sdkconfig.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static const char *const tag = "ota";
static esp_err_t release_floor(bool advance);
static esp_timer_handle_t trial_timer;
void hexcan_ota_info(void)
{
    uint8_t mac[6];
    const esp_partition_t *slot=esp_ota_get_running_partition();
    char health[96];
    hexcan_health_format(health,sizeof(health));
    if (!slot || esp_read_mac(mac,ESP_MAC_WIFI_STA)!=ESP_OK) { puts("HXINFO ERROR"); return; }
    printf("HXINFO board=%s layout=%s role=%u mac=" MACSTR " release=%d slot=%s trust=%u confirmed=%u "
           "nodes=%012" PRIx64 ",%012" PRIx64 ",%012" PRIx64 " %s\n",
           HEXCAN_BOARD,HEXCAN_LAYOUT,(unsigned)pair_radio_local_role(),MAC2STR(mac),
           CONFIG_HEXCAN_OTA_SEQUENCE,slot->label,(unsigned)hexcan_ota_trust_ready(),(unsigned)hexcan_confirmed_app(),
           pair_radio_station_id(PAIR_ROLE_CONTROLLER),pair_radio_station_id(PAIR_ROLE_DISPLAY),
           pair_radio_station_id(PAIR_ROLE_DEBUG),health);
    fflush(stdout);
}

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

/* Only the live receiver task manages the same-channel maintenance AP. */
static esp_netif_t *hybrid_ap;
static httpd_handle_t hybrid_server;
static int64_t hybrid_until;
enum { AP_CLOSED, AP_READY, AP_BUSY, AP_DRAIN };
static atomic_int session_state;

static esp_err_t hybrid_upload(httpd_req_t *request)
{
    int ready=AP_READY;
    if (!atomic_compare_exchange_strong(&session_state,&ready,AP_BUSY)) { return ESP_FAIL; }
    esp_err_t result=hexcan_ota_upload(request);
    int busy=AP_BUSY;
    if (!atomic_compare_exchange_strong(&session_state,&busy,AP_READY)) {
        atomic_store(&session_state,AP_CLOSED);
    }
    return result;
}

bool hexcan_hybrid_active(void) { return hybrid_until!=0; }

void hexcan_hybrid_tick(void)
{
    if (!hybrid_until || esp_timer_get_time()<hybrid_until) { return; }
    /* Close admission in one step even if the HTTP worker finishes concurrently. */
    int previous=atomic_exchange(&session_state,AP_DRAIN);
    if ((previous==AP_BUSY || previous==AP_DRAIN) && esp_timer_get_time()-hybrid_until<180000000) {
        return;
    }
    atomic_store(&session_state,AP_CLOSED);
    wifi_config_t guard={.ap={.ssid="HexCAN-off", .ssid_hidden=1, .channel=1,
                              .max_connection=1, .authmode=WIFI_AUTH_WPA2_PSK}};
    for (unsigned i=0;i<32;++i) { guard.ap.password[i]='A'+esp_random()%26; }
    if (esp_wifi_set_config(WIFI_IF_AP,&guard)!=ESP_OK) {
        /* Disconnect even if rotating the temporary secret failed. */
        (void)esp_wifi_set_mode(WIFI_MODE_STA);
    }
    if (esp_wifi_set_mode(WIFI_MODE_STA)!=ESP_OK) { return; }
    if (hybrid_server && httpd_stop(hybrid_server)!=ESP_OK) { return; }
    hybrid_server=NULL;
    hybrid_until=0;
}

bool hexcan_hybrid_open(const uint8_t key[20], bool display)
{
    if (hybrid_until || !hexcan_confirmed_app() || !hexcan_ota_trust_ready()) { return false; }
    wifi_config_t cfg={.ap={.channel=1,.max_connection=1,.authmode=WIFI_AUTH_WPA2_PSK}};
    for (unsigned i=0;i<20;++i) {
        if (key[i]<'2' || key[i]>'Z') { return false; }
        cfg.ap.password[i]=key[i];
    }
    strcpy((char *)cfg.ap.ssid,display ? "HexCAN-Display" : "HexCAN-Controller");
    if (!hybrid_ap) {
        esp_netif_config_t net=ESP_NETIF_DEFAULT_WIFI_AP();
        hybrid_ap=esp_netif_new(&net);
        if (!hybrid_ap) { return false; }
        if (esp_netif_attach_wifi_ap(hybrid_ap)!=ESP_OK || esp_wifi_set_default_wifi_ap_handlers()!=ESP_OK) {
            esp_netif_destroy_default_wifi(hybrid_ap);
            hybrid_ap=NULL;
            return false;
        }
    }
    httpd_config_t config=HTTPD_DEFAULT_CONFIG();
    config.stack_size=16384;
    config.max_open_sockets=2;
    config.recv_wait_timeout=config.send_wait_timeout=3;
    const httpd_uri_t root={.uri="/",.method=HTTP_GET,.handler=page};
    const httpd_uri_t update={.uri="/update",.method=HTTP_POST,.handler=hybrid_upload};
    if (esp_wifi_set_mode(WIFI_MODE_APSTA)!=ESP_OK) { return false; }
    hybrid_until=1;
    if (esp_wifi_set_config(WIFI_IF_AP,&cfg)!=ESP_OK || httpd_start(&hybrid_server,&config)!=ESP_OK ||
        httpd_register_uri_handler(hybrid_server,&root)!=ESP_OK ||
        httpd_register_uri_handler(hybrid_server,&update)!=ESP_OK) {
        hexcan_hybrid_tick();
        return false;
    }
    hybrid_until=esp_timer_get_time()+120000000;
    atomic_store(&session_state,AP_READY);
    return true;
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
    return hexcan_ota_boot_with_radio(true);
}

bool hexcan_ota_boot_with_radio(bool radio_available)
{
    hexcan_history_boot(CONFIG_HEXCAN_OTA_SEQUENCE);
    const esp_partition_t *running = esp_ota_get_running_partition();
    ESP_LOGI(tag, "board=%s slot=%s release=%d", HEXCAN_BOARD, running ? running->label : "?",
             CONFIG_HEXCAN_OTA_SEQUENCE);
    if (running == NULL || running->subtype != ESP_PARTITION_SUBTYPE_APP_FACTORY) {
        esp_ota_img_states_t state = ESP_OTA_IMG_UNDEFINED;
        esp_err_t err = esp_ota_get_state_partition(running, &state);
        if (err == ESP_OK && state == ESP_OTA_IMG_PENDING_VERIFY) {
            ESP_LOGI(tag, "trial pending");
            trial_timer = reset_after(30ULL * 1000000ULL);
            return false;
        }
        if (err != ESP_OK || state != ESP_OTA_IMG_VALID) {
            ESP_LOGE(tag, "Unconfirmed OTA slot (read=%s state=%" PRIu32 "); retrying boot in 30s",
                     esp_err_to_name(err), (uint32_t)state);
            (void)reset_after(30ULL * 1000000ULL);
            return true;
        }
    }
    if (!hexcan_ota_trust_ready()) { return false; }
    if (release_floor(true) != ESP_OK) {
        ESP_LOGE(tag, "Confirmed release floor unavailable");
        return false;
    }
    ESP_LOGI(tag, "USB service window: OTA, OTATX, OTARX or OTAWIRE within 3 seconds");
    char mode[12] = {0};
    size_t used = 0;
    const int64_t deadline = esp_timer_get_time() + 3000000;
    while (esp_timer_get_time() < deadline) {
        char c;
        if (read(STDIN_FILENO, &c, 1) == 1) {
            if (c == '\r' || c == '\n') {
                if (radio_available && strcmp(mode, "OTA") == 0) {
                    service();
                    return true;
                }
                if ((radio_available && (!strcmp(mode, "OTATX") || !strcmp(mode, "OTARX"))) ||
                    !strcmp(mode, "OTAWIRE")) {
                    hexcan_ota_transport_run(mode);
                    return true;
                }
                used = 0;
                mode[0] = '\0';
            } else if (used < sizeof(mode) - 1U) {
                mode[used++] = c;
                mode[used] = '\0';
            }
        } else {
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }
    return false;
}

static esp_err_t release_floor(bool advance)
{
    nvs_handle_t handle;
    uint64_t retained = 0;
    esp_err_t err = nvs_flash_init();
    if (err == ESP_OK) { err = nvs_open("cvota", advance ? NVS_READWRITE : NVS_READONLY, &handle); }
    if (err != ESP_OK) { return err; }
    err = nvs_get_u64(handle, "floor", &retained);
    bool first_factory_boot = err == ESP_ERR_NVS_NOT_FOUND &&
                              esp_ota_get_running_partition()->subtype == ESP_PARTITION_SUBTYPE_APP_FACTORY;
    if (!advance && err == ESP_OK && (!retained || retained > CONFIG_HEXCAN_OTA_SEQUENCE)) {
        err = ESP_ERR_INVALID_STATE;
    }
    if (advance && (first_factory_boot || (err == ESP_OK && retained < CONFIG_HEXCAN_OTA_SEQUENCE))) {
        err = nvs_set_u64(handle, "floor", CONFIG_HEXCAN_OTA_SEQUENCE);
        if (err == ESP_OK) { err = nvs_commit(handle); }
    }
    nvs_close(handle);
    return err;
}

void hexcan_ota_health(bool passed)
{
    hexcan_ota_health_checked(passed, NULL);
}

void hexcan_ota_health_checked(bool passed, bool (*preconfirm)(void))
{
    if (trial_timer != NULL && !hexcan_ota_trust_ready()) { passed = false; }
    if (passed && trial_timer != NULL) {
        vTaskDelay(pdMS_TO_TICKS(2000)); // Keep reset/watchdog rollback armed during peripheral startup.
        if (preconfirm) { passed = preconfirm(); }
    }
    if (passed && trial_timer != NULL) {
        esp_err_t err = release_floor(false);
        if (err != ESP_OK) {
            ESP_LOGE(tag, "floor unavailable: %s", esp_err_to_name(err));
            passed = false;
        }
    }
    if (trial_timer == NULL) { return; }
    if (!passed) {
        ESP_LOGE(tag, "trial diagnostics or floor check failed");
        hexcan_history_event(HX_ROLLBACK, 0);
        ESP_ERROR_CHECK(esp_ota_mark_app_invalid_rollback_and_reboot());
        return;
    }
    ESP_ERROR_CHECK(esp_ota_mark_app_valid_cancel_rollback());
    ESP_ERROR_CHECK(esp_timer_stop(trial_timer));
    ESP_ERROR_CHECK(esp_timer_delete(trial_timer));
    trial_timer = NULL;
    /* A power loss here leaves a valid running image. Its compiled sequence
     * already bounds subsequent installs; next boot reconciles NVS. */
    if (release_floor(true) != ESP_OK) {
        ESP_LOGE(tag, "Confirmed floor persistence deferred until next boot");
    }
    hexcan_history_event(HX_CONFIRMED, CONFIG_HEXCAN_OTA_SEQUENCE);
    hexcan_diag_info(tag, "trial confirmed release %d", CONFIG_HEXCAN_OTA_SEQUENCE);
}
