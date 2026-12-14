#include "history.h"
#include "profile.h"
#include "hexcan_ota.h"
#include "hexcan_watchdog.h"
#include "envelope.h"
#include "pair_radio.h"
#include "can_stream.h"
#include "hexcan_observer.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* HXU1 is a maintenance protocol inside the commissioned encrypted unicast
 * link. The existing pair adapter authenticates each complete datagram. */
#define HX_DATA 192U
#define HX_RETRY_US 250000
#define HX_IDLE_US 15000000
#define HX_MAX_FILE (4U * 1024U * 1024U + CANVIEW_OTA_ENVELOPE_IMAGE_ALIGNMENT)
enum { HX_OFFER = 1, HX_READ, HX_DATA_REPLY, HX_RESULT, HX_CLOSE };
typedef struct {
    char magic[4];
    uint32_t kind;
    uint64_t source, challenge;
    uint32_t offset, count;
} hx_header_t;
_Static_assert(sizeof(hx_header_t) == 32 && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "HXU1 layout");
typedef struct { hx_header_t h; uint8_t bytes[HX_DATA]; } hx_packet_t;
typedef struct { uint64_t source, challenge; } hx_session_t;

static uint64_t nonce(void)
{
    uint64_t value;
    do { esp_fill_random(&value, sizeof(value)); } while (value == 0);
    return value;
}

static bool send_packet(hx_session_t session, uint32_t kind, uint32_t offset,
                        uint32_t count, const uint8_t *bytes)
{
    hx_packet_t p = {.h = {.magic = {'H','X','U','1'}, .kind = kind,
                           .source = session.source, .challenge = session.challenge,
                           .offset = offset, .count = count}};
    if (bytes && count > HX_DATA) { return false; }
    if (bytes) { memcpy(p.bytes, bytes, count); }
    return pair_radio_send((const uint8_t *)&p, sizeof(p.h) + (bytes ? count : 0));
}

static bool receive_packet(hx_packet_t *p)
{
    pair_frame_t f;
    hexcan_watchdog_feed();
    if (!pair_radio_next_update(&f) || f.length < sizeof(p->h) ||
        f.length > sizeof(*p) || memcmp(f.bytes, "HXU1", 4)) { return false; }
    memcpy(p, f.bytes, f.length);
    size_t body = f.length - sizeof(p->h);
    return p->h.source && (p->h.kind == HX_DATA_REPLY ? body && body == p->h.count : body == 0);
}

static int radio_read(void *ctx, uint32_t offset, uint8_t *data, size_t size)
{
    const hx_session_t session = *(hx_session_t *)ctx;
    uint32_t count = size > HX_DATA ? HX_DATA : (uint32_t)size;
    int64_t deadline = esp_timer_get_time() + HX_IDLE_US, retry = 0;
    while (esp_timer_get_time() < deadline) {
        int64_t now = esp_timer_get_time();
        if (now >= retry) {
            (void)send_packet(session, HX_READ, offset, count, NULL);
            retry = now + HX_RETRY_US;
        }
        hx_packet_t p;
        if (receive_packet(&p) && p.h.kind == HX_DATA_REPLY && p.h.source == session.source &&
            p.h.challenge == session.challenge && p.h.offset == offset && p.h.count == count) {
            memcpy(data, p.bytes, count);
            return (int)count;
        }
    }
    return -1;
}

/* Reserved offset outside the OTA image space. Direction policy is unchanged. */
#define AP_OFFSET UINT32_C(0x41504f54)
enum { AP_KEY=20 };

