#include "history.h"
#include "profile.h"
#include "hexcan_ota.h"
#include "hexcan_watchdog.h"
#include "body.h"
#include "native_metadata.h"
#include "ota_crypto.h"
#include "ota_image.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "sdkconfig.h"
#if HEXCAN_HAS_STM_INSTALLER
#include "stm_stage.h"
#endif
#include <stdlib.h>
#include <stdatomic.h>
#include <string.h>

#define CHUNK_BYTES 2048U
static bool (*stage_hook)(void);

void hexcan_ota_set_stage_hook(bool (*inhibit)(void))
{
    stage_hook = inhibit;
}
static const canview_ota_identity_t identity = {
    .role = CANVIEW_OTA_ROLE_CONTROLLER, .board_revision = HEXCAN_BOARD,
    .layout_id = HEXCAN_LAYOUT, .security_epoch = 1, .key_id = 1
};
static const canview_ota_runtime_t runtime = {
    .available = true, .esp_abi = 1, .esp_bootloader = 1, .esp_recovery = 0, .config_schema = 1
};

typedef struct {
    canview_ota_prefix_t prefix;
    canview_ota_body_t body;
    canview_esp_ota_crypto_t crypto;
    esp_ota_handle_t writer;
    uint8_t chunk[CHUNK_BYTES];
} upload_t;

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') { return c - '0'; }
    if (c >= 'a' && c <= 'f') { return c - 'a' + 10; }
    if (c >= 'A' && c <= 'F') { return c - 'A' + 10; }
    return -1;
}

static bool trusted_key(uint8_t *out)
{
    const char *hex = CONFIG_HEXCAN_OTA_ROOT;
    if (strlen(hex) != 2U * CANVIEW_ESP_OTA_PUBLIC_KEY_BYTES) { return false; }
    for (size_t i = 0; i < CANVIEW_ESP_OTA_PUBLIC_KEY_BYTES; ++i) {
        const int hi = hex_digit(hex[2*i]);
        const int lo = hex_digit(hex[2*i+1]);
        if (hi < 0 || lo < 0) { return false; }
        out[i] = (uint8_t)((hi << 4) | lo);
    }
    return out[0] == 4;
}

bool hexcan_ota_trust_ready(void)
{
#if CONFIG_SECURE_SIGNED_ON_UPDATE && CONFIG_SECURE_SIGNED_APPS_RSA_SCHEME
    uint8_t key[CANVIEW_ESP_OTA_PUBLIC_KEY_BYTES];
    canview_esp_ota_crypto_t crypto = {0};
    bool imported = trusted_key(key) && canview_esp_ota_crypto_init(&crypto, key) == CANVIEW_OK;
    return canview_esp_ota_crypto_close(&crypto) == CANVIEW_OK && imported;
#else
    return false;
#endif
}

static bool floor_read(canview_ota_floor_t *floor)
{
    nvs_handle_t handle;
    if (nvs_flash_init() != ESP_OK || nvs_open("cvota", NVS_READONLY, &handle) != ESP_OK) { return false; }
    uint64_t floor_sequence;
    esp_err_t error = nvs_get_u64(handle, "floor", &floor_sequence);
    nvs_close(handle);
    if (error != ESP_OK || floor_sequence == 0) { return false; }
    floor->identity = identity;
    floor->count = 1;
    floor->records[0].target = CANVIEW_OTA_TARGET_CONTROLLER;
    floor->records[0].minimum_sequence = floor_sequence > CONFIG_HEXCAN_OTA_SEQUENCE ?
                                         floor_sequence : CONFIG_HEXCAN_OTA_SEQUENCE;
    // This endpoint accepts strictly newer versions, never repair or equal-sequence installs.
    floor->ready = true;
    return true;
}

static bool receive_prefix(upload_t *u, uint32_t length, hexcan_ota_reader_t reader, void *ctx)
{
    canview_status_t status = canview_ota_prefix_init(&u->prefix);
    if (status != CANVIEW_OK) { return false; }
    do {
        size_t want = u->prefix.received < CANVIEW_OTA_ENVELOPE_HEADER_BYTES ?
                      CANVIEW_OTA_ENVELOPE_HEADER_BYTES - u->prefix.received :
                      u->prefix.expected_size - u->prefix.received;
        if (want > sizeof(u->chunk)) { want = sizeof(u->chunk); }
        if (want == 0 || want > length - u->prefix.received) { return false; }
        int got = reader(ctx, u->prefix.received, u->chunk, want);
        if (got <= 0 || (size_t)got > want) { return false; }
        size_t consumed = 0;
        status = canview_ota_prefix_feed(&u->prefix, u->prefix.received, u->chunk, got, &consumed);
        if (consumed != (size_t)got) { return false; }
        hexcan_watchdog_feed();
    } while (status == CANVIEW_INCOMPLETE);
    return status == CANVIEW_OK;
}

