#include "pair_radio.h"
#include "stream_internal.h"
#include "hexcan_watchdog.h"
#include "binding.h"
#include "policy.h"
#include "esp_check.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "psa/crypto.h"
#include "nvs_flash.h"
#include "mbedtls/platform_util.h"
#include <inttypes.h>
#include <stdatomic.h>
#include <string.h>

#define CHANNEL 1
#define TAG_BYTES 16
#define PENDING 8
#define LIFETIME_US 400000
#define MAC_ALG PSA_ALG_TRUNCATED_MAC(PSA_ALG_HMAC(PSA_ALG_SHA_256), TAG_BYTES)

static const uint8_t legacy_addresses[2][6] = {
    {0xd4,0x05,0x92,0xb6,0xb4,0xf0}, {0xd4,0x05,0x92,0xb7,0x54,0x7c}
};
typedef struct { pair_role_t role; uint8_t mac[6]; psa_key_id_t key; } peer_t;
typedef struct { pair_frame_t data; int peer; } incoming_t;
typedef struct {
    int64_t time;
    bool proof;
    uint8_t tag[TAG_BYTES];
    pair_frame_t data;
} pending_t;
typedef struct {
    char magic[4];
    uint32_t sequence;
    uint64_t uptime_ms;
    uint32_t value;
    uint16_t event, text_size;
} log_header_t;
_Static_assert(sizeof(log_header_t) == 24 && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "HXL1 layout");

static uint8_t local[6];
static pair_role_t role;
static peer_t peers[PAIR_PEERS];
static int peer_count, telemetry = -1, debugger = -1;
static atomic_int update = -1;
static atomic_bool ready;
static QueueHandle_t input, telemetry_in, update_in, log_in;
static QueueHandle_t wake_in;
static SemaphoreHandle_t tx_ready, tx_lock;
static atomic_uint last_priority_ms;
static atomic_bool tx_delivered;

static void priority_traffic(void)
{
    atomic_store(&last_priority_ms, (unsigned)(esp_timer_get_time() / 1000));
}

static atomic_uint rx_frames, tx_ack, verified, log_sequence, drops, last_text_ms, debug_failed_ms;

/* Accessed only by the authentication worker, isolated by peer. */
static pending_t pending[PAIR_PEERS][PENDING];
static unsigned cursor[PAIR_PEERS];

static int peer_by_role(pair_role_t wanted)
{
    for (int i = 0; i < peer_count; ++i) {
        if (peers[i].role == wanted) { return i; }
    }
    return -1;
}

static bool wake_direction(int peer, uint8_t op, bool outbound)
{
    bool request=op==PAIR_WAKE_QUERY || op==PAIR_WAKE_COMMIT;
    pair_role_t sender=request ? PAIR_ROLE_DEBUG : PAIR_ROLE_CONTROLLER;
    pair_role_t receiver=request ? PAIR_ROLE_CONTROLLER : PAIR_ROLE_DEBUG;
    return peer>=0 && role==(outbound ? sender : receiver) &&
           peers[peer].role==(outbound ? receiver : sender);
}

static bool wake_packet(int peer, const uint8_t *bytes, size_t size, bool outbound)
{
    return size==sizeof(pair_wake_t) && !memcmp(bytes,"HXW1",4) &&
           bytes[4]>=PAIR_WAKE_QUERY && bytes[4]<=PAIR_WAKE_READY &&
           !bytes[5] && !bytes[6] && !bytes[7] && wake_direction(peer,bytes[4],outbound);
}

void pair_radio_log_stats(void)
{
    ESP_LOGI("pair", "datagrams rx=%u tx_ack=%u authenticated=%u dropped=%u",
             atomic_load(&rx_frames), atomic_load(&tx_ack), atomic_load(&verified), atomic_load(&drops));
}

uint64_t pair_radio_id(bool self)
{
    if (!atomic_load(&ready) || (!self && telemetry < 0)) { return 0; }
    const uint8_t *mac = self ? local : peers[telemetry].mac;
    uint64_t id = 0;
    for (size_t i = 0; i < 6; ++i) { id = (id << 8) | mac[i]; }
    return id;
}

pair_role_t pair_radio_local_role(void)
{
    return role;
}