static void hybrid_target(uint64_t source)
{
    pair_role_t role=pair_radio_local_role();
    if (role!=PAIR_ROLE_DISPLAY && role!=PAIR_ROLE_CONTROLLER) { return; }
    hx_session_t session={source,nonce()};
    int64_t end=esp_timer_get_time()+2000000, retry=0;
    while (esp_timer_get_time()<end) {
        if (esp_timer_get_time()>=retry) {
            (void)send_packet(session,HX_READ,AP_OFFSET,AP_KEY,NULL);
            retry=esp_timer_get_time()+HX_RETRY_US;
        }
        hx_packet_t p;
        if (receive_packet(&p) && p.h.kind==HX_DATA_REPLY && p.h.source==source &&
            p.h.challenge==session.challenge && p.h.offset==AP_OFFSET && p.h.count==AP_KEY) {
            bool opened=hexcan_hybrid_open(p.bytes,role==PAIR_ROLE_DISPLAY);
            for (unsigned i=0;i<3;++i) {
                (void)send_packet(session,HX_RESULT,AP_OFFSET,opened,NULL);
                vTaskDelay(pdMS_TO_TICKS(20));
            }
            return;
        }
    }
}

static bool hybrid_debug(pair_role_t target)
{
    if (!pair_radio_select_update(target)) { return false; }
    uint8_t key[AP_KEY+1]={0};
    for (unsigned i=0;i<AP_KEY;++i) { key[i]="ABCDEFGHJKLMNPQRSTUVWXYZ23456789"[esp_random()&31]; }
    hx_session_t session={nonce(),0};
    int64_t end=esp_timer_get_time()+5000000, retry=0;
    while (esp_timer_get_time()<end) {
        if (!session.challenge && esp_timer_get_time()>=retry) {
            (void)send_packet(session,HX_OFFER,AP_OFFSET,AP_KEY,NULL);
            retry=esp_timer_get_time()+HX_RETRY_US;
        }
        hx_packet_t p;
        if (!receive_packet(&p) || p.h.source!=session.source || !p.h.challenge ||
            p.h.offset!=AP_OFFSET || (session.challenge && session.challenge!=p.h.challenge)) { continue; }
        if (p.h.kind==HX_READ && p.h.count==AP_KEY) {
            session.challenge=p.h.challenge;
            (void)send_packet(session,HX_DATA_REPLY,AP_OFFSET,AP_KEY,key);
        } else if (session.challenge && p.h.kind==HX_RESULT && p.h.count==1) {
            printf("HXWIFIOTA ssid=HexCAN-%s password=%s ttl=120 url=http://192.168.4.1/\n",
                   target==PAIR_ROLE_DISPLAY ? "Display":"Controller",(char *)key);
            return true;
        }
    }
    return false;
}

static void receive_worker(void *temporary)
{
    hexcan_watchdog_subscribe();
    printf("HXREADY RX\n");
    int64_t idle_limit = esp_timer_get_time() + 600000000;
    for (;;) {
        if (temporary && esp_timer_get_time() >= idle_limit) { esp_restart(); }
        hx_packet_t p;
        hexcan_hybrid_tick();
        if (!receive_packet(&p) || p.h.kind!=HX_OFFER || p.h.challenge || !p.h.count ||
            p.h.count>HX_MAX_FILE || hexcan_hybrid_active()) { continue; }
        if (!temporary && p.h.offset==AP_OFFSET && p.h.count==AP_KEY) {
            hybrid_target(p.h.source);
            continue;
        }
        if (p.h.offset) { continue; }
        hx_session_t session = {p.h.source, nonce()};
        uint32_t length = p.h.count;
        hexcan_diag_info("ota", "signed update offered (%" PRIu32 " bytes)", length);
        bool stm_allowed = !temporary && pair_radio_local_role() == PAIR_ROLE_CONTROLLER;
        hexcan_update_result_t result = hexcan_ota_receive(length, radio_read, &session, stm_allowed);
        hexcan_diag_info("ota", "update %s", result == HEXCAN_UPDATE_STM_APPLIED ? "Add-on confirmed" :
                         result == HEXCAN_UPDATE_C6_STAGED ? "C6 staged" : "rejected");
        idle_limit = esp_timer_get_time() + 600000000;
        int64_t deadline = esp_timer_get_time() + 3000000, retry = 0;
        while (esp_timer_get_time() < deadline) {
            int64_t now = esp_timer_get_time();
            if (now >= retry) {
                (void)send_packet(session, HX_RESULT, length, (uint32_t)result, NULL);
                retry = now + HX_RETRY_US;
            }
            if (receive_packet(&p) && p.h.kind == HX_CLOSE && p.h.source == session.source &&
                p.h.challenge == session.challenge) { break; }
        }
        if (result == HEXCAN_UPDATE_C6_STAGED) { esp_restart(); }
    }
}

