#include "stm_stage.h"
#include "stm_floor.h"
#include "hexcan_stm_image.h"
#include "hexcan_watchdog.h"
#include "esp_partition.h"
#include "esp_rom_crc.h"
#include "sdkconfig.h"
#include <stddef.h>
#include <stdatomic.h>
#include <string.h>

/* Two banks per physical socket. Each contains
 * the signed prefix and native file; the authenticated envelope padding
 * is checked on input and omitted from flash. The commit record is last. */
enum { SECTOR = 4096, BANK = 0x20000, IMAGE_OFFSET = HEXCAN_STM_CVOTA_OFFSET, IMAGE_MAX = HEXCAN_STM_IMAGE_MAX,
       PREFIX_MAX = HEXCAN_STM_PREFIX_MAX, SELECTOR = 24, NATIVE_START = 2 * SECTOR };
typedef struct {
    uint32_t magic, generation, length, prefix_size;
    uint8_t uid[12], slot, reserved[3];
    stm_floor_t image;
    uint32_t crc;
} stage_record_t;
_Static_assert(sizeof(stage_record_t) == 72 && NATIVE_START + IMAGE_MAX <= BANK, "staging layout");
static const uint32_t stage_magic = 0x32535848U;
typedef bool (*install_fn)(const hexcan_stm_install_t *);
static _Atomic(install_fn) installer;

void hexcan_ota_set_stm_installer(bool (*install)(const hexcan_stm_install_t *))
{
    atomic_store(&installer, install);
}

static bool selectable(char slot, const uint8_t uid[12])
{
    if (!uid || (slot != 'A' && slot != 'B')) { return false; }
    bool nonzero = false, not_erased = false;
    for (size_t i = 0; i < 12; ++i) {
        nonzero |= uid[i] != 0;
        not_erased |= uid[i] != 0xff;
    }
    return nonzero && not_erased;
}

static int hex_value(char c)
{
    if (c >= '0' && c <= '9') { return c - '0'; }
    if (c >= 'a' && c <= 'f') { return 10 + c - 'a'; }
    if (c >= 'A' && c <= 'F') { return 10 + c - 'A'; }
    return -1;
}

static bool load_key(const char *source, uint8_t key[64])
{
    if (strlen(source) != 130 || source[0] != '0' || source[1] != '4') { return false; }
    for (size_t i = 0; i < 64; ++i) {
        int hi = hex_value(source[2 + 2*i]), lo = hex_value(source[3 + 2*i]);
        if (hi < 0 || lo < 0) { return false; }
        key[i] = (uint8_t)((hi << 4) | lo);
    }
    return true;
}

static bool load_roots(uint8_t manifest[64], uint8_t native[64])
{
    return load_key(CONFIG_HEXCAN_STM_MANIFEST_ROOT, manifest) &&
           load_key(CONFIG_HEXCAN_STM_NATIVE_ROOT, native) && memcmp(manifest, native, 64) != 0;
}

static const esp_partition_t *store(void)
{
    const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, 0x40, "stmstage");
    return p && p->size == 4 * BANK + 2 * SECTOR && p->erase_size == SECTOR ? p : NULL;
}

static bool read_exact(hexcan_stm_reader_t read, void *ctx, uint32_t offset, uint8_t *out, size_t n)
{
    while (n) {
        int got = read(ctx, offset, out, n);
        if (got <= 0 || (size_t)got > n) { return false; }
        offset += (uint32_t)got;
        out += got;
        n -= (size_t)got;
        hexcan_watchdog_feed();
    }
    return true;
}

static uint32_t checksum(const stage_record_t *r)
{
    return esp_rom_crc32_le(0, (const uint8_t *)r, offsetof(stage_record_t, crc));
}

static bool valid(const stage_record_t *r)
{
    return r->magic == stage_magic && r->generation && r->crc == checksum(r) &&
           selectable(r->slot, r->uid) && !r->reserved[0] && !r->reserved[1] && !r->reserved[2] &&
           r->image.release && r->length > 512 && r->length <= IMAGE_MAX &&
           r->prefix_size >= 88 && r->prefix_size <= PREFIX_MAX;
}

static uint32_t slot_base(char slot) { return slot == 'B' ? 2 * BANK : 0; }

