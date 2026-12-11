/* Run the production Controller parser with a host OpenSSL crypto provider. */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "hexcan_stm_image.h"
#include "crypto.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint8_t data[HEXCAN_STM_CVOTA_OFFSET + HEXCAN_STM_IMAGE_MAX + 1U];

static void read_keys(const char *profile, uint8_t manifest_key[64], uint8_t native_key[64])
{
    FILE *file = fopen(profile, "r");
    assert(file);
    const char *names[] = {"MANIFEST", "NATIVE"};
    uint8_t *keys[] = {manifest_key, native_key};
    for (unsigned k = 0; k < 2; ++k) {
        char line[196], prefix[40];
        int n = snprintf(prefix, sizeof(prefix), "CONFIG_HEXCAN_STM_%s_ROOT=\"04", names[k]);
        assert(n > 0 && (size_t)n < sizeof(prefix) && fgets(line, sizeof(line), file));
        assert(!strncmp(line, prefix, (size_t)n) && strlen(line) >= (size_t)n + 129);
        for (unsigned i = 0; i < 64; ++i) {
            unsigned x;
            assert(sscanf(line + n + 2*i, "%2x", &x) == 1);
            keys[k][i] = (uint8_t)x;
        }
        assert(line[n + 128] == '"');
    }
    assert(fclose(file) == 0 && memcmp(manifest_key, native_key, 64));
}

int main(int argc, char **argv)
{
    assert(argc == 3 || argc == 4);
    uint8_t hexcan_stm_manifest_key[64], hexcan_stm_native_key[64];
    read_keys(argv[2], hexcan_stm_manifest_key, hexcan_stm_native_key);
    FILE *file = fopen(argv[1], "rb");
    assert(file);
    size_t size = fread(data, 1, sizeof(data), file);
    assert(!ferror(file) && fclose(file) == 0 && size > HEXCAN_STM_CVOTA_OFFSET && size < sizeof(data));
    assert(!memcmp(data, "CVOTA002", 8));
    uint32_t manifest = (uint32_t)data[12] | (uint32_t)data[13] << 8 |
                        (uint32_t)data[14] << 16 | (uint32_t)data[15] << 24;
    assert(manifest <= HEXCAN_STM_PREFIX_MAX - 24U - 64U);
    size_t prefix = 24U + manifest + 64U;
    uint8_t *native = data + HEXCAN_STM_CVOTA_OFFSET;
    size_t len = size - HEXCAN_STM_CVOTA_OFFSET;
    hexcan_stm_image_info_t opened, verified, invalid;
    if (argc == 4) {
        bool wrong_product = !strcmp(argv[3], "reject");
        assert(wrong_product || !strcmp(argv[3], "reject-body"));
        assert(hexcan_stm_image_open(data, prefix, hexcan_stm_manifest_key, &opened) == !wrong_product);
        assert(!hexcan_stm_image_verify(native, len, hexcan_stm_native_key, &verified));
        return 0;
    }
    assert(hexcan_stm_image_open(data, prefix, hexcan_stm_manifest_key, &opened));
    assert(hexcan_stm_image_verify(native, len, hexcan_stm_native_key, &verified));
    assert(verified.vector_addr == HEXCAN_STM_VECTOR_ADDR && hexcan_stm_image_matches(&opened, &verified));
    uint8_t raw[32], expected[32];
    assert(hexcan_stm_image_body_digest(native, len, &verified, raw));
    assert(hexcan_stm_sha256(native + HEXCAN_STM_NATIVE_HEADER_BYTES, verified.body_size, expected));
    assert(!memcmp(raw, expected, 32) && memcmp(raw, verified.digest, 32));
    assert(!hexcan_stm_image_body_digest(native, len, &opened, raw));
    assert(!hexcan_stm_image_open(data, prefix-1, hexcan_stm_manifest_key, &invalid));
    assert(!hexcan_stm_image_open(data, prefix, hexcan_stm_native_key, &invalid));
    assert(!hexcan_stm_image_verify(native, len, hexcan_stm_manifest_key, &invalid));
    assert(!hexcan_stm_image_verify(native, len-1, hexcan_stm_native_key, &invalid));
    assert(!hexcan_stm_image_verify(native, len+1, hexcan_stm_native_key, &invalid));
    assert(!hexcan_stm_image_verify(native, HEXCAN_STM_IMAGE_MAX+1, hexcan_stm_native_key, &invalid));
    data[prefix-1] ^= 1;
    assert(!hexcan_stm_image_open(data, prefix, hexcan_stm_manifest_key, &invalid));
    assert(!hexcan_stm_image_matches(&invalid, &verified));
    const size_t positions[] = {0, 12, 24, 512, 516, 520, len-1};
    for (size_t i = 0; i < sizeof(positions)/sizeof(positions[0]); ++i) {
        native[positions[i]] ^= 1;
        assert(!hexcan_stm_image_verify(native, len, hexcan_stm_native_key, &invalid));
        native[positions[i]] ^= 1;
    }
    opened.digest[0] ^= 1;
    assert(!hexcan_stm_image_matches(&opened, &verified));
    printf("verified release %u native=%u body=%u sha256=",
           (unsigned)verified.release, (unsigned)verified.length, (unsigned)verified.body_size);
    for (size_t i = 0; i < sizeof(expected); ++i) { printf("%02x", (unsigned)expected[i]); }
    puts("; wrong keys, tamper and bounds rejected");
    return 0;
}
