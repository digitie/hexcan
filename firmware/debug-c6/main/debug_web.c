#include "debug_web.h"
#ifdef CONFIG_HEXCAN_DEBUG_M5STACK_NANOC6
#include "hexcan_observer.h"
#include "hexcan_watchdog.h"
#include "esp_http_server.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include <stdio.h>
#include <string.h>
#include <inttypes.h>
#include <stdatomic.h>

static QueueHandle_t requests;
static httpd_handle_t server;
static bool closing;
static esp_netif_t *ap;
static atomic_bool active;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static struct {
    int64_t stamp;
    char text[144];
} rows[12];
static const char *const names[]={"A.HS1","A.HS2","A.FT","B.HS1","B.HS2","B.FT"};
static uint32_t recent[8], samples;
static unsigned recent_count;

static void store_row(unsigned index, const char *text)
{
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&lock);
    if (atomic_load(&active)) {
        strlcpy(rows[index].text, text, sizeof(rows[index].text));
        rows[index].stamp = now;
    }
    portEXIT_CRITICAL(&lock);
}

static void log_line(const pair_log_t *log)
{
    if (!atomic_load(&active)) { return; }
    if (log->source==PAIR_ROLE_CONTROLLER && !strncmp(log->text,"gw: ",4) && strstr(log->text," mode=")) {
        for (unsigned i=0;i<6;++i) {
            size_t n=strlen(names[i]);
            if (!strncmp(log->text+4,names[i],n) && log->text[4+n]==' ') {
                store_row(5+i,log->text+5+n);
                break;
            }
        }
    }
    unsigned source = log->source == PAIR_ROLE_CONTROLLER ? 0 : 1;
    char text[144];
    snprintf(text, sizeof(text), "#%" PRIu32 " %s", log->sequence, log->text);
    if (!strncmp(log->text, "mem=", 4)) { store_row(source, text); }
    else if (log->event != PAIR_LOG_HEARTBEAT) {
        if (!log->text[0]) {
            snprintf(text, sizeof(text), "#%" PRIu32 " event=%u value=%" PRIu32,
                     log->sequence, (unsigned)log->event, log->value);
        }
        store_row(source + 2, text);
    }
}

static void sample_line(const hexcan_sample_t *s)
{
    if (!atomic_load(&active)) { return; }
    uint32_t key=s->frame.id | ((uint32_t)!!(s->frame.flags & HEXCAN_GW_IDE)<<29);
    unsigned index=0;
    uint32_t ids[8];
    portENTER_CRITICAL(&lock);
    while (index<recent_count && recent[index]!=key) { ++index; }
    if (index==recent_count && recent_count<8) { ++recent_count; }
    if (index==8) { index=7; }
    memmove(recent+1,recent,index*sizeof(key));
    recent[0]=key;
    memcpy(ids,recent,sizeof(ids));
    unsigned count=recent_count;
    uint32_t total=++samples;
    portEXIT_CRITICAL(&lock);
    char text[144];
    int pos=snprintf(text,sizeof(text),"%" PRIu32,total);
    for (unsigned i=0;i<count;++i) {
        pos+=snprintf(text+pos,sizeof(text)-(size_t)pos," %c%08" PRIX32,
                      ids[i]>>29 ? 'X':'S',ids[i]&0x1fffffffU);
    }
    store_row(11,text);
    snprintf(text, sizeof(text), "P%u  %08" PRIX32 "  len %u  gen %" PRIu32 "  #%" PRIu32
             "  drop %" PRIu32 "/%" PRIu32, (unsigned)s->frame.port, s->frame.id,
             (unsigned)s->frame.len, s->generation, s->sequence, s->dropped, s->local_dropped);
    store_row(4, text);
}

static bool header(httpd_req_t *req, const char *name, const char *value)
{
    char buf[40];
    return httpd_req_get_hdr_value_str(req, name, buf, sizeof(buf)) == ESP_OK && !strcmp(buf, value);
}

static esp_err_t allowed(httpd_req_t *req)
{
    return atomic_load(&active) && header(req, "Host", "192.168.4.1") &&
           header(req, "Origin", "http://192.168.4.1") ? ESP_OK : ESP_FAIL;
}

static esp_err_t page(httpd_req_t *req)
{
    extern const char html[] asm("_binary_index_html_start");
    if (!atomic_load(&active) || !header(req, "Host", "192.168.4.1")) { return ESP_FAIL; }
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "X-Frame-Options", "DENY");
    return httpd_resp_sendstr(req, html);
}

