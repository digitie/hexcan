#include "stm_floor.h"
#include "nvs_flash.h"
#include <string.h>

/* Split the complete 96-bit UID across namespace and key, within NVS's
 * 15-character limit on each. This avoids a truncated or hashed identity. */
static void name(char name[14], char prefix, const uint8_t id[6])
{
    static const char digits[] = "0123456789abcdef";
    name[0] = prefix;
    for (size_t i = 0; i < 6; ++i) {
        name[1 + 2*i] = digits[id[i] >> 4];
        name[2 + 2*i] = digits[id[i] & 15];
    }
    name[13] = 0;
}

bool hexcan_stm_floor_read(const uint8_t uid[12], stm_floor_t *out)
{
    *out = (stm_floor_t){0};
    char space[14], key[14];
    name(space, 's', uid);
    name(key, 'u', uid + 6);
    nvs_handle_t h;
    if (nvs_flash_init() != ESP_OK) { return false; }
    esp_err_t err = nvs_open(space, NVS_READONLY, &h);
    if (err == ESP_ERR_NVS_NOT_FOUND) { return true; }
    if (err != ESP_OK) { return false; }
    size_t n = sizeof(*out);
    err = nvs_get_blob(h, key, out, &n);
    nvs_close(h);
    if (err == ESP_ERR_NVS_NOT_FOUND) { *out = (stm_floor_t){0}; return true; }
    return err == ESP_OK && n == sizeof(*out) && out->release;
}

bool hexcan_stm_floor_confirm(const uint8_t uid[12], const stm_floor_t *verified)
{
    stm_floor_t prior;
    if (!verified->release || !hexcan_stm_floor_read(uid, &prior) || verified->release < prior.release) {
        return false;
    }
    if (prior.release == verified->release) {
        return memcmp(prior.digest, verified->digest, sizeof(prior.digest)) == 0;
    }
    char space[14], key[14];
    name(space, 's', uid);
    name(key, 'u', uid + 6);
    nvs_handle_t h;
    if (nvs_open(space, NVS_READWRITE, &h) != ESP_OK) { return false; }
    esp_err_t err = nvs_set_blob(h, key, verified, sizeof(*verified));
    if (err == ESP_OK) { err = nvs_commit(h); }
    nvs_close(h);
    return err == ESP_OK;
}
