/*
 * AES-128-CBC decryption using Apple CommonCrypto.
 * Used on iOS and macOS instead of mbedTLS to avoid vendoring dependencies.
 */
#if defined(__APPLE__)

#include "aes.h"
#include "hls2mp4.h"

#include <CommonCrypto/CommonCryptor.h>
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

    /* CommonCrypto with kCCOptionPKCS7Padding removed (we handle padding).
       Use raw CBC with no padding — CCCrypt with explicit 0 padding option. */
    size_t out_len = 0;
    CCCryptorStatus status = CCCrypt(
        kCCDecrypt,
        kCCAlgorithmAES128,
        0,                /* no padding — we do PKCS#7 ourselves */
        key, kCCKeySizeAES128,
        iv,
        data, size,
        data, size,       /* decrypt in-place */
        &out_len
    );

    if (status != kCCSuccess)
        return HLS2MP4_ERR_DECRYPT;

    /* Strip PKCS#7 padding */
    if (size > 0) {
        uint8_t pad = data[size - 1];
        if (pad == 0 || pad > 16)
            return HLS2MP4_ERR_DECRYPT;

        for (uint8_t i = 0; i < pad; i++) {
            if (data[size - 1 - i] != pad)
                return HLS2MP4_ERR_DECRYPT;
        }
    }

    return HLS2MP4_OK;
}

#endif /* __APPLE__ */