uint64_t pair_radio_station_id(pair_role_t target)
{
    if (!atomic_load(&ready)) { return 0; }
    int index=peer_by_role(target);
    const uint8_t *address=target==role ? local : index<0 ? NULL : peers[index].mac;
    uint64_t id=0;
    if (address) { for (unsigned i=0;i<6;++i) { id=(id<<8)|address[i]; } }
    return id;
}

bool pair_radio_select_update(pair_role_t target)
{
    if (!atomic_load(&ready)) { return false; }
    int index = peer_by_role(target);
    if (index < 0 || (role != PAIR_ROLE_DEBUG && role != PAIR_ROLE_LEGACY)) { return false; }
    atomic_store(&update, index);
    return true;
}

static bool frame_tag(int peer, const uint8_t *src, const uint8_t *data, size_t length, uint8_t *tag)
{
    psa_mac_operation_t op = PSA_MAC_OPERATION_INIT;
    size_t written = 0;
    bool ok = psa_mac_sign_setup(&op, peers[peer].key, MAC_ALG) == PSA_SUCCESS &&
              psa_mac_update(&op, src, 6) == PSA_SUCCESS &&
              psa_mac_update(&op, data, length) == PSA_SUCCESS &&
              psa_mac_sign_finish(&op, tag, TAG_BYTES, &written) == PSA_SUCCESS && written == TAG_BYTES;
    psa_mac_abort(&op);
    return ok;
}

static void enqueue(QueueHandle_t queue, const void *item)
{
    if (xQueueSend(queue, item, 0) != pdTRUE) { atomic_fetch_add(&drops, 1); }
}

static void receive(const esp_now_recv_info_t *info, const uint8_t *bytes, int length)
{
    if (!info || !info->src_addr || !info->des_addr || !bytes || length < 20 ||
        length > CANVIEW_MAX_FRAME_SIZE || memcmp(info->des_addr, local, 6)) { return; }
    for (int i = 0; i < peer_count; ++i) {
        if (memcmp(info->src_addr, peers[i].mac, 6)) { continue; }
        incoming_t item = {.data = {.length = length, .received_us = esp_timer_get_time()}, .peer = i};
        memcpy(item.data.bytes, bytes, length);
        atomic_fetch_add(&rx_frames, 1);
        enqueue(input, &item);
        return;
    }
}

static void deliver(int peer, const pair_frame_t *frame)
{
    if (!memcmp(frame->bytes, "HXC1", 4)) {
        hexcan_stream_input(peers[peer].role, frame->bytes, frame->length, frame->received_us);
    } else if (wake_packet(peer,frame->bytes,frame->length,false)) {
        priority_traffic();
        if (wake_in) { enqueue(wake_in,frame->bytes); }
    } else if (!memcmp(frame->bytes, "HXU1", 4)) {
        priority_traffic();
        if (peer == atomic_load(&update)) {
            incoming_t item = {.data = *frame, .peer = peer};
            enqueue(update_in, &item);
        }
    } else if (!memcmp(frame->bytes, "HXL1", 4)) {
        if (!log_in || frame->length < sizeof(log_header_t)) { return; }
        log_header_t h;
        memcpy(&h, frame->bytes, sizeof(h));
        pair_log_t entry = {.source = peers[peer].role, .event = h.event, .value = h.value,
                            .sequence = h.sequence, .uptime_ms = h.uptime_ms};
        if (h.event < PAIR_LOG_READY || h.event > PAIR_LOG_TEXT ||
            h.text_size >= sizeof(entry.text) || h.text_size + sizeof(h) != frame->length ||
            (h.event == PAIR_LOG_TEXT) != (h.text_size != 0)) { return; }
        memcpy(entry.text, frame->bytes + sizeof(h), h.text_size);
        enqueue(log_in, &entry);
    } else if (peer == telemetry) {
        enqueue(telemetry_in, frame);
    }
}

