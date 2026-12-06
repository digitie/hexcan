#include "hexcan_ota.h"
#include "tpms_bench.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
#include <unistd.h>

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c-'0';
    if (c >= 'a' && c <= 'f') return 10+c-'a';
    if (c >= 'A' && c <= 'F') return 10+c-'A';
    return -1;
}

static void line_received(const char *line)
{
    if (strcmp(line, "DONOR") == 0 || strcmp(line, "MOCK") == 0) {
        tpms_bench_source(line[0] == 'D');
        ESP_LOGI("ingress", "Source %s",line);
        return;
    }
    size_t len;
    if (strncmp(line, "593 ", 4) == 0) len = 6;
    else if (strncmp(line, "7DE ", 4) == 0) len = 24;
    else return;
    if (strlen(line+4) != 2*len) return;
    uint8_t bytes[24];
    for (size_t i=0; i<len; ++i) {
        int hi=hex_digit(line[4+i*2]), lo=hex_digit(line[5+i*2]);
        if (hi < 0 || lo < 0) return;
        bytes[i]=(uint8_t)((hi<<4)|lo);
    }
    (void)tpms_bench_donor_records(bytes,len);
}

void app_main(void)
{
    if (hexcan_ota_boot()) return;
    esp_err_t result = tpms_bench_start(true);
    hexcan_ota_health(result == ESP_OK);
    if (result != ESP_OK) {
        ESP_LOGE("ingress","Radio initialization failed: %s",esp_err_to_name(result));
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
                if (used < sizeof(line)) { line[used]=0; line_received(line); }
                used=0;
            } else if (buf[i]!='\r' && used < sizeof(line)) {
                line[used++]=buf[i];
            }
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
