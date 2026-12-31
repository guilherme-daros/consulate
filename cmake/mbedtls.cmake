# Upstream mbedTLS with our configuration (libs/net/config/) and net::TlsSocket on top, for the firmware and for the host
# tests. The program provides mbedtls_hardware_poll(). 3.6 is the branch with long-term support.
set(MBEDTLS_DIR "" CACHE PATH "Optional path to a local upstream mbedTLS checkout")

# consulate_add_tls(<library> <library of consulate_add_lwip> [<source>...])
function(consulate_add_tls TARGET NET_LIBRARY)
  if(MBEDTLS_DIR)
    set(MBEDTLS_SOURCE_DIR "${MBEDTLS_DIR}")
  else()
    include(FetchContent)
    FetchContent_Declare(
      mbedtls
      URL https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.8/mbedtls-3.6.8.tar.bz2
      URL_HASH SHA256=bc54b818e87f49c0b3281dd85d24adaede0e63b4e822e3fbd49c005a38b9595b
      DOWNLOAD_EXTRACT_TIMESTAMP TRUE
      SOURCE_SUBDIR none  # its own CMakeLists.txt builds far more
    )
    FetchContent_MakeAvailable(mbedtls)
    set(MBEDTLS_SOURCE_DIR "${mbedtls_SOURCE_DIR}")
  endif()

  set(NET_DIR "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../libs/net")
  set(SOURCES aes asn1parse asn1write bignum bignum_core bignum_mod bignum_mod_raw block_cipher chacha20 chachapoly
              cipher cipher_wrap constant_time ctr_drbg ecdh ecdsa ecp ecp_curves entropy gcm md memory_buffer_alloc
              oid pk pk_ecc pk_wrap pkparse platform platform_util poly1305 rsa rsa_alt_helpers sha256 sha512
              ssl_ciphersuites ssl_client ssl_msg ssl_tls ssl_tls12_client ssl_tls12_server x509 x509_crt)
  list(TRANSFORM SOURCES PREPEND "${MBEDTLS_SOURCE_DIR}/library/")
  list(TRANSFORM SOURCES APPEND ".c")
  add_library(${TARGET} STATIC ${SOURCES} "${NET_DIR}/Tls.cpp" ${ARGN})
  target_include_directories(${TARGET} PRIVATE "${NET_DIR}/config")
  target_include_directories(${TARGET} SYSTEM PRIVATE "${MBEDTLS_SOURCE_DIR}/include")
  target_compile_definitions(${TARGET} PRIVATE MBEDTLS_CONFIG_FILE="consulate_mbedtls_config.h")
  target_link_libraries(${TARGET} PUBLIC ${NET_LIBRARY})
  target_compile_options(${TARGET} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic;-Werror>)
endfunction()