static void authenticate(const incoming_t *item)
{
    const pair_frame_t *f = &item->data;
    int peer = item->peer;
    int64_t now = esp_timer_get_time();
    if (now - f->received_us > LIFETIME_US) { return; }
    bool proof = f->length == 4 + TAG_BYTES && !memcmp(f->bytes, "HXA1", 4);
    uint8_t tag[TAG_BYTES];
    if (proof) {
        memcpy(tag, f->bytes + 4, TAG_BYTES);
    } else {
        bool cv = f->length >= CANVIEW_HEADER_SIZE && !memcmp(f->bytes, "CV", 2) && peer == telemetry;
        bool ota = !memcmp(f->bytes, "HXU1", 4) && peer == atomic_load(&update) &&
                   pair_update_direction(role, f->bytes, f->length, false);
        bool log = !memcmp(f->bytes, "HXL1", 4) && role == PAIR_ROLE_DEBUG;
        bool wake = wake_packet(peer,f->bytes,f->length,false);
        bool stream = !memcmp(f->bytes, "HXC1", 4) && f->length <= STREAM_MAX;
        if ((!cv && !ota && !log && !wake && !stream) || !frame_tag(peer, peers[peer].mac, f->bytes, f->length, tag)) { return; }
    }
    for (int i = 0; i < PENDING; ++i) {
        pending_t *p = &pending[peer][i];
        if (p->time && now - p->time <= LIFETIME_US && p->proof != proof &&
            !memcmp(p->tag, tag, sizeof(tag))) {
            deliver(peer, proof ? &p->data : f);
            p->time = 0;
            atomic_fetch_add(&verified, 1);
            return;
        }
    }
    pending_t *p = &pending[peer][cursor[peer]++ % PENDING];
    p->time = f->received_us;
    p->proof = proof;
    memcpy(p->tag, tag, sizeof(tag));
    if (!proof) { p->data = *f; }
}

static void receive_worker(void *arg)
{
    (void)arg;
    incoming_t item;
    hexcan_watchdog_subscribe();
    for (;;) {
        if (xQueueReceive(input, &item, pdMS_TO_TICKS(250)) == pdTRUE) { authenticate(&item); }
        hexcan_watchdog_feed();
    }
}

bool pair_radio_next(pair_frame_t *out)
{
    return atomic_load(&ready) && out && xQueueReceive(telemetry_in, out, pdMS_TO_TICKS(20)) == pdTRUE &&
           esp_timer_get_time() - out->received_us <= LIFETIME_US;
}

bool pair_radio_next_update(pair_frame_t *out)
{
    incoming_t item;
    if (!atomic_load(&ready) || !out || xQueueReceive(update_in, &item, pdMS_TO_TICKS(20)) != pdTRUE ||
        item.peer != atomic_load(&update) || esp_timer_get_time() - item.data.received_us > LIFETIME_US) { return false; }
    *out = item.data;
    return true;
}

bool pair_radio_log_next(pair_log_t *out)
{
    return atomic_load(&ready) && log_in && out && xQueueReceive(log_in, out, 0) == pdTRUE;
}

static void sent(const esp_now_send_info_t *info, esp_now_send_status_t status)
{
    if (debugger >= 0 && info && info->des_addr && !memcmp(info->des_addr, peers[debugger].mac, 6)) {
        unsigned failed = status == ESP_NOW_SEND_SUCCESS ? 0 :
                          (unsigned)((uint64_t)esp_timer_get_time() / 1000U);
        atomic_store(&debug_failed_ms, failed);
    }
    atomic_store(&tx_delivered, status == ESP_NOW_SEND_SUCCESS);
    if (status == ESP_NOW_SEND_SUCCESS) { atomic_fetch_add(&tx_ack, 1); }
    xSemaphoreGive(tx_ready);
}

static bool send_one(int peer, const uint8_t *bytes, size_t length, TickType_t timeout)
{
    if (xSemaphoreTake(tx_ready, timeout) != pdTRUE) { return false; }
    if (esp_now_send(peers[peer].mac, bytes, length) == ESP_OK) { return true; }
    xSemaphoreGive(tx_ready);
    return false;
}

/* tx_lock serializes the data/proof pair. tx_ready belongs to the callback
 * until completion, including after a timeout. Retry only the failed half. */
static bool stream_part(int peer, const uint8_t *bytes, size_t size, int64_t deadline)
{
    for (unsigned attempt = 0; attempt < 3; ++attempt) {
        int64_t now = esp_timer_get_time();
        if (now >= deadline || (unsigned)(now / 1000) - atomic_load(&last_priority_ms) < 500U ||
            !send_one(peer, bytes, size, pdMS_TO_TICKS(10) + 1)) { return false; }
        /* At 100 Hz, a one-tick wait can expire almost immediately. Give delayed
         * callbacks up to 40 ms, sharing one budget between data and proof. */
        int64_t left = deadline - esp_timer_get_time();
        if (left <= 0) { return false; }
        unsigned ms = left > 40000 ? 40U : (unsigned)(left / 1000);
        if (xSemaphoreTake(tx_ready, pdMS_TO_TICKS(ms) + 1) != pdTRUE) { return false; }
        bool delivered = atomic_load(&tx_delivered);
        xSemaphoreGive(tx_ready);
        if (delivered) { return true; }
    }
    return false;
}