static void wired_console(void *unused);
static void stream_console(void *unused);
static hexcan_observer_t observer;

void hexcan_ota_observe(hexcan_observer_t callbacks)
{
    observer = callbacks;
}

static void print_sample(void)
{
    hexcan_sample_t sample;
    if (!hexcan_stream_next(&sample)) { return; }
    if (observer.sample) { observer.sample(&sample); }
    const hexcan_gw_frame_t *frame = &sample.frame;
    char hex[129] = "-";
    if (frame->len && !(frame->flags & HEXCAN_GW_RTR)) {
        static const char digits[] = "0123456789abcdef";
        for (unsigned i = 0; i < frame->len; ++i) {
            hex[i * 2] = digits[frame->data[i] >> 4];
            hex[i * 2 + 1] = digits[frame->data[i] & 15];
        }
        hex[2 * frame->len] = 0;
    }
    printf("HXCAN %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu64 " %u %02x %08" PRIx32 " %u %s %" PRIu32 "\n",
           sample.generation, sample.sequence, sample.dropped, frame->time_us,
           (unsigned)frame->port, (unsigned)frame->flags, frame->id, (unsigned)frame->len, hex, sample.local_dropped);
}

static void (*local_command)(const char *);

bool hexcan_ota_display_start(void)
{
    if (pair_radio_local_role() == PAIR_ROLE_DISPLAY &&
        xTaskCreate(stream_console, "can-console", 4096, NULL, 2, NULL) != pdPASS) { return false; }
    if (!hexcan_ota_trust_ready()) { return true; } /* unsigned UI development build */
    return hexcan_diag_start() &&
           xTaskCreate(receive_worker, "ota-receive", 16384, NULL, 4, NULL) == pdPASS;
}

bool hexcan_ota_receiver_start(void)
{
    return hexcan_ota_receiver_start_with_console(NULL);
}

bool hexcan_ota_receiver_start_with_console(void (*command)(const char *))
{
    bool trusted = hexcan_ota_trust_ready();
    if (!trusted && !command) { return false; }
    local_command = command;
    if (xTaskCreate(wired_console, "ota-uart", 16384, NULL, 4, NULL) != pdPASS) { return false; }
    if (!trusted) { return false; }
    esp_err_t init = nvs_flash_init_partition("paircfg");
    if (init != ESP_OK) {
        printf("HXERROR paircfg %s (wired service available)\n", esp_err_to_name(init));
        return false;
    }
    nvs_handle_t binding;
    esp_err_t state = nvs_open_from_partition("paircfg", "pair", NVS_READONLY, &binding);
    if (state == ESP_ERR_NVS_NOT_FOUND) {
        printf("HXREADY wired-only (uncommissioned)\n");
        return true;
    }
    if (state != ESP_OK) { return false; }
    nvs_close(binding);
    if (pair_radio_start_bound() != ESP_OK) { return false; }
    pair_role_t role = pair_radio_local_role();
    return (role == PAIR_ROLE_CONTROLLER || role == PAIR_ROLE_LEGACY) && hexcan_ota_display_start();
}

static bool read_line(char *line, size_t capacity)
{
    static bool discard; /* One console reader per role, including OTA payload lines. */
    size_t used = 0;
    int64_t deadline = esp_timer_get_time() + HX_IDLE_US;
    while (esp_timer_get_time() < deadline) {
        char c;
        hexcan_watchdog_feed();
        if (read(STDIN_FILENO, &c, 1) != 1) { vTaskDelay(1); continue; }
        if (c == '\r' || c == '\n') {
            if (discard) { discard = false; return false; }
            if (used == 0) { continue; }
            line[used] = '\0';
            return true;
        }
        if (c < ' ' || c > '~' || used == capacity - 1) { discard = true; }
        if (!discard) { line[used++] = c; }
    }
    if (used) { discard = true; }
    return false;
}

