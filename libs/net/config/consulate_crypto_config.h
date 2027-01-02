#ifndef CONSULATE_CRYPTO_CONFIG_H
#define CONSULATE_CRYPTO_CONFIG_H

// The configuration of TF-PSA-Crypto, the part of mbedTLS that calculates: the ciphers that web servers use today. See
// psa/crypto_config.h in it for the options. C, because mbedTLS is.

// All memory is in the block that Tls.cpp gives it; nothing uses malloc().
#define MBEDTLS_PLATFORM_C
#define MBEDTLS_PLATFORM_MEMORY
#define MBEDTLS_PLATFORM_NO_STD_FUNCTIONS
#define MBEDTLS_MEMORY_BUFFER_ALLOC_C
#define MBEDTLS_MEMORY_ALIGN_MULTIPLE 8
#define MBEDTLS_PLATFORM_SNPRINTF_MACRO(...) (-1)  // there is none; only what shows certificates would use it
#define MBEDTLS_PLATFORM_EXIT_MACRO(code) __builtin_trap()

// Random numbers come from mbedtls_platform_get_entropy(), which the program provides. Its bytes are not perfectly
// random, but it is asked for 128 of them for each seed of the generator, four times as many as needed. HMAC_DRBG,
// because mbedTLS warns that the time CTR_DRBG takes may give away its key.
#define MBEDTLS_PSA_CRYPTO_C
#define MBEDTLS_PSA_DRIVER_GET_ENTROPY
#define MBEDTLS_HMAC_DRBG_C
#define MBEDTLS_PSA_CRYPTO_RNG_HASH PSA_ALG_SHA_256
#define MBEDTLS_PSA_KEY_SLOT_COUNT 8  // keys at the same time
// Without it, each call copies what it reads and writes, in case another process changes it meanwhile. There is none,
// and no room for two more records of 16 KB.
#define MBEDTLS_PSA_ASSUME_EXCLUSIVE_BUFFERS

// The time that AES and GCM take depends on the key and the data, more so with tables in flash. ChaCha20 has no such
// weakness and is what the client asks for first, but the server decides.
#define PSA_WANT_KEY_TYPE_AES 1
#define PSA_WANT_ALG_GCM 1
#define MBEDTLS_AES_ROM_TABLES
#define MBEDTLS_AES_FEWER_TABLES
#define PSA_WANT_KEY_TYPE_CHACHA20 1
#define PSA_WANT_ALG_CHACHA20_POLY1305 1

#define PSA_WANT_ALG_SHA_256 1
#define PSA_WANT_ALG_SHA_384 1
#define PSA_WANT_ALG_SHA_512 1
#define PSA_WANT_ALG_HMAC 1
#define PSA_WANT_KEY_TYPE_HMAC 1
#define PSA_WANT_ALG_TLS12_PRF 1
#define PSA_WANT_KEY_TYPE_DERIVE 1

#define MBEDTLS_HAVE_ASM
#define PSA_WANT_ECC_SECP_R1_256 1
#define PSA_WANT_ECC_SECP_R1_384 1
#define PSA_WANT_ALG_ECDH 1
#define PSA_WANT_ALG_ECDSA 1
#define PSA_WANT_KEY_TYPE_ECC_PUBLIC_KEY 1
#define PSA_WANT_KEY_TYPE_ECC_KEY_PAIR_BASIC 1
#define PSA_WANT_KEY_TYPE_ECC_KEY_PAIR_GENERATE 1
#define MBEDTLS_ECP_NIST_OPTIM
#define MBEDTLS_ECP_RESTARTABLE  // the check of a signature is done in slices
#define PSA_WANT_ALG_RSA_PKCS1V15_SIGN 1
#define PSA_WANT_KEY_TYPE_RSA_PUBLIC_KEY 1
// There are no private RSA keys here, but without this mbedTLS does not tell the server that it can check RSA
// signatures.
#define PSA_WANT_KEY_TYPE_RSA_KEY_PAIR_BASIC 1

#define MBEDTLS_ASN1_PARSE_C
#define MBEDTLS_ASN1_WRITE_C
#define MBEDTLS_MD_C
#define MBEDTLS_PK_C
#define MBEDTLS_PK_PARSE_C

// The other side of the host tests, which has private keys.
#ifdef CONSULATE_TLS_TEST_SERVER
#define PSA_WANT_KEY_TYPE_ECC_KEY_PAIR_IMPORT 1
#define PSA_WANT_KEY_TYPE_ECC_KEY_PAIR_EXPORT 1
#define PSA_WANT_KEY_TYPE_RSA_KEY_PAIR_IMPORT 1
#define PSA_WANT_KEY_TYPE_RSA_KEY_PAIR_EXPORT 1
#endif

#endif
