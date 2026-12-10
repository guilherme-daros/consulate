#include <cstddef>
#include <cstdint>

// Minimal freestanding C++ runtime support for bare-metal RP2040 (-nostdlib).

extern "C" {

void* __dso_handle = nullptr;

void __cxa_pure_virtual() {
  while (true) {
    asm volatile("bkpt #0");
  }
}

void* memcpy(void* dst, const void* src, std::size_t n) {
  auto* d = static_cast<std::uint8_t*>(dst);
  const auto* s = static_cast<const std::uint8_t*>(src);
  for (std::size_t i = 0; i < n; ++i) {
    d[i] = s[i];
  }
  return dst;
}

void* memset(void* dst, int value, std::size_t n) {
  auto* d = static_cast<std::uint8_t*>(dst);
  const auto byte = static_cast<std::uint8_t>(value);
  for (std::size_t i = 0; i < n; ++i) {
    d[i] = byte;
  }
  return dst;
}

}  // extern "C"