static bool stage_image(upload_t *u, const esp_partition_t *target, uint32_t length,
                        hexcan_ota_reader_t reader, void *ctx)
{
    canview_ota_floor_t floor = {0};
    if (!floor_read(&floor) || !receive_prefix(u, length, reader, ctx)) { return false; }
    canview_ota_hash_t hash = canview_esp_ota_hash_provider(&u->crypto);
    if (canview_ota_body_open(&u->body, u->prefix.data, u->prefix.received, &identity, &runtime, &floor,
            canview_esp_ota_manifest_verify, &u->crypto, &hash) != CANVIEW_OK) { return false; }
    const canview_ota_manifest_t *manifest = &u->body.manifest;
    const canview_ota_image_t *image = &manifest->images[0];
    if (manifest->image_count != 1 || manifest->total_size != length ||
        image->length > target->size || image->release_sequence <= floor.records[0].minimum_sequence ||
        image->offset >= length || image->length != length - image->offset) { return false; }
    if (stage_hook && !stage_hook()) { return false; }
    if (esp_ota_begin(target, OTA_WITH_SEQUENTIAL_WRITES, &u->writer) != ESP_OK) { return false; }
    uint32_t offset = u->prefix.received;
    while (offset < length) {
        size_t want = length - offset;
        if (want > sizeof(u->chunk)) { want = sizeof(u->chunk); }
        int got = reader(ctx, offset, u->chunk, want);
        if (got <= 0 || (size_t)got > want ||
            canview_ota_body_feed(&u->body, offset, u->chunk, got) != CANVIEW_OK) { return false; }
        size_t skip = offset < image->offset ? image->offset - offset : 0;
        if (skip < (size_t)got && esp_ota_write(u->writer, u->chunk + skip, (size_t)got - skip) != ESP_OK) {
            return false;
        }
        offset += (uint32_t)got;
        hexcan_watchdog_feed();
    }
    if (canview_ota_body_finish(&u->body) != CANVIEW_OK) { return false; }
    esp_err_t error = esp_ota_end(u->writer);
    u->writer = 0; // IDF releases the handle on both success and error.
    if (error != ESP_OK) { return false; }
    canview_esp_image_info_t native;
    return canview_esp_image_verify(target, 0, image->length, image->sha256, &native) == ESP_OK &&
           canview_ota_esp_metadata_check(native.custom, sizeof(native.custom), native.app.version,
                                          &identity, image) == CANVIEW_OK;
}

static int http_read(void *ctx, uint32_t offset, uint8_t *data, size_t size)
{
    (void)offset;
    return httpd_req_recv(ctx, (char *)data, size);
}

esp_err_t hexcan_ota_upload(httpd_req_t *request)
{
    // Reject simple cross-origin browser requests. The service does not implement CORS.
    char header[32];
    if (httpd_req_get_hdr_value_str(request, "X-HexCAN-Update", header, sizeof(header)) != ESP_OK ||
        strcmp(header, "CVOTA002") != 0 ||
        httpd_req_get_hdr_value_str(request, "Content-Type", header, sizeof(header)) != ESP_OK ||
        strcmp(header, "application/octet-stream") != 0) {
        return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Expected a CVOTA002 file");
    }
    hexcan_watchdog_subscribe();
    bool installed = hexcan_ota_install(request->content_len, http_read, request);
    hexcan_watchdog_unsubscribe();
    if (!installed) {
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Update rejected; current boot slot retained");
        return ESP_FAIL;
    }
    httpd_resp_sendstr(request, "Verified. Restarting for local diagnostics.");
    vTaskDelay(pdMS_TO_TICKS(200));
    esp_restart();
    return ESP_OK;
}