static bool read_records(const esp_partition_t *p, char slot, stage_record_t out[2], int *latest)
{
    *latest = -1;
    for (int i = 0; i < 2; ++i) {
        if (esp_partition_read(p, slot_base(slot) + (uint32_t)i * BANK, &out[i], sizeof(out[i])) != ESP_OK) { return false; }
        if (out[i].slot != slot || !valid(&out[i])) { continue; }
        if (*latest >= 0 && out[*latest].generation == out[i].generation) { return false; }
        if (*latest < 0 || out[*latest].generation < out[i].generation) { *latest = i; }
    }
    return true;
}

typedef struct { const uint8_t *bytes; size_t size; } image_view_t;
static int image_read(void *ctx, uint32_t offset, uint8_t *data, size_t size)
{
    const image_view_t *v = ctx;
    if (!size || offset > v->size || size > v->size - offset) { return -1; }
    memcpy(data, v->bytes + offset, size);
    return (int)size;
}

static bool same_image(const stm_floor_t *a, const stm_floor_t *b)
{
    return a->release == b->release && !memcmp(a->digest, b->digest, sizeof(a->digest));
}

static bool permitted(const stm_floor_t *floor, const stm_floor_t *image)
{
    return image->release > floor->release || same_image(floor, image);
}

/* Verify read-back bytes using separate release keys before publishing any
 * commit or handing the selected slot to the UART owner. Repeat on resume. */
static bool apply_bank(const esp_partition_t *p, uint32_t base, const stage_record_t *r, bool commit, bool restore)
{
    uint8_t prefix[PREFIX_MAX], manifest_key[64], native_key[64];
    hexcan_stm_image_info_t outer, native;
    stm_floor_t floor;
    install_fn install = atomic_load(&installer);
    if (!install || !hexcan_stm_floor_read(r->uid, &floor) || !permitted(&floor, &r->image) ||
        esp_partition_read(p, base + SECTOR, prefix, r->prefix_size) != ESP_OK ||
        !load_roots(manifest_key, native_key) ||
        !hexcan_stm_image_open(prefix, r->prefix_size, manifest_key, &outer) || outer.length != r->length ||
        outer.release != r->image.release || memcmp(outer.digest, r->image.digest, sizeof(outer.digest))) { return false; }
    const void *data = NULL;
    esp_partition_mmap_handle_t mapping;
    if (esp_partition_mmap(p, base + NATIVE_START, r->length, ESP_PARTITION_MMAP_DATA, &data, &mapping) != ESP_OK) {
        return false;
    }
    uint8_t raw_digest[32];
    bool ok = hexcan_stm_image_verify(data, r->length, native_key, &native) &&
              hexcan_stm_image_matches(&outer, &native) &&
              hexcan_stm_image_body_digest(data, r->length, &native, raw_digest);
    if (ok && commit) { ok = esp_partition_write(p, base, r, sizeof(*r)) == ESP_OK; }
    if (ok) {
        image_view_t view = {.bytes=(const uint8_t *)data + HEXCAN_STM_NATIVE_HEADER_BYTES, .size=native.body_size};
        hexcan_stm_install_t job = {.slot=(char)r->slot, .length=native.body_size, .sequence=outer.release,
                                    .restore_confirmed=restore, .read=image_read, .context=&view};
        memcpy(job.uid, r->uid, sizeof(job.uid));
        memcpy(job.sha256, raw_digest, sizeof(job.sha256));
        hexcan_watchdog_feed();
        ok = install(&job) && hexcan_stm_floor_confirm(r->uid, &r->image);
    }
    esp_partition_munmap(mapping);
    return ok;
}

bool hexcan_stm_resume_stage(char slot, const uint8_t uid[12], bool restore)
{
    const esp_partition_t *p = store();
    stage_record_t records[2];
    stm_floor_t floor;
    int latest;
    if (!p || !atomic_load(&installer) || !selectable(slot, uid) ||
        !read_records(p, slot, records, &latest) || latest < 0 || !hexcan_stm_floor_read(uid, &floor)) {
        return false;
    }
    for (int attempt = 0; attempt < 2; ++attempt) {
        int bank = latest ^ attempt;
        const stage_record_t *r = &records[bank];
        if (valid(r) && r->slot == slot && !memcmp(r->uid, uid, 12) &&
            (!restore || same_image(&r->image, &floor))) {
            return apply_bank(p, slot_base(slot) + (uint32_t)bank * BANK, r, false, restore);
        }
    }
    return false;
}

