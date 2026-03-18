#include "aes.h"
#include "hls2mp4.h"

#include <mbedtls/aes.h>
#include <string.h>

int aes128_cbc_decrypt(uint8_t *data, size_t size,
                       const uint8_t key[16], const uint8_t iv[16])
{
    if (!data || !key || !iv)
        return HLS2MP4_ERR_DECRYPT;

    if (size == 0)
        return HLS2MP4_OK;

    if (size % 16 != 0)
        return HLS2MP4_ERR_DECRYPT;

    mbedtls_aes_context ctx;
    mbedtls_aes_init(&ctx);

    int ret = mbedtls_aes_setkey_dec(&ctx, key, 128);
    if (ret != 0) {
        mbedtls_aes_free(&ctx);
        return HLS2MP4_ERR_DECRYPT;
    }

    /* mbedtls modifies the IV in place, so make a copy */
    uint8_t iv_copy[16];
    memcpy(iv_copy, iv, 16);

    ret = mbedtls_aes_crypt_cbc(&ctx, MBEDTLS_AES_DECRYPT, size, iv_copy, data, data);
    mbedtls_aes_free(&ctx);

    if (ret != 0)
        return HLS2MP4_ERR_DECRYPT;

    /* Strip PKCS#7 padding */
    if (size > 0) {
        uint8_t pad = data[size - 1];
        if (pad == 0 || pad > 16)
            return HLS2MP4_ERR_DECRYPT;

        /* Verify padding bytes */
        for (uint8_t i = 0; i < pad; i++) {
            if (data[size - 1 - i] != pad)
                return HLS2MP4_ERR_DECRYPT;
        }
        /* Zero out padding (caller can use size - pad as actual length) */
        /* Note: we don't change size here since it's passed by value.
           The caller should track the unpadded size via:
           actual_size = size - data[size - 1]
           We'll leave padding in place but it's after the real data. */
    }

    return HLS2MP4_OK;
}
