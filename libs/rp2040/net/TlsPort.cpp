// The random numbers of mbedTLS, from the RP2040's ring oscillator.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "rp2040/hal/System.hpp"

// mbedTLS hashes what it gets here into the seed of its own generator (CTR_DRBG). Fails if the oscillator is stuck: two
// equal numbers in a row come once in four billion times otherwise.
extern "C" int mbedtls_hardware_poll(void*, unsigned char* out, std::size_t size, std::size_t* written) {
  constexpr auto kFailed = -0x003C;  // MBEDTLS_ERR_ENTROPY_SOURCE_FAILED
  const auto system = rp2040::hal::System{};
  auto last = system.random_u32();
  for (*written = 0u; *written < size;) {
    const auto word = system.random_u32();
    if (word == last) {
      return kFailed;
    }
    last = word;
    const auto count = std::min(sizeof word, size - *written);
    std::memcpy(out + *written, &word, count);
    *written += count;
  }
  return 0;
}
