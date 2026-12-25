#ifndef CONSULATE_MMIO_TRAP_HPP
#define CONSULATE_MMIO_TRAP_HPP

#include <cstdint>

// What happens when a value does not fit its bitfield: a programming error, so the CPU is stopped rather than a cut-off
// value written. On ARM the details go in r0..r3 right before the faulting instruction, so whatever records the
// HardFault frame (rp2040/boot/FaultReport.hpp does) keeps them without knowing about this.

namespace mmio {

inline constexpr std::uint32_t kBadValueTag = 0xbadf1e1du;  // r0 of such a fault

// What was being done with the value. Shifted: it was composed by hand with Value::shifted(), where the register is not
// known, so the address is 0.
enum class BadValueOp : std::uint32_t { Write = 1u, Modify = 2u, Shifted = 3u };

// r2 of such a fault: the operation in bits 7:0, the field's lowest bit in 15:8 and its width in 23:16.
[[nodiscard]] constexpr std::uint32_t pack_bad_value(BadValueOp op, unsigned offset, unsigned width) noexcept {
  return static_cast<std::uint32_t>(op) | (offset << 8u) | (width << 16u);
}

// Always inline, so that the faulting address is in the write(), modify() or shifted() of that register and field. When
// the compiler does not inline those, their caller is in lr rather than pc.
[[noreturn, gnu::always_inline]] inline void trap_bad_value([[maybe_unused]] std::uintptr_t address,
                                                            [[maybe_unused]] std::uint32_t op_and_field,
                                                            [[maybe_unused]] std::uint32_t value) noexcept {
#if defined(__arm__) || defined(__thumb__)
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

}  // namespace mmio

#endif
