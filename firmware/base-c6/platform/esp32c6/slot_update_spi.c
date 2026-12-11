#include "stm_program.h"
#include "slot_maintenance.h"
#include "slot_spi_bus.h"
#include "hexcan_spi_mailbox.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_task_wdt.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hexcan_watchdog.h"
#include "psa/crypto.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    slot_maintenance_t lease;
    canview_uart_stream_t parser;
    uint32_t sequence;
    int64_t command_deadline;
    bool watched, restarted, selected;
} updater_t;
static portMUX_TYPE lock=portMUX_INITIALIZER_UNLOCKED;
static struct { slot_update_status_t status; uint8_t uid[12]; bool cancel; } jobs[2];
/* Accessed only with the selected SPI slot exclusively borrowed. These are value
 * copies, never readers or pointers into a released staging flash mapping. */
static hexcan_stm_install_t failed_boot[2];
static int index_of(char slot) { return slot=='A' ? 0 : slot=='B' ? 1 : -1; }

const char *slot_update_phase_name(slot_update_phase_t phase)
{
    static const char *const names[]={"IDLE","PROBE","ROM","ERASE","WRITE","VERIFY","BOOT","RUNNING","FAILED","HELD"};
    return (unsigned)phase<sizeof(names)/sizeof(names[0]) ? names[phase] : "UNKNOWN";
}
bool slot_update_status(char slot,slot_update_status_t *out)
{
    int i=index_of(slot);
    if (i<0 || !out) { return false; }
    portENTER_CRITICAL(&lock);
    *out=jobs[i].status;
    portEXIT_CRITICAL(&lock);
    return true;
}
bool slot_update_cancel(char slot,const uint8_t uid[12])
{
    int i=index_of(slot);
    if (i<0 || !uid) { return false; }
    portENTER_CRITICAL(&lock);
    bool ok=jobs[i].status.active && jobs[i].status.phase<SLOT_UPDATE_BOOT && !memcmp(jobs[i].uid,uid,12);
    if (ok) { jobs[i].cancel=true; }
    portEXIT_CRITICAL(&lock);
    return ok;
}
static void progress(void *ctx,slot_update_phase_t phase,uint32_t bytes)
{
    updater_t *u=ctx;
    int i=index_of(u->lease.slot);
    portENTER_CRITICAL(&lock);
    bool changed=phase!=jobs[i].status.phase;
    jobs[i].status.phase=phase;
    jobs[i].status.bytes=bytes;
    portEXIT_CRITICAL(&lock);
    if (changed) { hexcan_diag_info("stm-rom","%c %s",u->lease.slot,slot_update_phase_name(phase)); }
}
static bool usable(updater_t *u)
{
    if (u->watched) { hexcan_watchdog_feed(); }
    int i=index_of(u->lease.slot);
    portENTER_CRITICAL(&lock);
    bool cancelled=jobs[i].cancel;
    portEXIT_CRITICAL(&lock);
    return !cancelled && slot_maintenance_active(&u->lease);
}
static bool select_rom(void *ctx,bool active)
{
    updater_t *u=ctx;
    if (active && (!usable(u) || u->selected)) { return false; }
    if (!active && !u->selected) { return true; }
    bool ok=slot_spi_rom_select(u->lease.slot,active);
    u->selected=active && ok;
    if (u->selected) { u->command_deadline=esp_timer_get_time()+80000; }
    if (!active) {
        /* Give the sibling a complete POLL, snapshot, request and result service
         * window between commands, including long sequences of page erases. */
        vTaskDelay(pdMS_TO_TICKS(6)+1);
    }
    return ok;
}
static bool exchange_rom(void *ctx,const uint8_t *tx,uint8_t *rx,size_t n)
{
    updater_t *u=ctx;
    if (!u->selected || n>258 || !usable(u) || esp_timer_get_time()>=u->command_deadline) { return false; }
    for (size_t i=0;i<n;++i) {
        if (esp_timer_get_time()>=u->command_deadline || !slot_spi_rom_byte(u->lease.slot,tx?tx[i]:0,rx?rx+i:NULL)) { return false; }
    }
    return true;
}
static uint32_t now_ms(void *ctx)
{
    (void)ctx;
    return (uint32_t)(esp_timer_get_time()/1000);
}
static bool wait_ms(void *ctx,uint32_t ms)
{
    updater_t *u=ctx;
    TickType_t ticks=pdMS_TO_TICKS(ms)+1;
    int64_t maximum_us=(int64_t)ticks*portTICK_PERIOD_MS*1000;
    if (!usable(u) || esp_timer_get_time()+maximum_us>=u->command_deadline) { return false; }
    vTaskDelay(ticks);
    return usable(u) && esp_timer_get_time()<u->command_deadline;
}
static stm_rom_link_t rom_link(updater_t *u)
{
    return (stm_rom_link_t){.ctx=u,.select=select_rom,.exchange=exchange_rom,.now_ms=now_ms,.wait_ms=wait_ms};
}

