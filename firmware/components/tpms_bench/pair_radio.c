#include "pair_radio.h"
#include "esp_check.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "nvs_flash.h"
#include "psa/crypto.h"
#include "mbedtls/platform_util.h"
#include <string.h>
#include <stdatomic.h>

#define CHANNEL 1
#define TAG_BYTES 16
#define PENDING 8
#define LIFETIME_US 400000
#define MAC_ALG PSA_ALG_TRUNCATED_MAC(PSA_ALG_HMAC(PSA_ALG_SHA_256), TAG_BYTES)

static const uint8_t addresses[2][6] = {
    {0xd4,0x05,0x92,0xb6,0xb4,0xf0}, {0xd4,0x05,0x92,0xb7,0x54,0x7c}
};
static const uint8_t proof_magic[] = {'H','X','A','1'};
static const uint8_t *local, *remote;
static QueueHandle_t input;
static SemaphoreHandle_t tx_ready;
static psa_key_id_t auth_key;
static atomic_uint rx_frames, tx_ack;
static unsigned verified;

void pair_radio_log_stats(void)
{
    ESP_LOGI("pair","datagrams rx=%u tx_ack=%u authenticated=%u",atomic_load(&rx_frames),
             atomic_load(&tx_ack),verified);
}

typedef struct {
    int64_t time;
    bool proof;
    uint8_t tag[TAG_BYTES];
    pair_frame_t data;
} pending_t;
static pending_t pending[PENDING];
static size_t cursor;

uint64_t pair_radio_id(bool self)
{
    const uint8_t *mac = self ? local : remote;
    uint64_t id = 0;
    for (size_t i = 0; i < 6; ++i) {
        id = (id << 8) | mac[i];
    }
    return id;
}

static bool frame_tag(const uint8_t *src, const uint8_t *frame, size_t length, uint8_t *tag)
{
    psa_mac_operation_t op = PSA_MAC_OPERATION_INIT;
    size_t written = 0;
    psa_status_t setup = psa_mac_sign_setup(&op, auth_key, MAC_ALG);
    bool ok = setup == PSA_SUCCESS &&
              psa_mac_update(&op, src, 6) == PSA_SUCCESS &&
              psa_mac_update(&op, frame, length) == PSA_SUCCESS &&
              psa_mac_sign_finish(&op, tag, TAG_BYTES, &written) == PSA_SUCCESS &&
              written == TAG_BYTES;
    psa_mac_abort(&op);
    if (!ok) ESP_LOGW("pair","HMAC calculation failed setup=%ld",(long)setup);
    return ok;
}

static void receive(const esp_now_recv_info_t *info, const uint8_t *bytes, int length)
{
    if (!info || !info->src_addr || !info->des_addr || !bytes ||
        length < (int)(sizeof(proof_magic) + TAG_BYTES) || length > CANVIEW_MAX_FRAME_SIZE ||
        memcmp(info->src_addr, remote, 6) || memcmp(info->des_addr, local, 6)) {
        return;
    }
    pair_frame_t item = {.length = length, .received_us = esp_timer_get_time()};
    atomic_fetch_add(&rx_frames, 1);
    memcpy(item.bytes, bytes, item.length);
    (void)xQueueSend(input, &item, 0);
}

bool pair_radio_next(pair_frame_t *out)
{
    pair_frame_t item;
    if (xQueueReceive(input, &item, pdMS_TO_TICKS(20)) != pdTRUE) {
        return false;
    }
    int64_t now = esp_timer_get_time();
    if (now - item.received_us > LIFETIME_US) {
        return false;
    }
    bool proof = item.length == sizeof(proof_magic) + TAG_BYTES &&
                 memcmp(item.bytes, proof_magic, sizeof(proof_magic)) == 0;
    uint8_t tag[TAG_BYTES];
    if (proof) {
        memcpy(tag, item.bytes + sizeof(proof_magic), sizeof(tag));
    } else if (item.length < CANVIEW_HEADER_SIZE || item.bytes[0] != 'C' || item.bytes[1] != 'V' ||
               !frame_tag(remote, item.bytes, item.length, tag)) {
        return false;
    }
    for (size_t i = 0; i < PENDING; ++i) {
        pending_t *p = &pending[i];
        if (p->time && now - p->time <= LIFETIME_US && p->proof != proof &&
            memcmp(p->tag, tag, sizeof(tag)) == 0) {
            *out = proof ? p->data : item;
            p->time = 0;
            ++verified;
            return true;
        }
    }
    pending_t *p = &pending[cursor++ % PENDING];
    p->time = item.received_us;
    p->proof = proof;
    memcpy(p->tag, tag, sizeof(tag));
    if (!proof) {
        p->data = item;
    }
    return false;
}

