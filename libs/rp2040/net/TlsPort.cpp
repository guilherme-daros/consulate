// The random numbers of mbedTLS, from the RP2040's ring oscillator.

#include <cstddef>

#include "mbedtls/entropy.h"
#include "rp2040/hal/System.hpp"

// mbedTLS hashes what it gets here into the seed of its own generator (HMAC_DRBG).
extern "C" int mbedtls_hardware_poll(void*, unsigned char* out, std::size_t size, std::size_t* written) {
  if (!rp2040::hal::System{}.random_bytes({out, size})) {
    return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
  }
  *written = size;
  return 0;
}
