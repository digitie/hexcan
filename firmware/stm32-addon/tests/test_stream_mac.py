"""Compile the actual stream send path with deterministic MAC completion callbacks."""
from pathlib import Path
import os
import subprocess
import tempfile

source = (Path(__file__).resolve().parents[2] / "components/hexcan_pair/pair_radio.c").read_text()
methods = source[source.index("static void sent("):source.index("bool hexcan_stream_send(")]
model = r"""
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdatomic.h>
#include <string.h>
typedef struct { uint8_t *des_addr; } esp_now_send_info_t;
typedef int esp_now_send_status_t;
typedef unsigned TickType_t;
enum { ESP_NOW_SEND_SUCCESS=0, ESP_OK=0, pdTRUE=1, TAG_BYTES=16 };
#define pdMS_TO_TICKS(x) (x)
static int debugger=-1, lock=1, ready=1, *tx_ready=&ready, *tx_lock=&lock;
static atomic_uint debug_failed_ms,tx_ack,last_priority_ms;
static atomic_bool tx_delivered;
static uint8_t local[6];
static struct { uint8_t mac[6]; } peers[1];
static int64_t now=800000;
static int64_t esp_timer_get_time(void) { return now; }
static void priority_traffic(void) { last_priority_ms=800; }
static unsigned delayed;
static int xSemaphoreTake(int *s, unsigned wait)
{
    if (s==tx_ready && delayed) {
        if (wait<delayed) return 0;
        now+=delayed*1000;
        delayed=0;
        tx_delivered=true;
        *s=1;
    }
    int old=*s; *s=0; return old;
}
static void xSemaphoreGive(int *s) { assert(!*s); *s=1; }
#define frame_tag(i,m,d,n,t) ((void)(m), true)
static int esp_now_send(uint8_t *, const uint8_t *, size_t);
"""
test = r"""
static const char *events;
static int esp_now_send(uint8_t *mac, const uint8_t *data, size_t size)
{
    assert(!ready && !lock && *events);
    (void)mac; (void)size;
    char e=*events++;
    if (e=='E') return -1;
    if (e=='T') return 0;
    if (e=='L') { delayed=30; return 0; }
    if (e=='B') now+=80000;
    if (e=='P') priority_traffic();
    if (e=='D') assert(!memcmp(data,"HXC1",4));
    if (e=='A') assert(!memcmp(data,"HXA1",4));
    sent(NULL,e=='F' || e=='P');
    return 0;
}
static void run(const char *script, bool ok)
{
    events=script;
    last_priority_ms=0;
    now=800000;
    assert(send_to(0,(const uint8_t*)"HXC1",4,0)==ok);
    assert(!*events && lock);
}
int main(void)
{
    run("DA",true);
    run("FDFA",true);
    run("LL",true);
    run("B",false);
    run("FFF",false);
    run("DFFF",false);
    run("P",false);
    run("E",false);
    run("DT",false);
    assert(!ready);
    run("",false);
    sent(NULL,0);
    run("DA",true);
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "mac"
    subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
                    "-x", "c", "-", "-o", exe], input=model+methods+test, text=True, check=True)
    subprocess.run([exe], check=True)