static int digit(char c)
{
    if (c >= '0' && c <= '9') { return c - '0'; }
    if (c >= 'a' && c <= 'f') { return c - 'a' + 10; }
    return -1;
}

static int serial_read(void *ctx, uint32_t offset, uint8_t *out, size_t size)
{
    (void)ctx;
    /* Each host reply fits even the hardware UART FIFO without RTS/CTS. */
    size_t count = size > 48 ? 48 : size;
    char line[97];
    printf("HXREAD %" PRIu32 " %u\n", offset, (unsigned)count);
    fflush(stdout);
    if (!read_line(line, sizeof(line)) || strlen(line) != count * 2U) { return -1; }
    for (size_t i = 0; i < count; ++i) {
        int hi = digit(line[2*i]), lo = digit(line[2*i + 1]);
        if (hi < 0 || lo < 0) { return -1; }
        out[i] = (uint8_t)((hi << 4) | lo);
    }
    return (int)count;
}

static const char *relay(uint32_t length)
{
    hx_session_t session = {nonce(), 0};
    uint8_t cache[HX_DATA];
    uint32_t cached_offset = UINT32_MAX, cached_count = 0;
    int64_t retry = 0, deadline = esp_timer_get_time() + 60000000;
    while (esp_timer_get_time() < deadline) {
        int64_t now = esp_timer_get_time();
        if (!session.challenge && now >= retry) {
            (void)send_packet(session, HX_OFFER, 0, length, NULL);
            retry = now + HX_RETRY_US;
        }
        hx_packet_t p;
        if (!receive_packet(&p) || p.h.source != session.source || !p.h.challenge ||
            (session.challenge && p.h.challenge != session.challenge)) { continue; }
        if (p.h.kind == HX_RESULT && p.h.offset == length) {
            session.challenge = p.h.challenge;
            (void)send_packet(session, HX_CLOSE, length, 0, NULL);
            if (p.h.count == HEXCAN_UPDATE_STM_APPLIED) { return "APPLIED"; }
            return p.h.count == HEXCAN_UPDATE_C6_STAGED ? "STAGED" : "REJECTED";
        }
        if (p.h.kind != HX_READ || !p.h.count || p.h.count > HX_DATA || p.h.offset >= length ||
            p.h.count > length - p.h.offset) { continue; }
        session.challenge = p.h.challenge;
        if (p.h.offset != cached_offset || p.h.count != cached_count) {
            size_t filled = 0;
            while (filled < p.h.count) {
                int n = serial_read(NULL, p.h.offset + filled, cache + filled, p.h.count - filled);
                if (n <= 0) { return "FAILED"; }
                filled += n;
            }
            cached_offset = p.h.offset;
            cached_count = p.h.count;
        }
        (void)send_packet(session, HX_DATA_REPLY, cached_offset, cached_count, cache);
        /* The final read can be followed by STM ROM identification and programming,
         * full readback and healthy application inventory. */
        deadline = esp_timer_get_time() + (cached_offset + cached_count == length ? 180000000 : HX_IDLE_US);
    }
    return "UNKNOWN";
}

static bool serve_file(bool wireless, bool live)
{
    char line[16], *end = NULL;
    printf("HXREADY %s\n", wireless ? "TX" : "WIRE");
    fflush(stdout);
    bool ok = read_line(line, sizeof(line));
    unsigned long size = ok ? strtoul(line, &end, 10) : 0;
    ok = ok && end != line && *end == '\0' && size > 0 && size <= HX_MAX_FILE;
    const char *result = "FAILED";
    if (ok && wireless) { result = relay(size); }
    if (ok && !wireless) {
        hexcan_update_result_t installed = hexcan_ota_receive(size, serial_read, NULL, live);
        if (installed == HEXCAN_UPDATE_C6_STAGED) { result = "STAGED"; }
        if (installed == HEXCAN_UPDATE_STM_APPLIED) { result = "APPLIED"; }
    }
    printf("HXRESULT %s\n", result);
    fflush(stdout);
    return !strcmp(result, "STAGED");
}

