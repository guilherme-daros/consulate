# Upstream mbedTLS with our configuration (libs/net/config/) and net::TlsSocket on top, for the firmware and for the host
# tests. The program provides mbedtls_platform_get_entropy(). 4.1 is supported until March 2029.
set(MBEDTLS_DIR "" CACHE PATH "Optional path to a local upstream mbedTLS checkout, with its submodules")

# Adds mbedTLS to a library: consulate_add_mbedtls(<library>)
function(consulate_add_mbedtls TARGET)
  if(MBEDTLS_DIR)
    set(MBEDTLS_SOURCE_DIR "${MBEDTLS_DIR}")
  else()
    include(FetchContent)
    FetchContent_Declare(
      mbedtls
      URL https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-4.1.2/mbedtls-4.1.2.tar.bz2
      URL_HASH SHA256=392215e5e4846df04e2f4c4516079303bd73edde837d8f3e68fb4d4d7ddf0126
      DOWNLOAD_EXTRACT_TIMESTAMP TRUE
      SOURCE_SUBDIR none  # its own CMakeLists.txt builds far more
    )
    FetchContent_MakeAvailable(mbedtls)
    set(MBEDTLS_SOURCE_DIR "${mbedtls_SOURCE_DIR}")
  endif()

  set(CRYPTO_DIR "${MBEDTLS_SOURCE_DIR}/tf-psa-crypto")
  set(TLS_SOURCES ssl_ciphersuites ssl_client ssl_msg ssl_tls ssl_tls12_client ssl_tls12_server x509 x509_crt x509_oid)
  list(TRANSFORM TLS_SOURCES PREPEND "${MBEDTLS_SOURCE_DIR}/library/")
  set(CRYPTO_SOURCES
      core/psa_crypto core/psa_crypto_client core/psa_crypto_driver_wrappers_no_static core/psa_crypto_random
      core/psa_crypto_slot_management core/psa_util
      extras/md extras/pk extras/pk_ecc extras/pk_rsa extras/pk_wrap extras/pkparse
      platform/memory_buffer_alloc platform/platform platform/platform_util
      utilities/asn1parse utilities/asn1write utilities/constant_time utilities/oid)
  set(BUILTIN_SOURCES
      aes bignum bignum_core bignum_mod bignum_mod_raw block_cipher chacha20 chachapoly cipher cipher_wrap ecdsa ecp
      ecp_curves entropy entropy_poll gcm hmac_drbg poly1305 psa_crypto_aead psa_crypto_cipher psa_crypto_ecp
      psa_crypto_hash psa_crypto_mac psa_crypto_rsa psa_util_internal rsa rsa_alt_helpers sha256 sha512)
  list(TRANSFORM BUILTIN_SOURCES PREPEND "drivers/builtin/src/")
  list(APPEND CRYPTO_SOURCES ${BUILTIN_SOURCES})
  list(TRANSFORM CRYPTO_SOURCES PREPEND "${CRYPTO_DIR}/")
  set(SOURCES ${TLS_SOURCES} ${CRYPTO_SOURCES})
  list(TRANSFORM SOURCES APPEND ".c")
  # Its files include each other's private headers. A program has no use for those.
  set_source_files_properties(${SOURCES} PROPERTIES INCLUDE_DIRECTORIES
    "${MBEDTLS_SOURCE_DIR}/library;${CRYPTO_DIR}/core;${CRYPTO_DIR}/dispatch;${CRYPTO_DIR}/drivers/builtin/src;${CRYPTO_DIR}/extras;${CRYPTO_DIR}/platform;${CRYPTO_DIR}/utilities")

  target_sources(${TARGET} PRIVATE ${SOURCES})
  target_include_directories(${TARGET} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../libs/net/config")
  target_include_directories(${TARGET} SYSTEM PRIVATE
    "${MBEDTLS_SOURCE_DIR}/include" "${CRYPTO_DIR}/include" "${CRYPTO_DIR}/drivers/builtin/include")
  target_compile_definitions(${TARGET} PRIVATE
    MBEDTLS_CONFIG_FILE="consulate_mbedtls_config.h" TF_PSA_CRYPTO_CONFIG_FILE="consulate_crypto_config.h")
  target_compile_options(${TARGET} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic;-Werror>)
endfunction()

# consulate_add_tls(<library> <library of consulate_add_lwip> [<source>...])
function(consulate_add_tls TARGET NET_LIBRARY)
  add_library(${TARGET} STATIC "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../libs/net/Tls.cpp" ${ARGN})
  consulate_add_mbedtls(${TARGET})
  target_link_libraries(${TARGET} PUBLIC ${NET_LIBRARY})
endfunction()
