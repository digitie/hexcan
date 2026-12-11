#include "crypto.h"
#include "psa/crypto.h"
#include <string.h>

bool hexcan_stm_sha256(const uint8_t *bytes, size_t size, uint8_t hash[32])
{
    size_t written = 0;
    return bytes && hash && psa_crypto_init() == PSA_SUCCESS &&
           psa_hash_compute(PSA_ALG_SHA_256, bytes, size, hash, 32, &written) == PSA_SUCCESS && written == 32;
}

bool hexcan_stm_verify_digest(const uint8_t key[64], const uint8_t digest[32], const uint8_t signature[64])
{
    if (!key || !digest || !signature || psa_crypto_init() != PSA_SUCCESS) { return false; }
    const psa_algorithm_t algorithm = PSA_ALG_ECDSA(PSA_ALG_SHA_256);
    uint8_t point[65] = {4};
    memcpy(point + 1, key, 64);
    psa_key_attributes_t attrs = PSA_KEY_ATTRIBUTES_INIT;
    mbedtls_svc_key_id_t handle = MBEDTLS_SVC_KEY_ID_INIT;
    psa_set_key_type(&attrs, PSA_KEY_TYPE_ECC_PUBLIC_KEY(PSA_ECC_FAMILY_SECP_R1));
    psa_set_key_bits(&attrs, 256);
    psa_set_key_usage_flags(&attrs, PSA_KEY_USAGE_VERIFY_HASH);
    psa_set_key_algorithm(&attrs, algorithm);
    psa_status_t ok = psa_import_key(&attrs, point, sizeof(point), &handle);
    psa_reset_key_attributes(&attrs);
    if (ok != PSA_SUCCESS) { return false; }
    ok = psa_verify_hash(handle, algorithm, digest, 32, signature, 64);
    return psa_destroy_key(handle) == PSA_SUCCESS && ok == PSA_SUCCESS;
}
