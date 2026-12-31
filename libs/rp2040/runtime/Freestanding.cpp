#include <cstddef>
#include <cstdint>

// Minimal freestanding C++ runtime support for bare-metal RP2040 (-nostdlib).

extern "C" {

void* __dso_handle = nullptr;

// Where the compiler registers the destructor of a function's static object. Firmware never exits, so none ever runs.
int atexit(void (*)()) { return 0; }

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

void* memmove(void* dst, const void* src, std::size_t n) {
  auto* d = static_cast<std::uint8_t*>(dst);
  const auto* s = static_cast<const std::uint8_t*>(src);
  if (d == s || n == 0u) {
    return dst;
  }
  if (d < s) {
    for (std::size_t i = 0; i < n; ++i) {
      d[i] = s[i];
    }
  } else {
    for (std::size_t i = n; i > 0u; --i) {
      d[i - 1u] = s[i - 1u];
    }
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

int memcmp(const void* lhs, const void* rhs, std::size_t n) {
  const auto* a = static_cast<const std::uint8_t*>(lhs);
  const auto* b = static_cast<const std::uint8_t*>(rhs);
  for (std::size_t i = 0; i < n; ++i) {
    if (a[i] != b[i]) {
      return static_cast<int>(a[i]) - static_cast<int>(b[i]);
    }
  }
  return 0;
}

int strncmp(const char* lhs, const char* rhs, std::size_t n) {
  for (std::size_t i = 0; i < n; ++i) {
    const auto a = static_cast<unsigned char>(lhs[i]);
    const auto b = static_cast<unsigned char>(rhs[i]);
    if (a != b || a == 0u) {
      return static_cast<int>(a) - static_cast<int>(b);
    }
  }
  return 0;
}

int strcmp(const char* lhs, const char* rhs) {
  while (*lhs != '\0' && *lhs == *rhs) {
    ++lhs;
    ++rhs;
  }
  return static_cast<int>(static_cast<unsigned char>(*lhs)) - static_cast<int>(static_cast<unsigned char>(*rhs));
}

char* strchr(const char* str, int ch) {
  for (;; ++str) {
    if (*str == static_cast<char>(ch)) {
      return const_cast<char*>(str);  // as C has it
    }
    if (*str == '\0') {
      return nullptr;
    }
  }
}

std::size_t strlen(const char* str) {
  std::size_t len = 0u;
  while (str[len] != '\0') {
    ++len;
  }
  return len;
}

}  // extern "C"
