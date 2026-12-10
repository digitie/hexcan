#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define HEXCAN_STM_BOARD "hexcan-addon-stm32g473ce"
#define HEXCAN_STM_LAYOUT "g473-512k-rom-v1"
#define HEXCAN_STM_VECTOR_ADDR UINT32_C(0x08000000)
#define HEXCAN_STM_NATIVE_HEADER_BYTES 512U
#define HEXCAN_STM_IMAGE_MAX UINT32_C(122880)
#define HEXCAN_STM_PREFIX_MAX 512U
#define HEXCAN_STM_CVOTA_OFFSET UINT32_C(65536)

typedef struct {
    uint32_t length, release, body_size, vector_addr;
    uint8_t digest[32]; /* SHA-256 of the complete MCUboot image, including signature TLVs. */
} hexcan_stm_image_info_t;

/** Check the canonical CVOTA002 signed prefix against this product. Keys are trusted P-256 X||Y.
 *  A successful prefix supplies length, release and digest. No flash action is performed. */
bool hexcan_stm_image_open(const uint8_t *prefix, size_t length, const uint8_t key[64],
                           hexcan_stm_image_info_t *out);
/** Check the complete, immutable, exact-length native image with the distinct native signing root. */
bool hexcan_stm_image_verify(const uint8_t *native, size_t length, const uint8_t key[64],
                             hexcan_stm_image_info_t *out);
/** Hash the ROM-programmable body, using the successful verification of the same immutable native buffer. */
bool hexcan_stm_image_body_digest(const uint8_t *native, size_t length,
                                  const hexcan_stm_image_info_t *info, uint8_t digest[32]);
/** Bind two successful checks (outer manifest and native image) before staging or activation. */
bool hexcan_stm_image_matches(const hexcan_stm_image_info_t *manifest, const hexcan_stm_image_info_t *native);
