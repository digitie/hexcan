#include "history.h"
#include "hexcan_watchdog.h"
#include <stdatomic.h>
#include "esp_attr.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "nvs_flash.h"
#include <string.h>
#include <stdio.h>
#include <stddef.h>
#include <inttypes.h>

enum { COUNT = 12, MAGIC = 0x48584a31 };
typedef struct { uint32_t boot, ms, kind, value; } event_t;
typedef struct {
    uint32_t magic, boots, release, next;
    event_t events[COUNT];
    uint32_t check;
} journal_t;
static RTC_NOINIT_ATTR journal_t journal;
static atomic_bool ready;
static void record_fault(unsigned code) { hexcan_history_event(HX_FAULT, code); }
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

static uint32_t checksum(const journal_t *j)
{
    const unsigned char *bytes = (const unsigned char *)j;
    uint32_t hash = 2166136261u;
    for (size_t i=0; i<offsetof(journal_t, check); ++i) { hash = (hash ^ bytes[i])*16777619u; }
    return hash;
}

static bool valid(const journal_t *j)
{
    return j->magic == MAGIC && j->next < COUNT && checksum(j) == j->check;
}

void hexcan_history_event(uint32_t kind, uint32_t value)
{
    if (!atomic_load(&ready)) { return; }
    uint32_t ms = (uint32_t)(esp_timer_get_time()/1000);
    portENTER_CRITICAL(&mux);
    journal.events[journal.next] = (event_t){journal.boots,ms,kind,value};
    journal.next = (journal.next+1)%COUNT;
    journal.check = checksum(&journal);
    portEXIT_CRITICAL(&mux);
}

/* Early startup only. No flash calls from the radio, watchdog or CAN paths. */
void hexcan_history_boot(uint32_t release)
{
    esp_reset_reason_t reason = esp_reset_reason();
    bool warm = reason != ESP_RST_POWERON && valid(&journal);
    nvs_handle_t h;
    bool opened = nvs_flash_init()==ESP_OK && nvs_open("hxhist", NVS_READWRITE, &h)==ESP_OK;
    if (!warm) {
        size_t size = sizeof(journal);
        if (!opened || nvs_get_blob(h,"events",&journal,&size)!=ESP_OK || size!=sizeof(journal) || !valid(&journal)) {
            journal = (journal_t){.magic=MAGIC};
        }
    }
    bool incident=false;
    for (unsigned i=0; i<COUNT; ++i) {
        event_t e=journal.events[i];
        if (e.boot==journal.boots && (e.kind==HX_FAULT || e.kind==HX_SLOT || e.kind==HX_ROLLBACK ||
            e.kind==HX_UPDATE_BEGIN)) { incident=true; }
    }
    ++journal.boots;
    journal.release=release;
    atomic_store(&ready,true);
    hexcan_history_event(HX_BOOT,reason);
    bool abnormal = reason==ESP_RST_PANIC || reason==ESP_RST_TASK_WDT ||
                    reason==ESP_RST_INT_WDT || reason==ESP_RST_WDT || reason==ESP_RST_BROWNOUT;
    if (opened) {
        if ((!warm || incident || abnormal || !(journal.boots%16)) &&
            (nvs_set_blob(h,"events",&journal,sizeof(journal))!=ESP_OK || nvs_commit(h)!=ESP_OK)) {
            puts("HXHIST checkpoint failed");
        }
        nvs_close(h);
    } else { puts("HXHIST RTC only"); }
    hexcan_health_observe(record_fault);
}

void hexcan_history_print(void)
{
    portENTER_CRITICAL(&mux);
    journal_t copy=journal;
    portEXIT_CRITICAL(&mux);
    printf("HXHIST boot=%" PRIu32 " release=%" PRIu32 "\n",copy.boots,copy.release);
    for (unsigned i=0; i<COUNT; ++i) {
        event_t e=copy.events[(copy.next+i)%COUNT];
        if (e.kind) { printf("HXEVENT %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 "\n",
                             e.boot,e.ms,e.kind,e.value); }
    }
    puts("HXHIST END");
    fflush(stdout);
}
