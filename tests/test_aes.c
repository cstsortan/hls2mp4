#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mbedtls/aes.h>
#include "../src/aes.h"

#define ASSERT(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL: %s (line %d): %s\n", msg, __LINE__, #cond); \
        failures++; \
    } \
} while(0)

static int test_encrypt_decrypt(void)
{
    int failures = 0;

    /* Known plaintext: 32 bytes (2 AES blocks) */
    const uint8_t plaintext[32] = {
        'H','e','l','l','o',' ','W','o','r','l','d','!','!','!','!','!',
        'T','h','i','s',' ','i','s',' ','a',' ','t','e','s','t','.','\0'
    };

    const uint8_t key[16] = {
        0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,
        0x09,0x0A,0x0B,0x0C,0x0D,0x0E,0x0F,0x10
    };

    const uint8_t iv[16] = {
        0xA0,0xA1,0xA2,0xA3,0xA4,0xA5,0xA6,0xA7,
        0xA8,0xA9,0xAA,0xAB,0xAC,0xAD,0xAE,0xAF
    };

    /* Add PKCS#7 padding (32 bytes -> need 16 bytes of padding = 48 bytes total) */
    uint8_t padded[48];
    memcpy(padded, plaintext, 32);
    memset(padded + 32, 16, 16); /* PKCS#7 padding: 16 bytes of value 16 */

    /* Encrypt using mbedTLS directly */
    uint8_t ciphertext[48];
    memcpy(ciphertext, padded, 48);

    mbedtls_aes_context ctx;
    mbedtls_aes_init(&ctx);
    mbedtls_aes_setkey_enc(&ctx, key, 128);

    uint8_t iv_copy[16];
    memcpy(iv_copy, iv, 16);
    mbedtls_aes_crypt_cbc(&ctx, MBEDTLS_AES_ENCRYPT, 48, iv_copy, padded, ciphertext);
    mbedtls_aes_free(&ctx);

    /* Now decrypt using our wrapper */
    uint8_t decrypted[48];
    memcpy(decrypted, ciphertext, 48);

    int ret = aes128_cbc_decrypt(decrypted, 48, key, iv);
    ASSERT(ret == 0, "decrypt should succeed");

    /* After decryption, the first 32 bytes should match plaintext.
       The last 16 bytes contain PKCS#7 padding (value 16). */
    ASSERT(memcmp(decrypted, plaintext, 32) == 0, "decrypted data should match plaintext");

    /* Verify padding is intact */
    uint8_t pad_val = decrypted[47];
    ASSERT(pad_val == 16, "PKCS#7 padding value should be 16");

    return failures;
}

static int test_invalid_size(void)
{
    int failures = 0;

    uint8_t data[15] = {0};
    uint8_t key[16] = {0};
    uint8_t iv[16] = {0};

    int ret = aes128_cbc_decrypt(data, 15, key, iv);
    ASSERT(ret != 0, "should fail on non-multiple-of-16 size");

    return failures;
}

static int test_null_args(void)
{
    int failures = 0;
    uint8_t key[16] = {0};
    uint8_t iv[16] = {0};

    ASSERT(aes128_cbc_decrypt(NULL, 16, key, iv) != 0, "should fail on NULL data");

    uint8_t data[16] = {0};
    ASSERT(aes128_cbc_decrypt(data, 16, NULL, iv) != 0, "should fail on NULL key");
    ASSERT(aes128_cbc_decrypt(data, 16, key, NULL) != 0, "should fail on NULL iv");

    return failures;
}

int main(void)
{
    int failures = 0;

    printf("Running AES tests...\n");

    failures += test_encrypt_decrypt();
    failures += test_invalid_size();
    failures += test_null_args();

    if (failures == 0) {
        printf("All AES tests passed!\n");
    } else {
        printf("%d AES test(s) FAILED.\n", failures);
    }

    return failures ? 1 : 0;
}