static bool install_locked(uint32_t length, hexcan_ota_reader_t reader, void *ctx)
{
    const esp_partition_t *target = esp_ota_get_next_update_partition(NULL);
    const esp_partition_t *running = esp_ota_get_running_partition();
    if (target == NULL || running != esp_ota_get_boot_partition() || running == target ||
        (target->subtype != ESP_PARTITION_SUBTYPE_APP_OTA_0 && target->subtype != ESP_PARTITION_SUBTYPE_APP_OTA_1) ||
        !reader || !hexcan_ota_trust_ready() || length < CANVIEW_OTA_ENVELOPE_IMAGE_ALIGNMENT ||
        length > CANVIEW_OTA_ENVELOPE_IMAGE_ALIGNMENT + target->size) {
        return false;
    }
    upload_t *u = calloc(1, sizeof(*u));
    if (u == NULL) { return false; }
    uint8_t key[CANVIEW_ESP_OTA_PUBLIC_KEY_BYTES];
    bool ok = trusted_key(key) && canview_esp_ota_crypto_init(&u->crypto, key) == CANVIEW_OK &&
              stage_image(u, target, length, reader, ctx);
    if (u->writer != 0 && esp_ota_abort(u->writer) != ESP_OK) { ok = false; }
    if (canview_ota_body_reset(&u->body) != CANVIEW_OK || canview_esp_ota_crypto_close(&u->crypto) != CANVIEW_OK) {
        ESP_LOGE("ota", "verification provider cleanup failed");
        esp_restart();
    }
    free(u);
    return ok && esp_ota_set_boot_partition(target) == ESP_OK;
}

static atomic_flag update_busy = ATOMIC_FLAG_INIT;

bool hexcan_confirmed_app(void)
{
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t state = ESP_OTA_IMG_UNDEFINED;
    return running && running == esp_ota_get_boot_partition() &&
           (running->subtype == ESP_PARTITION_SUBTYPE_APP_FACTORY ||
            (esp_ota_get_state_partition(running, &state) == ESP_OK && state == ESP_OTA_IMG_VALID));
}

#if HEXCAN_HAS_STM_INSTALLER
/* Wired and radio maintenance readers are offset-addressable. Normal C6
 * installation requests its prefix again from offset zero after this probe.
 * HTTP is a sequential stream and always uses the C6-only path. */
static hexcan_update_result_t receive_package(uint32_t length, hexcan_ota_reader_t reader, void *ctx, bool allow_stm)
{
    uint8_t magic[8];
    if (length <= sizeof(magic) || !hexcan_ota_trust_ready()) { return HEXCAN_UPDATE_FAILED; }
    for (size_t used = 0; allow_stm && used < sizeof(magic);) {
        int got = reader(ctx, used, magic + used, sizeof(magic) - used);
        if (got <= 0 || (size_t)got > sizeof(magic) - used) { return HEXCAN_UPDATE_FAILED; }
        used += (size_t)got;
    }
    if (allow_stm && !memcmp(magic, "HXSTM001", sizeof(magic))) {
        return hexcan_stm_receive_stage(length, reader, ctx) ? HEXCAN_UPDATE_STM_APPLIED : HEXCAN_UPDATE_FAILED;
    }
    return install_locked(length, reader, ctx) ? HEXCAN_UPDATE_C6_STAGED : HEXCAN_UPDATE_FAILED;
}
#endif

hexcan_update_result_t hexcan_ota_receive(uint32_t length, hexcan_ota_reader_t reader, void *ctx, bool allow_stm)
{
    if (!reader || atomic_flag_test_and_set(&update_busy)) { return HEXCAN_UPDATE_FAILED; }
    hexcan_history_event(HX_UPDATE_BEGIN, length);
    hexcan_update_result_t result = HEXCAN_UPDATE_FAILED;
    if (hexcan_confirmed_app()) {
#if HEXCAN_HAS_STM_INSTALLER
        result = receive_package(length, reader, ctx, allow_stm);
#else
        (void)allow_stm;
        if (install_locked(length, reader, ctx)) { result = HEXCAN_UPDATE_C6_STAGED; }
#endif
    }
    hexcan_history_event(HX_UPDATE_END, result);
    atomic_flag_clear(&update_busy);
    return result;
}

bool hexcan_ota_install(uint32_t length, hexcan_ota_reader_t reader, void *ctx)
{
    return hexcan_ota_receive(length, reader, ctx, false) == HEXCAN_UPDATE_C6_STAGED;
}

#if HEXCAN_HAS_STM_INSTALLER
static bool reuse_stm(char slot, const uint8_t uid[12], bool restore)
{
    if (atomic_flag_test_and_set(&update_busy)) { return false; }
    bool ok = hexcan_confirmed_app() && hexcan_ota_trust_ready() && hexcan_stm_resume_stage(slot, uid, restore);
    atomic_flag_clear(&update_busy);
    return ok;
}
bool hexcan_ota_resume_stm(char slot, const uint8_t uid[12]) { return reuse_stm(slot, uid, false); }
bool hexcan_ota_restore_stm(char slot, const uint8_t uid[12]) { return reuse_stm(slot, uid, true); }
#endif
