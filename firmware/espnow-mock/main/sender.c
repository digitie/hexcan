#include "can_stream.h"
#include "pair_radio.h"
#include "esp_timer.h"
#include "donor_gateway.h"
#include "hexcan_ota.h"
#include "hexcan_watchdog.h"
#include "tpms_bench.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
#include <unistd.h>

/* USB replay only. app_main owns the selection and one schedule per CAN ID. */
static const donor_rule_t wheel_rules[] = {
    {.kind=DONOR_COPY_CLASSIC, .vehicle_id=0x387, .donor_id=0x387, .dlc=6,
     .min_interval_ms=1, .max_source_age_ms=1},
    {.kind=DONOR_COPY_CLASSIC, .vehicle_id=0x386, .donor_id=0x386, .dlc=8,
     .min_interval_ms=1, .max_source_age_ms=1},
};
static donor_schedule_t wheel_schedule[2];
static unsigned wheel_mask;

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c-'0';
    if (c >= 'a' && c <= 'f') return 10+c-'a';
    if (c >= 'A' && c <= 'F') return 10+c-'A';
    return -1;
}

static bool hex_bytes(const char *text, uint8_t *bytes, size_t len)
{
    if (strlen(text) != 2*len) return false;
    for (size_t i=0; i<len; ++i) {
        int hi=hex_digit(text[i*2]), lo=hex_digit(text[i*2+1]);
        if (hi < 0 || lo < 0) return false;
        bytes[i]=(uint8_t)((hi<<4)|lo);
    }
    return true;
}

static void wheel_select(const char *name)
{
    static const char *const modes[] = {"NONE", "PULSE", "SPEED", "BOTH"};
    wheel_mask = 0;
    memset(wheel_schedule, 0, sizeof(wheel_schedule));
    tpms_bench_source(true);
    for (unsigned i=0; i<sizeof(modes)/sizeof(modes[0]); ++i) {
        if (strcmp(name, modes[i]) == 0) {
            wheel_mask = i;
            ESP_LOGI("ingress", "WHEEL MODE %s", modes[i]);
            return;
        }
    }
    ESP_LOGI("ingress", "WHEEL ERROR mode; selected NONE");
}

/* Format: ID, eight hex digits of virtual milliseconds, hex payload. */
static void wheel_frame(const char *args)
{
    unsigned index;
    if (strncmp(args, "387 ", 4) == 0) index = 0;
    else if (strncmp(args, "386 ", 4) == 0) index = 1;
    else {
        ESP_LOGI("ingress", "WHEEL ERROR id");
        return;
    }
    const donor_rule_t *rule = &wheel_rules[index];
    donor_input_t in = {.id=rule->vehicle_id, .dlc=rule->dlc, .vehicle_rx_standard_data=true};
    if (strlen(args) != 13U + 2U*in.dlc || args[12] != ' ' ||
        !hex_bytes(args+13, in.data, in.dlc)) {
        ESP_LOGI("ingress", "WHEEL ERROR payload");
        return;
    }
    for (size_t i=4; i<12; ++i) {
        int digit = hex_digit(args[i]);
        if (digit < 0) {
            ESP_LOGI("ingress", "WHEEL ERROR time");
            return;
        }
        in.sampled_ms = (in.sampled_ms << 4) | (unsigned)digit;
    }
    const donor_gate_t gate = {.tx_enabled=(wheel_mask & (1U<<index)) != 0,
                               .bus_healthy=true, .vehicle_awake=true};
    donor_output_t out;
    if (!donor_gateway_step(rule, &gate, &in, in.sampled_ms, &wheel_schedule[index], &out)) {
        ESP_LOGI("ingress", "WHEEL DROP %03X", (unsigned)in.id);
        return;
    }
    static const char hex[] = "0123456789ABCDEF";
    char payload[17];
    for (unsigned i=0; i<out.dlc; ++i) {
        payload[2*i] = hex[out.data[i] >> 4];
        payload[2*i+1] = hex[out.data[i] & 15];
    }
    payload[2*out.dlc] = 0;
    ESP_LOGI("ingress", "WHEEL OUT %03X %u %s", (unsigned)out.id, (unsigned)out.dlc, payload);
}

