"""Run the production viewer and display watchdog paths against a virtual LVGL clock."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest


VIEWER = Path(__file__).resolve().parents[1]
COMPONENTS = VIEWER.parent / "components"
STUBS = {
    "esp_log.h": "#define ESP_LOGE(...) ((void)0)\n#define ESP_LOGI(...) ((void)0)",
    "sdkconfig.h": "#define CONFIG_HEXCAN_PLACARD_FRONT_TENTH_PSI 360\n"
                   "#define CONFIG_HEXCAN_PLACARD_REAR_TENTH_PSI 350",
    "freertos/FreeRTOS.h": "#include <stdint.h>\ntypedef uint32_t TickType_t;\n#define pdMS_TO_TICKS(n) (n)",
    "freertos/task.h": "TickType_t xTaskGetTickCount(void);\nvoid vTaskDelay(TickType_t ticks);",
    "lvgl.h": "typedef struct lv_timer_t lv_timer_t;\n"
              "lv_timer_t *lv_timer_create(void (*fn)(lv_timer_t *), unsigned period, void *arg);",
    "bsp/esp-bsp.h": "#include <stddef.h>\n#include <stdbool.h>\n#define ESP_OK 0\n"
                     "void *bsp_display_start(void);\nbool bsp_display_lock(unsigned timeout);\n"
                     "void bsp_display_unlock(void);\nint bsp_display_backlight_on(void);",
}

HARNESS = r"""
#include <assert.h>
#include <setjmp.h>
#include "display.h"
#include "mock_input.h"
#include "hexcan_ota.h"
#include "hexcan_watchdog.h"
#include "bsp/esp-bsp.h"
#include "freertos/FreeRTOS.h"
#include "lvgl.h"

enum { SERVICE, PANEL_FAIL, BOOT_STALL, RADIO_UNBOUND, RADIO_OOM, SERVICE_FAIL,
       NO_PEER, LVGL_STALL, BUSY_PANEL, RECOVER_PANEL, TRIAL_FAIL, CASES };
static int mode, subscribed, health, iterations, feeds, updates, first_feed;
static uint32_t ticks;
static jmp_buf finish;
static void (*dispatch)(lv_timer_t *);
void app_main(void);
void hexcan_watchdog_start(void) { assert(!subscribed); }
void hexcan_watchdog_subscribe(void) { assert(!subscribed); subscribed=1; }
void hexcan_watchdog_unsubscribe(void) { assert(subscribed); subscribed=0; }
void hexcan_watchdog_feed(void) {
    assert(subscribed);
    if (!feeds++) first_feed=iterations;
}
_Noreturn void hexcan_watchdog_wait_for_reset(void) {
    assert(subscribed && health==-1);
    longjmp(finish,2);
}
bool hexcan_ota_boot(void) { assert(subscribed); return mode==SERVICE; }
bool hexcan_ota_display_start(void) { return mode!=SERVICE_FAIL; }
void hexcan_ota_health(bool good) {
    health=good ? 1 : -1;
    if (good) assert(dispatch && ticks>=500);
    if (!good && mode==TRIAL_FAIL) longjmp(finish,3);
}
void hexcan_diag_info(const char *tag,const char *fmt,...) { (void)tag; (void)fmt; }

void *bsp_display_start(void) { return mode==PANEL_FAIL ? NULL : &ticks; }
bool bsp_display_lock(unsigned timeout) {
    if (timeout==1000) return true;
    assert(timeout==100);
    return mode!=BUSY_PANEL && (mode!=RECOVER_PANEL || iterations>=40);
}
void bsp_display_unlock(void) {}
int bsp_display_backlight_on(void) { return ESP_OK; }
void tpms_screen_create(void) {}
void tpms_screen_update(const tpms_snapshot_t *s) { assert(s); ++updates; }
struct lv_timer_t { int unused; };
static struct lv_timer_t timer;
lv_timer_t *lv_timer_create(void (*fn)(lv_timer_t *), unsigned period, void *arg) {
    assert(period==500 && !arg);
    dispatch=fn;
    return &timer;
}
TickType_t xTaskGetTickCount(void) { return ticks; }
void vTaskDelay(TickType_t ms) {
    ticks+=ms;
    if (dispatch && ticks%500==0 && mode!=BOOT_STALL && mode!=TRIAL_FAIL &&
        !(mode==LVGL_STALL && iterations)) dispatch(&timer);
}
mock_input_status_t mock_input_start(void) {
    if (mode==RADIO_UNBOUND) return MOCK_INPUT_UNAVAILABLE;
    return mode==RADIO_OOM ? MOCK_INPUT_NO_MEMORY : MOCK_INPUT_READY;
}
int64_t mock_input_now_ms(void) { return ticks; }
bool mock_input_next(mock_input_event_t *event) {
    if (++iterations==100) longjmp(finish,1);
    vTaskDelay(50);
    if ((mode==BUSY_PANEL || mode==RECOVER_PANEL) && iterations==1) {
        *event=(mock_input_event_t){.received_ms=ticks,.snapshot={.quality=TPMS_VERIFIED}};
        return true;
    }
    return false;
}
int main(void) {
    for (mode=0;mode<CASES;++mode) {
        (void)display_take_progress(); /* Each scenario starts with the latch cleared as at reset. */
        ticks=0; dispatch=NULL;
        subscribed=health=iterations=feeds=updates=first_feed=0;
        int stopped=setjmp(finish);
        if (!stopped) app_main();
        if (mode==SERVICE || mode==RADIO_UNBOUND) {
            assert(!stopped && !subscribed && !feeds);
            assert(health==(mode==SERVICE ? 0 : -1));
        } else if (mode==TRIAL_FAIL) {
            assert(stopped==3 && ticks==2000 && health==-1);
        } else if (mode==PANEL_FAIL || mode==BOOT_STALL || mode==RADIO_OOM || mode==SERVICE_FAIL) {
            assert(stopped==2 && subscribed && !feeds);
            if (mode==BOOT_STALL) assert(ticks==2000);
        } else {
            assert(stopped==1 && subscribed && health==1);
            if (mode==NO_PEER) assert(feeds && !updates);
            if (mode==LVGL_STALL || mode==BUSY_PANEL) assert(!feeds);
            if (mode==RECOVER_PANEL) assert(feeds && updates && first_feed>=40);
        }
    }
}
"""


class ViewerWatchdogTest(unittest.TestCase):
    def test_startup_and_progress(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            for name, content in STUBS.items():
                path = tmp / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(content + "\n", encoding="utf-8")
            harness = tmp / "harness.c"
            harness.write_text(HARNESS, encoding="utf-8")
            exe = tmp / ("viewer-test.exe" if os.name == "nt" else "viewer-test")
            includes = [tmp, VIEWER/"interface", VIEWER/"module", VIEWER/"ui",
                        COMPONENTS/"hexcan_ota/include", COMPONENTS/"hexcan_watchdog/include"]
            sources = [harness, VIEWER/"app/viewer.c", VIEWER/"bsp/display.c", VIEWER/"module/tpms.c"]
            subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
                            *(f"-I{x}" for x in includes), *sources, "-o", exe], check=True)
            subprocess.run([exe], check=True)


if __name__ == "__main__":
    unittest.main()
