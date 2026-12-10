/* OpenSSL host provider. The Controller uses ESP-IDF PSA Crypto. */
#include "crypto.h"
#include <openssl/bn.h>
#include <openssl/core_names.h>
#include <openssl/ec.h>
#include <openssl/evp.h>
#include <openssl/params.h>
#include <string.h>

bool hexcan_stm_sha256(const uint8_t *data, size_t size, uint8_t digest[32])
{
    unsigned n = 0;
    return EVP_Digest(data, size, digest, &n, EVP_sha256(), NULL) == 1 && n == 32;
}

bool hexcan_stm_verify_digest(const uint8_t xy[64], const uint8_t digest[32], const uint8_t sig[64])
{
    uint8_t point[65] = {4};
    memcpy(point + 1, xy, 64);
    char group[] = "prime256v1";
    OSSL_PARAM params[] = {
        OSSL_PARAM_construct_utf8_string(OSSL_PKEY_PARAM_GROUP_NAME, group, 0),
        OSSL_PARAM_construct_octet_string(OSSL_PKEY_PARAM_PUB_KEY, point, sizeof(point)),
        OSSL_PARAM_construct_end()
    };
    EVP_PKEY_CTX *import = EVP_PKEY_CTX_new_from_name(NULL, "EC", NULL);
    EVP_PKEY *key = NULL;
    EVP_PKEY_CTX *verify = NULL;
    ECDSA_SIG *signature = ECDSA_SIG_new();
    BIGNUM *r = BN_bin2bn(sig, 32, NULL), *s = BN_bin2bn(sig + 32, 32, NULL);
    bool ok = false;
    if (import && signature && r && s && ECDSA_SIG_set0(signature, r, s) == 1) {
        r = s = NULL; /* The ECDSA_SIG owns both integers. */
        uint8_t bytes[72], *cursor = bytes;
        int n = i2d_ECDSA_SIG(signature, &cursor);
        if (n > 0 && (size_t)n <= sizeof(bytes) && EVP_PKEY_fromdata_init(import) == 1 &&
            EVP_PKEY_fromdata(import, &key, EVP_PKEY_PUBLIC_KEY, params) == 1) {
            verify = EVP_PKEY_CTX_new(key, NULL);
            ok = verify && EVP_PKEY_verify_init(verify) == 1 &&
                 EVP_PKEY_CTX_set_signature_md(verify, EVP_sha256()) == 1 &&
                 EVP_PKEY_verify(verify, bytes, (size_t)n, digest, 32) == 1;
        }
    }
    BN_free(r); BN_free(s); ECDSA_SIG_free(signature);
    EVP_PKEY_CTX_free(verify); EVP_PKEY_free(key); EVP_PKEY_CTX_free(import);
    return ok;
}
