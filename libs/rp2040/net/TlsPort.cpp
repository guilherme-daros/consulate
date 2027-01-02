// The random numbers of mbedTLS, from the RP2040's ring oscillator.

#include <cstddef>

#include "mbedtls/platform.h"
#include "rp2040/hal/System.hpp"

// mbedTLS hashes what it gets here into the seed of its own generator (HMAC_DRBG). It wants to hear that every bit is
// random and has no use for less; consulate_crypto_config.h says why that is good enough.
extern "C" int mbedtls_platform_get_entropy(psa_driver_get_entropy_flags_t flags, std::size_t* estimate_bits,
                                            unsigned char* out, std::size_t size) {
  if (flags != PSA_DRIVER_GET_ENTROPY_FLAGS_NONE) {
    return PSA_ERROR_NOT_SUPPORTED;
  }
  if (!rp2040::hal::System{}.random_bytes({out, size})) {
    return PSA_ERROR_INSUFFICIENT_ENTROPY;
  }
  *estimate_bits = size * 8u;
  return 0;
}