static bool send_to(int peer, const uint8_t *data, size_t size, TickType_t wait)
{
    bool stream = size >= 4 && !memcmp(data, "HXC1", 4);
    if (size >= 4 && (!memcmp(data, "HXU1", 4) || !memcmp(data, "HXW1", 4))) { priority_traffic(); }
    if (stream && (unsigned)(esp_timer_get_time() / 1000) - atomic_load(&last_priority_ms) < 500U) { return false; }
    if (peer < 0 || xSemaphoreTake(tx_lock, stream ? pdMS_TO_TICKS(10) + 1 : wait) != pdTRUE) { return false; }
    uint8_t proof[4 + TAG_BYTES] = {'H','X','A','1'};
    int64_t deadline = stream ? esp_timer_get_time() + 80000 : 0;
    bool ok = frame_tag(peer, local, data, size, proof + 4) &&
              (stream ? (stream_part(peer, data, size, deadline) &&
                         stream_part(peer, proof, sizeof(proof), deadline)) :
                        (send_one(peer, data, size, pdMS_TO_TICKS(100)) &&
                         send_one(peer, proof, sizeof(proof), pdMS_TO_TICKS(100))));
    xSemaphoreGive(tx_lock);
    return ok;
}

bool hexcan_stream_send(pair_role_t target, const stream_packet_t *packet)
{
    uint8_t data[STREAM_MAX];
    size_t length = stream_encode(packet, data);
    return atomic_load(&ready) && length && send_to(peer_by_role(target), data, length, 0);
}

static int wake_peer(void)
{
    if (role==PAIR_ROLE_CONTROLLER) { return peer_by_role(PAIR_ROLE_DEBUG); }
    if (role==PAIR_ROLE_DEBUG) { return peer_by_role(PAIR_ROLE_CONTROLLER); }
    return -1;
}

bool pair_radio_wake_available(void)
{
    return atomic_load(&ready) && wake_in && wake_peer()>=0;
}

bool pair_radio_wake_send(pair_wake_t *frame)
{
    if (!frame || !pair_radio_wake_available()) { return false; }
    memcpy(frame->magic,"HXW1",4);
    int peer=wake_peer();
    return wake_packet(peer,(const uint8_t *)frame,sizeof(*frame),true) &&
           send_to(peer,(const uint8_t *)frame,sizeof(*frame),pdMS_TO_TICKS(50));
}

bool pair_radio_wake_next(pair_wake_t *frame)
{
    return frame && pair_radio_wake_available() && xQueueReceive(wake_in,frame,0)==pdTRUE;
}

bool pair_radio_send(const uint8_t *data, size_t size)
{
    if (!atomic_load(&ready) || !data || size < 20 || size > CANVIEW_MAX_FRAME_SIZE) { return false; }
    int peer = -1;
    if (!memcmp(data, "HXU1", 4) && pair_update_direction(role, data, size, true)) { peer = atomic_load(&update); }
    else if (size >= CANVIEW_HEADER_SIZE && !memcmp(data, "CV", 2)) { peer = telemetry; }
    return send_to(peer, data, size, pdMS_TO_TICKS(100));
}

static bool send_log(uint16_t event, uint32_t value, const char *text, size_t count)
{
    if (!atomic_load(&ready) || debugger < 0) { return false; }
    unsigned failed = atomic_load(&debug_failed_ms);
    if (failed && (unsigned)((uint64_t)esp_timer_get_time() / 1000U) - failed < 5000U) { return false; }
    log_header_t h = {.magic = {'H','X','L','1'}, .sequence = atomic_fetch_add(&log_sequence, 1),
                      .uptime_ms = (uint64_t)esp_timer_get_time() / 1000U, .value = value,
                      .event = event, .text_size = count};
    uint8_t packet[sizeof(h) + sizeof(((pair_log_t *)0)->text)];
    memcpy(packet, &h, sizeof(h));
    if (count) { memcpy(packet + sizeof(h), text, count); }
    return send_to(debugger, packet, sizeof(h) + count, 0);
}