static bool app_info(void *ctx,hexcan_stm_info_t *out,uint32_t timeout)
{
    updater_t *u=ctx;
    int64_t end=esp_timer_get_time()+(int64_t)timeout*1000;
    int64_t next_request=0;
    while (esp_timer_get_time()<end && usable(u)) {
        uint8_t packet[HEXCAN_STM_INFO_PACKET],rx[HEXCAN_STM_INFO_PACKET];
        size_t n=0,got=0;
        int64_t now=esp_timer_get_time();
        if (now>=next_request) {
            if (!++u->sequence) { ++u->sequence; }
            n=hexcan_stm_info_request(u->sequence,packet);
            if (!n) { return false; }
        }
        slot_spi_result_t result=slot_spi_frame(u->lease.slot,n?packet:NULL,n,rx,sizeof(rx),&got);
        if (result==SLOT_SPI_ERROR) { return false; }
        if (result==SLOT_SPI_DONE && n) { next_request=now+90000; }
        if (!n && got) {
            (void)canview_uart_stream_reset(&u->parser);
            for (size_t j=0;j<got;++j) {
                canview_wire_view_t view;
                if (canview_uart_stream_feed(&u->parser,rx[j],&view)==CANVIEW_OK &&
                    hexcan_stm_info_accept(&view,u->sequence,out)) { return true; }
            }
        }
        vTaskDelay(1);
    }
    return false;
}
static updater_t *acquire(char slot)
{
    updater_t *u=calloc(1,sizeof(*u));
    if (!u || !slot_maintenance_acquire(slot,&u->lease)) { free(u); return NULL; }
    u->watched=esp_task_wdt_status(NULL)==ESP_OK;
    u->sequence=esp_random();
    return u;
}
static void release(updater_t *u)
{
    (void)select_rom(u,false);
    slot_maintenance_release(&u->lease,u->restarted);
    free(u);
}
bool slot_update_probe(char slot,hexcan_stm_info_t *out)
{
    if (!out) { return false; }
    updater_t *u=acquire(slot);
    if (!u) { return false; }
    bool ok=!u->lease.was_held && app_info(u,out,250);
    release(u);
    return ok;
}

static bool set_mode(void *ctx,bool rom,bool hold)
{
    updater_t *u=ctx;
    if (!select_rom(u,false) || !slot_maintenance_reset(&u->lease,true)) { return false; }
    u->restarted=true;
    if (!slot_maintenance_boot0(&u->lease,rom)) { return false; }
    vTaskDelay(pdMS_TO_TICKS(25)+1);
    if (hold) { return true; }
    if (!slot_maintenance_reset(&u->lease,false)) { return false; }
    vTaskDelay(pdMS_TO_TICKS(100)+1);
    return true;
}
static stm_digest_t digest(void *ctx,const hexcan_stm_install_t *img,bool flash)
{
    updater_t *u=ctx;
    stm_rom_link_t wire=rom_link(u);
    psa_hash_operation_t hash=PSA_HASH_OPERATION_INIT;
    bool ok=psa_crypto_init()==PSA_SUCCESS && psa_hash_setup(&hash,PSA_ALG_SHA_256)==PSA_SUCCESS;
    uint8_t block[256],value[32];
    size_t wrote=0;
    for (uint32_t off=0;ok && off<img->length;) {
        size_t n=img->length-off;
        if (n>sizeof(block)) { n=sizeof(block); }
        ok=usable(u) && (flash ? stm_rom_read(&wire,STM_ROM_BASE+off,block,n) :
                               stm_program_source(img,off,block,n)) &&
           psa_hash_update(&hash,block,n)==PSA_SUCCESS;
        off+=(uint32_t)n;
    }
    ok=ok && psa_hash_finish(&hash,value,sizeof(value),&wrote)==PSA_SUCCESS && wrote==sizeof(value);
    (void)psa_hash_abort(&hash);
    return !ok ? STM_DIGEST_ERROR : !memcmp(value,img->sha256,32) ? STM_DIGEST_MATCH : STM_DIGEST_MISMATCH;
}
static void remember_failed_boot(void *ctx,const hexcan_stm_install_t *img)
{
    updater_t *u=ctx;
    hexcan_stm_install_t *f=&failed_boot[index_of(u->lease.slot)];
    *f=(hexcan_stm_install_t){.slot=img->slot,.length=img->length,.sequence=img->sequence};
    memcpy(f->uid,img->uid,sizeof(f->uid));
    memcpy(f->sha256,img->sha256,sizeof(f->sha256));
}
bool slot_update_install(const hexcan_stm_install_t *img)
{
    if (!img || !slot_maintenance_has_boot0(img->slot)) {
        if (img) { hexcan_diag_info("stm-rom","%c BOOT0_UNASSIGNED",img->slot); }
        return false;
    }
    updater_t *u=acquire(img->slot);
    if (!u) { return false; }
    int i=index_of(img->slot);
    portENTER_CRITICAL(&lock);
    jobs[i].status=(slot_update_status_t){.phase=SLOT_UPDATE_PROBE,.length=img->length,.active=true};
    memcpy(jobs[i].uid,img->uid,12);
    jobs[i].cancel=false;
    portEXIT_CRITICAL(&lock);
    stm_program_io_t io={.wire=rom_link(u),.hash=digest,.mode=set_mode,.info=app_info,
                         .progress=progress,.initially_held=u->lease.was_held,.failed_boot=&failed_boot[i],
                         .remember_failed_boot=remember_failed_boot};
    slot_update_phase_t result=stm_program(img,&io);
    if (result==SLOT_UPDATE_HELD) {
        /* Try both slot-control writes even if the preceding operation failed. */
        bool reset = slot_maintenance_reset(&u->lease,true);
        bool boot = slot_maintenance_boot0(&u->lease,false);
        if (!reset || !boot) {
            hexcan_diag_info("stm-rom", "%c physical hold unconfirmed; use Base EN reset", img->slot);
        }
        slot_maintenance_quarantine(&u->lease,true);
    } else if (result==SLOT_UPDATE_RUNNING) {
        memset(&failed_boot[i],0,sizeof(failed_boot[i]));
        slot_maintenance_quarantine(&u->lease,false);
    }
    portENTER_CRITICAL(&lock);
    jobs[i].status.phase=result;
    jobs[i].status.active=false;
    jobs[i].cancel=false;
    portEXIT_CRITICAL(&lock);
    hexcan_diag_info("stm-rom","%c %s",img->slot,slot_update_phase_name(result));
    release(u);
    return result==SLOT_UPDATE_RUNNING;
}