bool hexcan_stm_receive_stage(uint32_t length, hexcan_stm_reader_t read, void *ctx)
{
    const esp_partition_t *p = store();
    uint8_t selector[SELECTOR - 8], prefix[PREFIX_MAX], chunk[1024], manifest_key[64], native_key[64];
    if (!atomic_load(&installer) || !read || !p || length <= SELECTOR + IMAGE_OFFSET || length > SELECTOR + IMAGE_OFFSET + IMAGE_MAX ||
        !read_exact(read, ctx, 8, selector, sizeof(selector)) ||
        !selectable((char)selector[0], selector + 4) || selector[1] || selector[2] || selector[3] ||
        !read_exact(read, ctx, SELECTOR, prefix, 24)) { return false; }
    uint32_t manifest = (uint32_t)prefix[12] | ((uint32_t)prefix[13] << 8) |
                        ((uint32_t)prefix[14] << 16) | ((uint32_t)prefix[15] << 24);
    if (!manifest || manifest > PREFIX_MAX - 88) { return false; }
    uint32_t plen = manifest + 88;
    hexcan_stm_image_info_t descriptor;
    if (!read_exact(read, ctx, SELECTOR + 24, prefix + 24, plen - 24) ||
        !load_roots(manifest_key, native_key) ||
        !hexcan_stm_image_open(prefix, plen, manifest_key, &descriptor) ||
        descriptor.length != length - SELECTOR - IMAGE_OFFSET) { return false; }
    stage_record_t records[2];
    int latest;
    char slot = (char)selector[0];
    stm_floor_t floor;
    if (!hexcan_stm_floor_read(selector + 4, &floor) || !read_records(p, slot, records, &latest) || (latest >= 0 && records[latest].generation == UINT32_MAX)) {
        return false;
    }
    stage_record_t r = {.magic=stage_magic, .generation=latest < 0 ? 1 : records[latest].generation + 1,
        .length=descriptor.length, .prefix_size=plen, .slot=selector[0]};
    memcpy(r.uid, selector + 4, sizeof(r.uid));
    r.image.release = descriptor.release;
    memcpy(r.image.digest, descriptor.digest, sizeof(r.image.digest));
    if (!permitted(&floor, &r.image)) { return false; }
    /* Retain the last confirmed file even across multiple interrupted or rejected offers. */
    int target = latest == 0 ? 1 : 0;
    for (int i = 0; i < 2; ++i) {
        int bank = latest < 0 ? i : (latest ^ i);
        if (!valid(&records[bank]) || records[bank].slot != slot) { continue; }
        stm_floor_t retained;
        if (!hexcan_stm_floor_read(records[bank].uid, &retained)) { return false; }
        if (same_image(&records[bank].image, &retained)) { target = bank ^ 1; break; }
    }
    uint32_t base = slot_base(slot) + (uint32_t)target * BANK;
    r.crc = checksum(&r);
    uint32_t used = (NATIVE_START + r.length + SECTOR - 1) / SECTOR * SECTOR;
    if (esp_partition_erase_range(p, base, used) != ESP_OK ||
        esp_partition_write(p, base + SECTOR, prefix, plen) != ESP_OK) { return false; }
    for (uint32_t offset = plen; offset < length - SELECTOR;) {
        bool padding = offset < IMAGE_OFFSET;
        size_t n = padding ? IMAGE_OFFSET - offset : length - SELECTOR - offset;
        if (n > sizeof(chunk)) { n = sizeof(chunk); }
        if (!read_exact(read, ctx, SELECTOR + offset, chunk, n)) { return false; }
        if (padding) {
            for (size_t i = 0; i < n; ++i) { if (chunk[i] != 0) { return false; } }
        } else if (esp_partition_write(p, base + NATIVE_START + offset - IMAGE_OFFSET, chunk, n) != ESP_OK) {
            return false;
        }
        offset += (uint32_t)n;
    }
    return apply_bank(p, base, &r, true, false);
}
