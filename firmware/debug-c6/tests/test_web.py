"""Run the actual WebSocket gate and snapshot formatter with mock IDF I/O."""
import os
from pathlib import Path
import subprocess
import tempfile

src = (Path(__file__).resolve().parents[1] / "main/debug_web.c").read_text()
stubs = r"""
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include <stdatomic.h>
typedef int esp_err_t;
enum { HTTP_GET=1, ESP_OK=0, ESP_FAIL=-1, HTTPD_WS_TYPE_TEXT=1 };
typedef struct { const char *host, *origin; int method; } httpd_req_t;
typedef struct { uint8_t *payload; size_t len; int type; bool final; } httpd_ws_frame_t;
static atomic_bool active;
static struct { int64_t stamp; char text[144]; } rows[5];
static int sends;
static uint8_t input = '?';
static httpd_ws_frame_t incoming = {.len=1, .type=1, .final=true};
#define portENTER_CRITICAL(x) ((void)0)
#define portEXIT_CRITICAL(x) ((void)0)
static int64_t esp_timer_get_time(void) { return 10000; }
static void hexcan_health_format(char *out, size_t n) { snprintf(out,n,"mem=123"); }
static int httpd_req_get_hdr_value_str(httpd_req_t *req, const char *key, char *buf, size_t n) {
    const char *s = strcmp(key,"Host") ? req->origin : req->host;
    if (!s || strlen(s)>=n) return ESP_FAIL;
    strcpy(buf,s);
    return ESP_OK;
}
static int httpd_ws_recv_frame(httpd_req_t *req, httpd_ws_frame_t *f, size_t n) {
    (void)req;
    if (incoming.len>n) return ESP_FAIL;
    *f->payload=input;
    f->final=incoming.final;
    f->type=incoming.type;
    f->len=incoming.len;
    return ESP_OK;
}
static int httpd_ws_send_frame(httpd_req_t *req, httpd_ws_frame_t *f) {
    (void)req;
    assert(f->len == strlen((char *)f->payload));
    assert(strstr((char *)f->payload,"mem=123\n9 ready\n-1 "));
    ++sends;
    return ESP_OK;
}
"""
cases = r"""
int main(void) {
    httpd_req_t req = {"192.168.4.1","http://192.168.4.1",0};
    assert(allowed(&req)==ESP_FAIL && snapshot(&req)==ESP_FAIL);
    active=true;
    req.origin=NULL;
    assert(allowed(&req)==ESP_FAIL);
    req.origin="http://example.test";
    assert(allowed(&req)==ESP_FAIL);
    req.origin="http://192.168.4.1";
    req.host="example.test";
    assert(allowed(&req)==ESP_FAIL);
    req.host="192.168.4.1";
    assert(allowed(&req)==ESP_OK);
    incoming.final=false;
    assert(snapshot(&req)==ESP_FAIL);
    incoming.final=true;
    incoming.len=2;
    assert(snapshot(&req)==ESP_FAIL);
    incoming.len=1;
    input='!';
    assert(snapshot(&req)==ESP_FAIL);
    input='?';
    rows[0].stamp=1000;
    strcpy(rows[0].text,"ready");
    assert(snapshot(&req)==ESP_OK && sends==1);
    active=false;
    assert(snapshot(&req)==ESP_FAIL && sends==1);
}
"""
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp) / "web.c"
    path.write_text(stubs + src[src.index("static bool header("):src.index("static esp_err_t page(")]
                    + src[src.index("static esp_err_t snapshot("):src.index("static wifi_config_t credentials(")]
                    + cases)
    exe = path.with_suffix(".exe")
    subprocess.run([os.environ.get("CC", "cc"), "-Wall", "-Wextra", "-Werror", path, "-o", exe], check=True)
    subprocess.run([exe], check=True)
