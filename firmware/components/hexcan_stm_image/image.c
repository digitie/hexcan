#include "hexcan_stm_image.h"
#include "crypto.h"
#include "native_stm.h"
#include <string.h>

#define STM_DESCRIPTOR_OFFSET 0x200U
#define STM_DESCRIPTOR_SIZE 32U
#define STM_CODE_MIN (STM_DESCRIPTOR_OFFSET + STM_DESCRIPTOR_SIZE)
#define STM_BODY_MIN (STM_CODE_MIN + 2U)
#define STM_IMAGE_MIN (CANVIEW_OTA_STM_HEADER_BYTES + STM_BODY_MIN + 176U + 88U)
_Static_assert(HEXCAN_STM_NATIVE_HEADER_BYTES == CANVIEW_OTA_STM_HEADER_BYTES, "CANView native header");

static const canview_ota_identity_t identity = {
    .role=CANVIEW_OTA_ROLE_COMMUNICATOR, .board_revision=HEXCAN_STM_BOARD, .layout_id=HEXCAN_STM_LAYOUT,
    .security_epoch=1, .key_id=1
};
static const canview_ota_runtime_t runtime = {
    .available=true, .esp_abi=1, .stm_abi=1, .esp_bootloader=1, .stm_bootloader=1,
    .esp_recovery=1, .stm_recovery=1, .config_schema=1
};

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1]<<8) | ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24);
}

static void release_version(char out[CANVIEW_OTA_TEXT_BYTES], uint32_t release)
{
    char digits[10];
    size_t count = 0;
    do {
        digits[count++] = (char)('0' + release % 10U);
        release /= 10U;
    } while (release);
    memcpy(out, "1.0.0+", 6);
    size_t pos = 6;
    while (count) { out[pos++] = digits[--count]; }
    out[pos] = '\0';
}

static canview_status_t verify_digest(void *key, const uint8_t digest[32], const uint8_t signature[64])
{
    return hexcan_stm_verify_digest(key, digest, signature) ? CANVIEW_OK : CANVIEW_AUTH_FAILED;
}

static canview_status_t sha256(void *unused, const uint8_t *data, size_t size, uint8_t digest[32])
{
    (void)unused;
    return hexcan_stm_sha256(data, size, digest) ? CANVIEW_OK : CANVIEW_AUTH_FAILED;
}

static canview_status_t verify_manifest(void *key, const uint8_t *data, size_t size, const uint8_t sig[64])
{
    uint8_t hash[32];
    return hexcan_stm_sha256(data, size, hash) ? verify_digest(key, hash, sig) : CANVIEW_AUTH_FAILED;
}

bool hexcan_stm_image_open(const uint8_t *prefix, size_t length, const uint8_t key[64],
                           hexcan_stm_image_info_t *out)
{
    if (!out) { return false; }
    *out = (hexcan_stm_image_info_t){0};
    if (!prefix || !key || length > HEXCAN_STM_PREFIX_MAX) { return false; }
    canview_ota_manifest_t manifest;
    if (canview_ota_manifest_preflight(prefix, length, &identity, &runtime, verify_manifest,
                                       (void *)key, &manifest) != CANVIEW_OK) { return false; }
    const canview_ota_image_t *img = &manifest.images[0];
    if (manifest.image_count != 1 || img->target != CANVIEW_OTA_TARGET_COMM_STM ||
        img->signature != CANVIEW_OTA_IMAGE_MCUBOOT_P256 || img->abi != 1 || !img->release_sequence ||
        img->release_sequence > INT32_MAX || img->length < STM_IMAGE_MIN ||
        img->length > HEXCAN_STM_IMAGE_MAX || img->offset != HEXCAN_STM_CVOTA_OFFSET ||
        manifest.total_size != HEXCAN_STM_CVOTA_OFFSET + img->length ||
        manifest.peer.minimum > 1U || manifest.peer.maximum < 1U) { return false; }
    char version[CANVIEW_OTA_TEXT_BYTES];
    release_version(version, (uint32_t)img->release_sequence);
    if (strcmp(version, img->version) || strcmp(version, manifest.release)) { return false; }
    out->length = img->length;
    out->release = (uint32_t)img->release_sequence;
    memcpy(out->digest, img->sha256, sizeof(out->digest));
    return true;
}