static void sent(const esp_now_send_info_t *info, esp_now_send_status_t status)
{
    (void)info;
    if (status == ESP_NOW_SEND_SUCCESS) atomic_fetch_add(&tx_ack, 1);
    xSemaphoreGive(tx_ready);
}

static bool send_one(const uint8_t *bytes, size_t length)
{
    if (xSemaphoreTake(tx_ready, pdMS_TO_TICKS(100)) != pdTRUE) return false;
    if (esp_now_send(remote, bytes, length) == ESP_OK) return true;
    xSemaphoreGive(tx_ready);
    return false;
}

bool pair_radio_send(const uint8_t *frame, size_t length)
{
    uint8_t proof[sizeof(proof_magic) + TAG_BYTES];
    memcpy(proof, proof_magic, sizeof(proof_magic));
    return frame_tag(local, frame, length, proof + sizeof(proof_magic)) &&
           send_one(frame, length) && send_one(proof, sizeof(proof));
}

static esp_err_t install_pair(void)
{
    ESP_RETURN_ON_ERROR(nvs_flash_init_partition("paircfg"), "pair", "paircfg");
    nvs_handle_t nvs;
    ESP_RETURN_ON_ERROR(nvs_open_from_partition("paircfg", "pair", NVS_READONLY, &nvs), "pair", "binding");
    uint8_t blob[80] = {0};
    size_t length = sizeof(blob);
    esp_err_t err = nvs_get_blob(nvs, "binding", blob, &length);
    nvs_close(nvs);
    if (err == ESP_OK && (length != sizeof(blob) || memcmp(blob, "HCP1", 4) ||
                          memcmp(blob + 4, local, 6) || memcmp(blob + 10, remote, 6))) {
        err = ESP_ERR_INVALID_STATE;
    }
    if (err == ESP_OK) {
        err = esp_now_set_pmk(blob + 16);
    }
    esp_now_peer_info_t peer = {.channel = CHANNEL, .ifidx = WIFI_IF_STA, .encrypt = true};
    if (err == ESP_OK) {
        memcpy(peer.peer_addr, remote, 6);
        memcpy(peer.lmk, blob + 32, sizeof(peer.lmk));
        err = esp_now_add_peer(&peer);
    }
    if (err == ESP_OK) {
        psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
        psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_SIGN_MESSAGE);
        psa_set_key_algorithm(&attr, MAC_ALG);
        psa_set_key_type(&attr, PSA_KEY_TYPE_HMAC);
        if (psa_crypto_init() != PSA_SUCCESS ||
            psa_import_key(&attr, blob + 48, 32, &auth_key) != PSA_SUCCESS) {
            err = ESP_FAIL;
        }
        psa_reset_key_attributes(&attr);
    }
    mbedtls_platform_zeroize(&peer, sizeof(peer));
    mbedtls_platform_zeroize(blob, sizeof(blob));
    return err;
}

esp_err_t pair_radio_start(bool sender)
{
    local = addresses[sender];
    remote = addresses[!sender];
    input = xQueueCreate(16, sizeof(pair_frame_t));
    tx_ready = xSemaphoreCreateBinary();
    if (!input || !tx_ready) {
        return ESP_ERR_NO_MEM;
    }
    ESP_RETURN_ON_ERROR(esp_netif_init(), "pair", "netif");
    ESP_RETURN_ON_ERROR(esp_event_loop_create_default(), "pair", "event");
    wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
    config.nvs_enable = 0;
    ESP_RETURN_ON_ERROR(esp_wifi_init(&config), "pair", "wifi");
    ESP_RETURN_ON_ERROR(esp_wifi_set_storage(WIFI_STORAGE_RAM), "pair", "storage");
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA), "pair", "STA");
    ESP_RETURN_ON_ERROR(esp_wifi_start(), "pair", "start");
    uint8_t self[6];
    ESP_RETURN_ON_ERROR(esp_wifi_get_mac(WIFI_IF_STA, self), "pair", "MAC");
    ESP_RETURN_ON_FALSE(memcmp(self, local, 6) == 0, ESP_ERR_INVALID_STATE, "pair", "wrong board");
    ESP_RETURN_ON_ERROR(esp_wifi_set_channel(CHANNEL, WIFI_SECOND_CHAN_NONE), "pair", "channel");
    ESP_RETURN_ON_ERROR(esp_wifi_set_ps(WIFI_PS_NONE), "pair", "PS");
    ESP_RETURN_ON_ERROR(esp_now_init(), "pair", "ESP-NOW");
    ESP_RETURN_ON_ERROR(install_pair(), "pair", "commission via USB");
    xSemaphoreGive(tx_ready);
    ESP_RETURN_ON_ERROR(esp_now_register_send_cb(sent), "pair", "TX completion");
    return esp_now_register_recv_cb(receive);
}