static void line_received(const char *line)
{
    if (strncmp(line, "WHEEL", 5) == 0) {
        wheel_select(line[5] == ' ' ? line+6 : "");
        return;
    }
    if (strncmp(line, "WFRAME ", 7) == 0) {
        wheel_frame(line+7);
        return;
    }
    if (strcmp(line, "DONOR") == 0 || strcmp(line, "MOCK") == 0) {
        wheel_mask = 0;
        memset(wheel_schedule, 0, sizeof(wheel_schedule));
        tpms_bench_source(line[0] == 'D');
        ESP_LOGI("ingress", "Source %s",line);
        return;
    }
    size_t len;
    if (strncmp(line, "593 ", 4) == 0) len = 6;
    else if (strncmp(line, "7DE ", 4) == 0) len = 24;
    else return;
    uint8_t bytes[24];
    if (!hex_bytes(line+4, bytes, len)) return;
    (void)tpms_bench_donor_records(bytes,len);
}

/* USB opt-in. No physical CAN driver is linked to the fixture. */
static bool streaming;
static void stream_tick(void)
{
    static int64_t next;
    static uint16_t counter;
    int64_t now = esp_timer_get_time();
    if (!streaming || now < next) { return; }
    next = now + 100000;
    hexcan_gw_frame_t f = {.id=0x5a0, .len=8, .time_us=now,
        .data={0xa0,0x0f,0xff,0x83,65,150,(uint8_t)counter,(uint8_t)(counter>>8)}};
    ++counter;
    hexcan_stream_publish(1, &f);
    f.id++;
    f.port=3;
    hexcan_stream_publish(1, &f);
}

void app_main(void)
{
    hexcan_watchdog_start();
    hexcan_watchdog_subscribe();
    if (hexcan_ota_boot()) {
        hexcan_watchdog_unsubscribe();
        return;
    }
    esp_err_t result = tpms_bench_start(true);
    if (result == ESP_OK && pair_radio_local_role() == PAIR_ROLE_CONTROLLER &&
        !hexcan_ota_display_start()) { result = ESP_ERR_NO_MEM; }
    hexcan_ota_health(result == ESP_OK);
    if (result != ESP_OK) {
        ESP_LOGE("ingress","Radio initialization failed: %s",esp_err_to_name(result));
        if (result == ESP_ERR_NO_MEM) { hexcan_watchdog_wait_for_reset(); }
        hexcan_watchdog_unsubscribe();
        return;
    }
    ESP_LOGI("ingress","USB ready; source DONOR");
    char line[64];
    size_t used=0;
    for (;;) {
        char buf[64];
        ssize_t count=read(STDIN_FILENO,buf,sizeof(buf));
        for (ssize_t i=0; i<count; ++i) {
            if (buf[i]=='\n') {
                if (used < sizeof(line)) {
                    if (used && line[used-1]=='\r') --used;
                    line[used]=0;
                    if (!strcmp(line,"INFO")) { hexcan_ota_info(); }
                    else if (!strcmp(line, "BENCH ON") || !strcmp(line, "BENCH OFF")) {
                        streaming = !strcmp(line, "BENCH ON");
                        hexcan_stream_generation(streaming ? 1 : 0);
                        ESP_LOGI("fixture", "stream=%d", streaming);
                    } else { line_received(line); }
                } else {
                    wheel_mask=0;
                    ESP_LOGI("ingress","WHEEL ERROR invalid line; selected NONE");
                }
                used=0;
            } else if (buf[i]=='\0') {
                used=sizeof(line);
            } else if (used < sizeof(line)) {
                line[used++]=buf[i];
            }
        }
        /* The default USB Serial/JTAG VFS polls the FIFO and returns when no host is present. */
        stream_tick();
        hexcan_watchdog_feed();
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