static esp_err_t snapshot(httpd_req_t *req)
{
    if (req->method == HTTP_GET) { return ESP_OK; }
    uint8_t command;
    httpd_ws_frame_t frame = {.payload = &command};
    if (!atomic_load(&active) || httpd_ws_recv_frame(req, &frame, 1) != ESP_OK ||
        !frame.final || frame.type != HTTPD_WS_TYPE_TEXT || frame.len != 1 || command != '?') { return ESP_FAIL; }
    char text[2048];
    hexcan_health_format(text, sizeof(text));
    size_t used = strlen(text);
    for (unsigned i = 0; i < sizeof(rows)/sizeof(rows[0]); ++i) {
        char line[sizeof(rows[0].text)];
        portENTER_CRITICAL(&lock);
        int64_t stamp = rows[i].stamp;
        memcpy(line, rows[i].text, sizeof(line));
        portEXIT_CRITICAL(&lock);
        int age = stamp ? (int)((esp_timer_get_time() - stamp) / 1000) : -1;
        int n = snprintf(text + used, sizeof(text) - used, "\n%d %s", age, line);
        if (n < 0 || (size_t)n >= sizeof(text) - used) { return ESP_FAIL; }
        used += n;
    }
    httpd_ws_frame_t result = {.type = HTTPD_WS_TYPE_TEXT, .payload = (uint8_t *)text, .len = used};
    return httpd_ws_send_frame(req, &result);
}

static wifi_config_t credentials(void)
{
    wifi_config_t cfg = {.ap = {.ssid="HexCAN-Debug", .channel=1, .max_connection=1,
                                 .authmode=WIFI_AUTH_WPA2_PSK}};
    for (unsigned i = 0; i < 20; ++i) {
        cfg.ap.password[i] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"[esp_random() & 31];
    }
    return cfg;
}

static bool close_web(void)
{
    atomic_store(&active, false);
    closing = true;
    wifi_config_t guard = credentials();
    guard.ap.ssid_hidden = 1;
    (void)esp_wifi_set_config(WIFI_IF_AP, &guard);
    if (esp_wifi_set_mode(WIFI_MODE_STA) != ESP_OK) { return false; }
    if (server && httpd_stop(server) != ESP_OK) { return false; }
    server = NULL;
    closing = false;
    portENTER_CRITICAL(&lock);
    memset(rows, 0, sizeof(rows));
    recent_count=samples=0;
    portEXIT_CRITICAL(&lock);
    return true;
}

static bool open_web(void)
{
    if (!ap) {
        esp_netif_config_t config = ESP_NETIF_DEFAULT_WIFI_AP();
        ap = esp_netif_new(&config);
        if (!ap) { return false; }
        if (esp_netif_attach_wifi_ap(ap) != ESP_OK || esp_wifi_set_default_wifi_ap_handlers() != ESP_OK) {
            esp_netif_destroy_default_wifi(ap);
            ap = NULL;
            return false;
        }
    }
    wifi_config_t cfg = credentials();
    httpd_config_t http = HTTPD_DEFAULT_CONFIG();
    http.stack_size = 8192;
    http.recv_wait_timeout = http.send_wait_timeout = 2;
    http.max_open_sockets = 3;
    http.lru_purge_enable = true;
    httpd_uri_t root = {.uri="/", .method=HTTP_GET, .handler=page};
    httpd_uri_t ws = {.uri="/live", .method=HTTP_GET, .handler=snapshot, .is_websocket=true,
                      .ws_pre_handshake_cb=allowed};
    if (esp_wifi_set_mode(WIFI_MODE_APSTA) != ESP_OK ||
        esp_wifi_set_config(WIFI_IF_AP, &cfg) != ESP_OK ||
        httpd_start(&server, &http) != ESP_OK || httpd_register_uri_handler(server, &root) != ESP_OK ||
        httpd_register_uri_handler(server, &ws) != ESP_OK) {
        close_web();
        return false;
    }
    atomic_store(&active, true);
    printf("HXWEB http://192.168.4.1/ ssid=HexCAN-Debug password=%s ttl=600\n", (char *)cfg.ap.password);
    return true;
}

static void web_task(void *unused)
{
    (void)unused;
    int64_t deadline = 0;
    hexcan_watchdog_subscribe();
    for (;;) {
        bool on;
        if (xQueueReceive(requests, &on, pdMS_TO_TICKS(500)) == pdTRUE) {
            if ((closing || server) && !close_web()) { puts("HXWEB STOPPING"); }
            else if (!on) { puts("HXWEB OFF"); }
            else if (open_web()) { deadline = esp_timer_get_time() + 600000000; }
            else { puts("HXWEB FAILED"); }
            fflush(stdout);
        }
        if (closing || (server && esp_timer_get_time() >= deadline)) {
            if (close_web()) { puts("HXWEB CLOSED"); }
        }
        hexcan_watchdog_feed();
    }
}

static void web_request(bool on)
{
    if (!requests || xQueueSend(requests, &on, 0) != pdTRUE) { puts("HXWEB BUSY"); }
}

void debug_web_register(void)
{
    requests = xQueueCreate(2, sizeof(bool));
    if (requests && xTaskCreate(web_task, "web", 5120, NULL, 2, NULL) != pdPASS) {
        vQueueDelete(requests);
        requests = NULL;
    }
    hexcan_ota_observe((hexcan_observer_t){.log=log_line, .sample=sample_line, .web=web_request});
}
#endif