bool pair_radio_log_send(uint16_t event, uint32_t value)
{
    return event >= PAIR_LOG_READY && event < PAIR_LOG_TEXT && send_log(event, value, NULL, 0);
}

bool pair_radio_log_text(const char *text)
{
    if (!text) { return false; }
    const size_t limit = sizeof(((pair_log_t *)0)->text);
    size_t n = strnlen(text, limit);
    if (!n || n >= limit) { return false; }
    /* Limit diagnostic text to eight frames/s per endpoint. Structured state
     * transitions remain eligible between text samples during transfers. */
    unsigned now = (unsigned)((uint64_t)esp_timer_get_time() / 1000U);
    unsigned last = atomic_load(&last_text_ms);
    if (now - last < 125U || !atomic_compare_exchange_strong(&last_text_ms, &last, now)) { return false; }
    return send_log(PAIR_LOG_TEXT, 0, text, n);
}

static esp_err_t install(const pair_binding_t *b)
{
    ESP_RETURN_ON_ERROR(esp_now_set_pmk(b->pmk), "pair", "PMK");
    if (psa_crypto_init() != PSA_SUCCESS) { return ESP_FAIL; }
    for (unsigned i = 0; i < b->count; ++i) {
        const pair_peer_config_t *src = &b->peers[i];
        esp_now_peer_info_t node = {.channel = CHANNEL, .ifidx = WIFI_IF_STA, .encrypt = true};
        memcpy(node.peer_addr, src->mac, 6);
        memcpy(node.lmk, src->lmk, sizeof(node.lmk));
        esp_err_t err = esp_now_add_peer(&node);
        mbedtls_platform_zeroize(&node, sizeof(node));
        if (err != ESP_OK) { return err; }
        psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
        psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_SIGN_MESSAGE);
        psa_set_key_algorithm(&attr, MAC_ALG);
        psa_set_key_type(&attr, PSA_KEY_TYPE_HMAC);
        psa_status_t status = psa_import_key(&attr, src->auth, sizeof(src->auth), &peers[i].key);
        psa_reset_key_attributes(&attr);
        if (status != PSA_SUCCESS) { return ESP_FAIL; }
        peers[i].role = src->role;
        memcpy(peers[i].mac, src->mac, 6);
    }
    role = b->role;
    peer_count = (int)b->count;
    debugger = peer_by_role(PAIR_ROLE_DEBUG);
    if (role == PAIR_ROLE_LEGACY) { telemetry = 0; atomic_store(&update, 0); }
    else if (role != PAIR_ROLE_DEBUG) {
        telemetry = peer_by_role(role == PAIR_ROLE_CONTROLLER ? PAIR_ROLE_DISPLAY : PAIR_ROLE_CONTROLLER);
        atomic_store(&update, debugger);
    }
    return ESP_OK;
}

static bool appropriate(const pair_binding_t *b, pair_role_t expected)
{
    if (expected == PAIR_ROLE_LEGACY) { return true; } /* bounded maintenance startup */
    if (b->role != PAIR_ROLE_LEGACY) { return b->role == expected; }
    bool sender = expected == PAIR_ROLE_CONTROLLER;
    return !memcmp(local, legacy_addresses[sender], 6) &&
           !memcmp(b->peers[0].mac, legacy_addresses[!sender], 6);
}

static esp_err_t read_binding(const uint8_t local[6], pair_binding_t *binding)
{
    esp_err_t err = nvs_flash_init_partition("paircfg");
    if (err != ESP_OK) { return err; }
    nvs_handle_t nvs;
    err = nvs_open_from_partition("paircfg", "pair", NVS_READONLY, &nvs);
    if (err != ESP_OK) { return err; }
    uint8_t blob[PAIR_BINDING_MAX_SIZE] = {0};
    size_t size = sizeof(blob);
    err = nvs_get_blob(nvs, "binding", blob, &size);
    nvs_close(nvs);
    if (err == ESP_OK && !pair_binding_decode(blob, size, local, binding)) { err = ESP_ERR_INVALID_STATE; }
    mbedtls_platform_zeroize(blob, sizeof(blob));
    return err;
}

