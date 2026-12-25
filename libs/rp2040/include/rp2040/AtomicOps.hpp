#ifndef CONSULATE_RP2040_ATOMICOPS_HPP
#define CONSULATE_RP2040_ATOMICOPS_HPP

#include <cstddef>
#include <cstdint>

#include "mmio/Ops.hpp"

namespace rp2040 {

// r0 of the fault HwAtomicOps::bad_value() makes; boot/FaultReport.hpp looks for it.
inline constexpr std::uint32_t kBadValueTag = 0xbadf1e1du;

// r2 of such a fault: the operation in bits 7:0, the field's lowest bit in 15:8 and its width in 23:16.
[[nodiscard]] constexpr std::uint32_t pack_bad_value(mmio::BadValueOp op, unsigned offset, unsigned width) noexcept {
  return static_cast<std::uint32_t>(op) | (offset << 8u) | (width << 16u);
}

// The mmio ops of the real chip: the atomic register aliases of the APB peripherals, matching pico-sdk's
// hardware/address_mapped.h (REG_ALIAS_XOR/SET/CLR_BITS).
struct HwAtomicOps {
  static constexpr std::uintptr_t kAliasXor = 0x1000u;
  static constexpr std::uintptr_t kAliasSet = 0x2000u;
  static constexpr std::uintptr_t kAliasClr = 0x3000u;

  // The bus is 32 bits wide: a wider register would take two accesses, which can see (or leave) half an update.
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

  // Stops the CPU rather than write a cut-off value. The details go in r0..r3 right before the faulting instruction, so
  // whatever records the HardFault frame (boot/FaultReport.hpp does) keeps them without knowing about this.
  // Always inline, so that the faulting address is in the write(), modify() or shifted() of that register and field.
  // When the compiler does not inline those, their caller is in lr rather than pc.
  [[noreturn, gnu::always_inline]] static inline void bad_value([[maybe_unused]] std::uintptr_t address,
                                                                [[maybe_unused]] mmio::BadValueOp op,
                                                                [[maybe_unused]] unsigned offset,
                                                                [[maybe_unused]] unsigned width,
                                                                [[maybe_unused]] std::uint32_t value) noexcept {
#if defined(__arm__) || defined(__thumb__)
    // Computed first: a call between the register variables below may overwrite them in an unoptimised build.
    const auto op_and_field = pack_bad_value(op, offset, width);
    register auto r0 asm("r0") = kBadValueTag;
    register auto r1 asm("r1") = static_cast<std::uint32_t>(address);
    register auto r2 asm("r2") = op_and_field;
    register auto r3 asm("r3") = value;
    asm volatile("udf #0" : : "r"(r0), "r"(r1), "r"(r2), "r"(r3) : "memory");
    __builtin_unreachable();
#else
    __builtin_trap();
#endif
  }
};

}  // namespace rp2040

#endif
