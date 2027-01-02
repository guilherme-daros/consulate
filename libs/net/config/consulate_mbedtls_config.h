#ifndef CONSULATE_MBEDTLS_CONFIG_H
#define CONSULATE_MBEDTLS_CONFIG_H

// mbedTLS's configuration: a client for TLS 1.2. See mbedtls_config.h in mbedTLS for the options, and
// consulate_crypto_config.h for the ciphers, the memory and the random numbers. C, because mbedTLS is.

#define MBEDTLS_SSL_TLS_C
#define MBEDTLS_SSL_CLI_C
#define MBEDTLS_SSL_PROTO_TLS1_2
#define MBEDTLS_SSL_SERVER_NAME_INDICATION
#define MBEDTLS_SSL_EXTENDED_MASTER_SECRET
#define MBEDTLS_KEY_EXCHANGE_ECDHE_ECDSA_ENABLED
#define MBEDTLS_KEY_EXCHANGE_ECDHE_RSA_ENABLED
// A server may send this much at a time, and most do not let a client ask for less.
#define MBEDTLS_SSL_IN_CONTENT_LEN 16384
#define MBEDTLS_SSL_OUT_CONTENT_LEN 2048

#define MBEDTLS_X509_USE_C
#define MBEDTLS_X509_CRT_PARSE_C
#define MBEDTLS_X509_REMOVE_INFO

// The other side of the host tests.
#ifdef CONSULATE_TLS_TEST_SERVER
#define MBEDTLS_SSL_SRV_C
#endif

#endif
