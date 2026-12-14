#include "history.h"
#include "hexcan_ota.h"
#include "hexcan_watchdog.h"
#include "profile.h"
#include "pair_radio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

typedef struct { char line[97]; } diag_line_t;
static QueueHandle_t messages;
static atomic_uint dropped;

void hexcan_diag_info(const char *tag, const char *format, ...)
{
    char message[256];
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    ESP_LOGI(tag, "%s", message);
    if (!strcmp(tag,"park")) { hexcan_history_event(HX_POWER, !strncmp(message,"READY_RO",8)); }
    if (!strcmp(tag,"stm")) {
        unsigned code;
        const char *err = strstr(message," err=");
        static uint32_t seen[2];
        unsigned i = message[0]=='B';
        if (err && sscanf(err," err=%u",&code)==1 && seen[i]!=code) {
            seen[i]=code;
            hexcan_history_event(HX_SLOT, (i<<16) | code);
        }
    }
    if (messages != NULL) {
        diag_line_t line;
        snprintf(line.line, sizeof(line.line), "%.12s: %.82s", tag, message);
        if (xQueueSend(messages, &line, 0) != pdTRUE) { atomic_fetch_add(&dropped, 1); }
    }
}

static void log_worker(void *unused)
{
    (void)unused;
    int64_t next = 0;
    hexcan_watchdog_subscribe();
    for (;;) {
        diag_line_t message;
        if (xQueueReceive(messages, &message, pdMS_TO_TICKS(250)) == pdTRUE) {
            if (!pair_radio_log_text(message.line)) { atomic_fetch_add(&dropped, 1); }
        }
        int64_t now = esp_timer_get_time();
        if (now >= next) {
            (void)pair_radio_log_send(PAIR_LOG_HEARTBEAT, CONFIG_HEXCAN_OTA_SEQUENCE);
            vTaskDelay(pdMS_TO_TICKS(130) + 1);
            char health[83];
            hexcan_health_format(health, sizeof(health));
            (void)pair_radio_log_text(health);
            unsigned lost = atomic_exchange(&dropped, 0);
            if (lost) {
                char report[64];
                snprintf(report, sizeof(report), "diagnostic queue dropped %u lines", lost);
                vTaskDelay(pdMS_TO_TICKS(130) + 1);
                if (!pair_radio_log_text(report)) { atomic_fetch_add(&dropped, lost); }
            }
            next = now + 5000000;
        }
        hexcan_watchdog_feed();
    }
}

bool hexcan_diag_start(void)
{
    messages = xQueueCreate(8, sizeof(diag_line_t));
    if (!messages) { return false; }
    if (xTaskCreate(log_worker, "ota-diag", 4096, NULL, 3, NULL) != pdPASS) {
        vQueueDelete(messages);
        messages = NULL;
        return false;
    }
    hexcan_diag_info("ota", "service ready release %d", CONFIG_HEXCAN_OTA_SEQUENCE);
    return true;
}