static void wired_console(void *unused)
{
    (void)unused;
    hexcan_watchdog_subscribe();
    char command[224]; /* A wired CAN FD send can include 128 payload hex digits. */
    size_t count = 0;
    bool discard = false;
    int64_t expires = 0;
    puts("HXLIVE WIRE");
    fflush(stdout);
    for (;;) {
        char c;
        hexcan_watchdog_feed();
        if (count && esp_timer_get_time() >= expires) { discard = true; }
        if (read(STDIN_FILENO, &c, 1) != 1) { vTaskDelay(1); continue; }
        if (c != '\n' && c != '\r') {
            if (c < ' ' || c > '~' || count >= sizeof(command) - 1) { discard = true; }
            if (!discard) {
                if (!count) { expires = esp_timer_get_time() + HX_IDLE_US; }
                command[count++] = c;
            }
            continue;
        }
        if (count && !discard) {
            command[count] = '\0';
            if (!strcmp(command, "INFO")) { hexcan_ota_info(); }
            else if (!strcmp(command, "HISTORY")) { hexcan_history_print(); }
            else if (!strcmp(command, "OTAWIRE")) {
                if (hexcan_ota_trust_ready() && serve_file(false, true)) {
                    vTaskDelay(pdMS_TO_TICKS(250));
                    esp_restart();
                }
            } else if (local_command) { local_command(command); }
        }
        count = 0;
        discard = false;
    }
}

static void stream_console(void *unused)
{
    (void)unused;
    char line[64];
    size_t count = 0;
    bool discard = false;
    hexcan_watchdog_subscribe();
    for (;;) {
        print_sample();
        hexcan_watchdog_feed();
        char c;
        if (read(STDIN_FILENO, &c, 1) != 1) { vTaskDelay(1); continue; }
        if (c == '\n' || c == '\r') {
            if (!discard && count) {
                line[count] = 0;
                if (!strcmp(line, "INFO")) { hexcan_ota_info(); }
                else if (!strcmp(line, "HISTORY")) { hexcan_history_print(); }
                else if (observer.view && !strncmp(line,"VIEW ",5)) {
                    puts(observer.view(line+5) ? "HXVIEW OK" : "HXVIEW INVALID");
                    fflush(stdout);
                }
                else puts(hexcan_stream_command(line) ? "HXSUB LOCAL_OK" : "HXSUB INVALID");
            }
            count = 0;
            discard = false;
        } else if (c < ' ' || c > '~' || count == sizeof(line) - 1) { discard = true; }
        else if (!discard) { line[count++] = c; }
    }
}

static void debug_logs(void *unused)
{
    (void)unused;
    hexcan_watchdog_subscribe();
    for (;;) {
        pair_log_t message;
        print_sample();
        hexcan_watchdog_feed();
        if (!pair_radio_log_next(&message)) { vTaskDelay(1); continue; }
        for (size_t i = 0; i < sizeof(message.text); ++i) {
            unsigned char c = (unsigned char)message.text[i];
            if (c && (c < 32 || c > 126)) { message.text[i] = '?'; }
        }
        message.text[sizeof(message.text) - 1] = '\0';
        if (observer.log) { observer.log(&message); }
        printf("HXLOG %s seq=%" PRIu32 " ms=%" PRIu64 " event=%u value=%" PRIu32 " %s\n",
               message.source == PAIR_ROLE_CONTROLLER ? "Controller" : "Display",
               message.sequence, message.uptime_ms, (unsigned)message.event, message.value, message.text);
    }
}

