#ifndef CONSULATE_MMIO_ATOMICOPS_HPP
#define CONSULATE_MMIO_ATOMICOPS_HPP

#include <cstdint>

namespace mmio {

// Real RP2040/RP2350 hardware backend matching pico-sdk's
// hardware/address_mapped.h (REG_ALIAS_XOR/SET/CLR_BITS).
struct Rp2040AtomicOps {
  static constexpr std::uintptr_t kAliasXor = 0x1000u;
  static constexpr std::uintptr_t kAliasSet = 0x2000u;
  static constexpr std::uintptr_t kAliasClr = 0x3000u;

  template <typename T>
  static T raw_read(const volatile T* addr) noexcept {
    return *addr;
  }

  template <typename T>
  static void raw_write(volatile T* addr, T val) noexcept {
    *addr = val;
  }

  template <typename T>
  static void atomic_xor(volatile T* addr, T mask) noexcept {
    *reinterpret_cast<volatile T*>(reinterpret_cast<std::uintptr_t>(addr) + kAliasXor) = mask;
  }

  template <typename T>
  static void atomic_set(volatile T* addr, T mask) noexcept {
    *reinterpret_cast<volatile T*>(reinterpret_cast<std::uintptr_t>(addr) + kAliasSet) = mask;
  }

  template <typename T>
  static void atomic_clr(volatile T* addr, T mask) noexcept {
    *reinterpret_cast<volatile T*>(reinterpret_cast<std::uintptr_t>(addr) + kAliasClr) = mask;
  }

  // Matches pico-sdk hw_write_masked(): safe concurrent modification of
  // disjoint bitfields across cores / ISRs.
  template <typename T>
  static void write_masked(volatile T* addr, T values, T mask) noexcept {
    atomic_xor(addr, static_cast<T>((raw_read(addr) ^ values) & mask));
  }
};

// Host-side backend for unit tests & desktop simulation: reproduces RP2040
// atomic alias semantics directly in RAM without dereferencing +0x1000..+0x3000.
struct SimulatedRp2040AtomicOps {
  template <typename T>
  static T raw_read(const volatile T* addr) noexcept {
    return *addr;
  }

  template <typename T>
  static void raw_write(volatile T* addr, T val) noexcept {
    *addr = val;
  }

  template <typename T>
  static void atomic_xor(volatile T* addr, T mask) noexcept {
    T cur = *addr;
    *addr = static_cast<T>(cur ^ mask);
  }

  template <typename T>
  static void atomic_set(volatile T* addr, T mask) noexcept {
    T cur = *addr;
    *addr = static_cast<T>(cur | mask);
  }

  template <typename T>
  static void atomic_clr(volatile T* addr, T mask) noexcept {
    T cur = *addr;
    *addr = static_cast<T>(cur & ~mask);
  }

  template <typename T>
  static void write_masked(volatile T* addr, T values, T mask) noexcept {
    atomic_xor(addr, static_cast<T>((raw_read(addr) ^ values) & mask));
  }
};

}  // namespace mmio

#endif