static esp_err_t start(pair_role_t expected)
{
    if (atomic_load(&ready)) {
        if (expected == PAIR_ROLE_LEGACY) { return ESP_OK; }
        bool sender = expected == PAIR_ROLE_CONTROLLER;
        bool valid = role == PAIR_ROLE_LEGACY ?
            !memcmp(local, legacy_addresses[sender], 6) && !memcmp(peers[0].mac, legacy_addresses[!sender], 6) :
            role == expected;
        return valid ? ESP_OK : ESP_ERR_INVALID_STATE;
    }
    ESP_RETURN_ON_ERROR(esp_netif_init(), "pair", "netif");
    ESP_RETURN_ON_ERROR(esp_event_loop_create_default(), "pair", "event");
    wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
    config.nvs_enable = 0;
    ESP_RETURN_ON_ERROR(esp_wifi_init(&config), "pair", "wifi");
    ESP_RETURN_ON_ERROR(esp_wifi_set_storage(WIFI_STORAGE_RAM), "pair", "storage");
#if CONFIG_ESP_WIFI_SOFTAP_SUPPORT
    /* Prevent a transition through the default open AP when enabling the console later. */
    wifi_config_t guard = {.ap = {.ssid = "HexCAN-off", .ssid_hidden = 1, .channel = CHANNEL,
                                   .max_connection = 1, .authmode = WIFI_AUTH_WPA2_PSK}};
    for (unsigned i = 0; i < 32; ++i) { guard.ap.password[i] = 'A' + esp_random() % 26; }
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_APSTA), "pair", "AP guard");
    ESP_RETURN_ON_ERROR(esp_wifi_set_config(WIFI_IF_AP, &guard), "pair", "AP config");
#endif
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA), "pair", "STA");
    ESP_RETURN_ON_ERROR(esp_wifi_start(), "pair", "start");
    ESP_RETURN_ON_ERROR(esp_wifi_get_mac(WIFI_IF_STA, local), "pair", "MAC");
    ESP_RETURN_ON_ERROR(esp_wifi_set_channel(CHANNEL, WIFI_SECOND_CHAN_NONE), "pair", "channel");
    ESP_RETURN_ON_ERROR(esp_wifi_set_ps(WIFI_PS_NONE), "pair", "PS");
    ESP_RETURN_ON_ERROR(esp_now_init(), "pair", "ESP-NOW");
    uint32_t version = 0;
    ESP_RETURN_ON_ERROR(esp_now_get_version(&version), "pair", "ESP-NOW version");
    ESP_LOGI("pair", "local ESP-NOW version=%" PRIu32 " profile max=%u bytes",
             version, (unsigned)CANVIEW_MAX_FRAME_SIZE);
    pair_binding_t b = {0};
    esp_err_t err = read_binding(local, &b);
    if (err == ESP_OK) { err = appropriate(&b, expected) ? install(&b) : ESP_ERR_INVALID_STATE; }
    mbedtls_platform_zeroize(&b, sizeof(b));
    ESP_RETURN_ON_ERROR(err, "pair", "check commissioned binding");
    input = xQueueCreate(16, sizeof(incoming_t));
    telemetry_in = xQueueCreate(8, sizeof(pair_frame_t));
    update_in = xQueueCreate(8, sizeof(incoming_t));
    if (role == PAIR_ROLE_DEBUG) { log_in = xQueueCreate(12, sizeof(pair_log_t)); }
    if (wake_peer()>=0) { wake_in=xQueueCreate(4,sizeof(pair_wake_t)); }
    tx_ready = xSemaphoreCreateBinary();
    tx_lock = xSemaphoreCreateMutex();
    if (!input || !telemetry_in || !update_in || !tx_ready || !tx_lock ||
        (role == PAIR_ROLE_DEBUG && !log_in) || (wake_peer()>=0 && !wake_in)) { return ESP_ERR_NO_MEM; }
    xSemaphoreGive(tx_ready);
    ESP_RETURN_ON_ERROR(esp_now_register_send_cb(sent), "pair", "send callback");
    ESP_RETURN_ON_ERROR(esp_now_register_recv_cb(receive), "pair", "receive callback");
    if (!hexcan_stream_start(role)) { return ESP_ERR_NO_MEM; }
    if (xTaskCreate(receive_worker, "pair-rx", 4096, NULL, 5, NULL) != pdPASS) { return ESP_ERR_NO_MEM; }
    atomic_store(&ready, true);
    return ESP_OK;
}

esp_err_t pair_radio_start(bool sender) { return start(sender ? PAIR_ROLE_CONTROLLER : PAIR_ROLE_DISPLAY); }
esp_err_t pair_radio_start_bound(void) { return start(PAIR_ROLE_LEGACY); }