static bool wake_controller(void)
{
    if (!pair_radio_wake_available()) { return false; }
    pair_wake_t request={.op=PAIR_WAKE_QUERY};
    esp_fill_random(request.request,sizeof(request.request));
    int64_t deadline=esp_timer_get_time()+6000000, next=0;
    for (;;) {
        int64_t now=esp_timer_get_time();
        if (now>=deadline) { return false; }
        if (now>=next) {
            (void)pair_radio_wake_send(&request);
            next=now+200000;
        }
        pair_wake_t reply;
        if (pair_radio_wake_next(&reply) && !memcmp(reply.request,request.request,sizeof(request.request))) {
            if (reply.op==PAIR_WAKE_CHALLENGE && request.op==PAIR_WAKE_QUERY) {
                memcpy(request.epoch,reply.epoch,sizeof(request.epoch));
                request.op=PAIR_WAKE_COMMIT;
                next=0;
            } else if (reply.op==PAIR_WAKE_READY && request.op==PAIR_WAKE_COMMIT &&
                       !memcmp(reply.epoch,request.epoch,sizeof(request.epoch))) {
                return true;
            }
        }
        hexcan_watchdog_feed();
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

static void debug_console(void *unused)
{
    (void)unused;
    hexcan_watchdog_subscribe();
    char command[64];
    puts("HXLIVE DEBUG");
    fflush(stdout);
    for (;;) {
        if (!read_line(command, sizeof(command))) { continue; }
        if (!strncmp(command, "CAN ", 4)) {
            puts(hexcan_stream_command(command) ? "HXSUB LOCAL_OK" : "HXSUB INVALID");
            fflush(stdout);
            continue;
        }
        if (observer.web && (!strcmp(command, "WEB ON") || !strcmp(command, "WEB OFF"))) {
            observer.web(!strcmp(command, "WEB ON"));
            continue;
        }
        if (!strcmp(command, "INFO")) { hexcan_ota_info(); continue; }
        if (!strcmp(command, "HISTORY")) { hexcan_history_print(); continue; }
        if (!strcmp(command, "HEALTH")) {
            char health[83];
            hexcan_health_format(health, sizeof(health));
            printf("HXHEALTH %s\n", health);
            fflush(stdout);
            continue;
        }
        if (!strcmp(command,"WIFIOTA controller") || !strcmp(command,"WIFIOTA display")) {
            if (!hybrid_debug(command[8]=='d' ? PAIR_ROLE_DISPLAY:PAIR_ROLE_CONTROLLER)) {
                puts("HXWIFIOTA UNAVAILABLE");
            }
            fflush(stdout);
            continue;
        }
        if (!strcmp(command, "WAKE controller")) {
            puts(wake_controller() ? "HXWAKE READY_RO" : "HXWAKE NO_READY_RO");
            fflush(stdout);
            continue;
        }
        pair_role_t target;
        if (!strcmp(command, "OTATX controller")) { target = PAIR_ROLE_CONTROLLER; }
        else if (!strcmp(command, "OTATX display")) { target = PAIR_ROLE_DISPLAY; }
        else { continue; }
        if (pair_radio_select_update(target)) { (void)serve_file(true, true); }
        else { printf("HXRESULT NO_TARGET\n"); }
    }
}

bool hexcan_ota_debug_start(void)
{
    return pair_radio_start_bound() == ESP_OK && pair_radio_local_role() == PAIR_ROLE_DEBUG &&
           xTaskCreate(debug_logs, "debug-logs", 4096, NULL, 3, NULL) == pdPASS &&
           xTaskCreate(debug_console, "debug-console", 8192, NULL, 4, NULL) == pdPASS;
}

static void host_service(void *arg)
{
    hexcan_watchdog_subscribe();
    (void)serve_file(arg != NULL, false);
    vTaskDelay(pdMS_TO_TICKS(250));
    esp_restart();
}

void hexcan_ota_transport_run(const char *mode)
{
    if (!strcmp(mode, "OTARX") && pair_radio_start_bound() == ESP_OK &&
        xTaskCreate(receive_worker, "ota-receive", 16384, (void *)1, 4, NULL) == pdPASS) { return; }
    bool tx = !strcmp(mode, "OTATX");
    if ((!strcmp(mode, "OTAWIRE") || (tx && pair_radio_start_bound() == ESP_OK)) &&
        xTaskCreate(host_service, "ota-source", 16384, tx ? (void *)1 : NULL, 4, NULL) == pdPASS) { return; }
    printf("HXRESULT FAILED\n");
    esp_restart();
}