bool hexcan_stm_image_verify(const uint8_t *native, size_t length, const uint8_t key[64],
                             hexcan_stm_image_info_t *out)
{
    if (!out) { return false; }
    *out = (hexcan_stm_image_info_t){0};
    if (!native || !key || length < STM_IMAGE_MIN || length > HEXCAN_STM_IMAGE_MAX) {
        return false;
    }
    const uint32_t body = le32(native + 12U);
    const uint32_t release = le32(native + 24U);
    const uint8_t *vectors = native + CANVIEW_OTA_STM_HEADER_BYTES;
    const uint32_t sp = le32(vectors), reset = le32(vectors + 4U);
    const uint8_t *d = vectors + STM_DESCRIPTOR_OFFSET;
    if (!release || release > INT32_MAX || body < STM_BODY_MIN || body > length - CANVIEW_OTA_STM_HEADER_BYTES ||
        sp != UINT32_C(0x20004000) || !(reset & 1U) || (reset & ~1U) < HEXCAN_STM_VECTOR_ADDR + STM_CODE_MIN ||
        (reset & ~1U) > HEXCAN_STM_VECTOR_ADDR + body - 2U ||
        memcmp(d, "HXG4APP3", 8) || le32(d + 8) != 0x473U || le32(d + 12) != 3U ||
        le32(d + 16) != release || le32(d + 20) != ~release || le32(d + 24) != HEXCAN_STM_VECTOR_ADDR ||
        le32(d + 28) != STM_DESCRIPTOR_SIZE) { return false; }
    canview_ota_image_t img = {
        .target=CANVIEW_OTA_TARGET_COMM_STM, .signature=CANVIEW_OTA_IMAGE_MCUBOOT_P256,
        .length=(uint32_t)length, .abi=1, .release_sequence=release
    };
    release_version(img.version, release);
    /* DER SubjectPublicKeyInfo prefix for an uncompressed secp256r1 public point. */
    uint8_t spki[91] = {
        0x30,0x59,0x30,0x13,0x06,0x07,0x2a,0x86,0x48,0xce,0x3d,0x02,0x01,
        0x06,0x08,0x2a,0x86,0x48,0xce,0x3d,0x03,0x01,0x07,0x03,0x42,0x00,0x04
    };
    memcpy(spki + sizeof(spki) - 64U, key, 64U);
    canview_ota_native_crypto_t crypto = {.context=(void *)key, .sha256=sha256, .verify=verify_digest};
    if (!hexcan_stm_sha256(spki, sizeof(spki), crypto.key_digest) ||
        !hexcan_stm_sha256(native, length, img.sha256) ||
        canview_ota_stm_image_check(native, length, &identity, &img, &crypto) != CANVIEW_OK) { return false; }
    *out = (hexcan_stm_image_info_t){.length=(uint32_t)length, .release=release, .body_size=body,
                                     .vector_addr=HEXCAN_STM_VECTOR_ADDR};
    memcpy(out->digest, img.sha256, sizeof(out->digest));
    return true;
}

bool hexcan_stm_image_body_digest(const uint8_t *native, size_t length,
                                  const hexcan_stm_image_info_t *info, uint8_t digest[32])
{
    if (!digest) { return false; }
    memset(digest, 0, 32);
    if (!native || !info || length < STM_IMAGE_MIN || length > HEXCAN_STM_IMAGE_MAX ||
        info->length != length || info->vector_addr != HEXCAN_STM_VECTOR_ADDR ||
        !info->release || info->release != le32(native + 24) ||
        info->body_size < STM_BODY_MIN || info->body_size != le32(native + 12) ||
        info->body_size > length - HEXCAN_STM_NATIVE_HEADER_BYTES - 176U - 88U) { return false; }
    return hexcan_stm_sha256(native + HEXCAN_STM_NATIVE_HEADER_BYTES, info->body_size, digest);
}

bool hexcan_stm_image_matches(const hexcan_stm_image_info_t *a, const hexcan_stm_image_info_t *b)
{
    return a && b && a->length && a->release && a->length == b->length && a->release == b->release &&
           memcmp(a->digest, b->digest, sizeof(a->digest)) == 0;
}
