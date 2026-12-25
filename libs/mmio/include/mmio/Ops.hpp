#ifndef CONSULATE_MMIO_OPS_HPP
#define CONSULATE_MMIO_OPS_HPP

#include <concepts>
#include <cstddef>
#include <cstdint>

// How a Register reaches its memory. mmio knows nothing about any chip: the chip library supplies an ops type that uses
// what its bus offers, and every Register names one.

namespace mmio {

// What was being done with a value that does not fit its bitfield. Shifted: it was composed by hand with
// Value::shifted(), where the register is not known, so the address is 0.
enum class BadValueOp : std::uint32_t { Write = 1u, Modify = 2u, Shifted = 3u };

// Static functions only. `atomic_*` and `write_masked` should be safe against an interrupt touching other bits of the
// same register, where the hardware can do that. `bad_value` is a programming error being reported (the low 32 bits of
// the value): it must not return.
template <typename Ops, typename StorageT>
concept RegisterOps = requires(volatile StorageT* addr, const volatile StorageT* const_addr, StorageT val) {
  // The widest register one bus access can reach.
  { Ops::kMaxAccessBytes } -> std::convertible_to<std::size_t>;
  { Ops::raw_read(const_addr) } noexcept -> std::same_as<StorageT>;
  { Ops::raw_write(addr, val) } noexcept;
  { Ops::atomic_xor(addr, val) } noexcept;
  { Ops::atomic_set(addr, val) } noexcept;
  { Ops::atomic_clr(addr, val) } noexcept;
  { Ops::write_masked(addr, val, val) } noexcept;
  // Register address, operation, the field's lowest bit and its width, value.
  { Ops::bad_value(std::uintptr_t{}, BadValueOp::Write, 0u, 1u, std::uint32_t{}) } noexcept;
};

// Registers that are plain memory: host tests, and simulated peripherals. Its updates are separate reads and writes, so
// they are not atomic.
struct MemoryOps {
  static constexpr std::size_t kMaxAccessBytes = sizeof(std::uint32_t);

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

  [[noreturn]] static void bad_value(std::uintptr_t, BadValueOp, unsigned, unsigned, std::uint32_t) noexcept {
    __builtin_trap();
  }
};

}  // namespace mmio

#endif
