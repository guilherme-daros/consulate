#ifndef CONSULATE_RP2040_BOOT_FAULT_REPORT_HPP
#define CONSULATE_RP2040_BOOT_FAULT_REPORT_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "mmio/Ops.hpp"
#include "rp2040/AtomicOps.hpp"

// Remembers the CPU state of a HardFault across the watchdog reset that recovers from it.
//
// The fault handler (`FaultHandler.cpp`, opt-in per image) calls `record_fault()` and reboots; whoever runs next (the
// bootloader, or the application itself) calls `peek_fault()` / `take_fault()`. The record lives in a small block of
// SRAM that the linker scripts reserve at a fixed address (`__fault_slot`, 0x2003FFC0), so every image sees the same
// block. SRAM is not cleared by a watchdog reset, but it is by a power cycle, so a magic value and
// a check word keep leftover garbage from being mistaken for a fault.

namespace rp2040::boot {

inline constexpr std::uint32_t kFaultReportMagic = 0xfa17ed01u;

// The state the core pushed on exception entry, plus the stack pointer it had.
struct FaultReport {
  std::uint32_t r0 = 0u;
  std::uint32_t r1 = 0u;
  std::uint32_t r2 = 0u;
  std::uint32_t r3 = 0u;
  std::uint32_t r12 = 0u;
  std::uint32_t lr = 0u;    // link register
  std::uint32_t pc = 0u;    // address of the faulting instruction
  std::uint32_t xpsr = 0u;  // status register
  std::uint32_t sp = 0u;    // stack pointer before the exception
};

inline constexpr std::size_t kFaultReportWords = 9u;
inline constexpr std::size_t kFaultReportBytes = kFaultReportWords * sizeof(std::uint32_t);

// The storage block: magic, the report words, then `magic ^ every word` as a check. Written magic-last, so a
// half-written record reads as absent.
struct FaultSlot {
  std::uint32_t magic;
  std::uint32_t words[kFaultReportWords];
  std::uint32_t check;
};

static_assert(sizeof(FaultSlot) == 44u);
static_assert(sizeof(FaultReport) == kFaultReportBytes);

// Provided by the linker scripts (rp2040.ld, rp2040_app.ld): a fixed 64-byte block that is neither .data nor .bss.
extern "C" FaultSlot __fault_slot;

// A fault made by mmio because a value did not fit its bitfield (rp2040/AtomicOps.hpp).
struct BadValue {
  std::uint32_t address = 0u;  // of the register; 0 for BadValueOp::Shifted
  mmio::BadValueOp op = mmio::BadValueOp::Shifted;
  unsigned low_bit = 0u;  // the field is bits high_bit:low_bit
  unsigned high_bit = 0u;
  std::uint32_t value = 0u;
};

[[nodiscard]] constexpr std::optional<BadValue> bad_value(const FaultReport& report) noexcept {
  const auto op = report.r2 & 0xffu;
  const auto offset = (report.r2 >> 8u) & 0xffu;
  const auto width = (report.r2 >> 16u) & 0xffu;
  if (report.r0 != rp2040::kBadValueTag || op < 1u || op > 3u || width == 0u || offset + width > 32u) {
    return std::nullopt;
  }
  return BadValue{.address = report.r1,
                  .op = static_cast<mmio::BadValueOp>(op),
                  .low_bit = offset,
                  .high_bit = offset + width - 1u,
                  .value = report.r3};
}

struct PinConflict {
  unsigned pin;
  std::uint32_t claimed_at;  // address of the second claim, for addr2line
};

// The GPIO that was claimed while it had an owner, if that is what the fault was (hal/PinClaims.hpp).
[[nodiscard]] constexpr std::optional<PinConflict> pin_claimed_twice(const FaultReport& report) noexcept {
  if (report.r0 != rp2040::kPinClaimedTag || report.r1 >= 30u) {
    return std::nullopt;
  }
  return PinConflict{.pin = report.r1, .claimed_at = report.r2};
}

[[nodiscard]] constexpr const char* name(mmio::BadValueOp op) noexcept {
  switch (op) {
    case mmio::BadValueOp::Write:
      return "write";
    case mmio::BadValueOp::Modify:
      return "modify";
    case mmio::BadValueOp::Shifted:
      return "shifted";
  }
  return "?";
}

namespace detail {

[[nodiscard]] constexpr std::array<std::uint32_t, kFaultReportWords> to_words(const FaultReport& report) noexcept {
  return {report.r0, report.r1, report.r2, report.r3, report.r12, report.lr, report.pc, report.xpsr, report.sp};
}

[[nodiscard]] constexpr FaultReport from_words(const std::array<std::uint32_t, kFaultReportWords>& words) noexcept {
  return {words[0], words[1], words[2], words[3], words[4], words[5], words[6], words[7], words[8]};
}

}  // namespace detail

inline void record_fault(volatile FaultSlot& slot, const FaultReport& report) noexcept {
  const auto words = detail::to_words(report);
  auto check = kFaultReportMagic;
  slot.magic = 0u;
  for (auto i = std::size_t{0u}; i < kFaultReportWords; ++i) {
    slot.words[i] = words[i];
    check ^= words[i];
  }
  slot.check = check;
  slot.magic = kFaultReportMagic;
}

// The recorded fault, if there is a valid one; leaves it in place.
[[nodiscard]] inline std::optional<FaultReport> peek_fault(const volatile FaultSlot& slot) noexcept {
  if (slot.magic != kFaultReportMagic) {
    return std::nullopt;
  }
  auto words = std::array<std::uint32_t, kFaultReportWords>{};
  auto check = kFaultReportMagic;
  for (auto i = std::size_t{0u}; i < kFaultReportWords; ++i) {
    words[i] = slot.words[i];
    check ^= words[i];
  }
  if (check != slot.check) {
    return std::nullopt;
  }
  return detail::from_words(words);
}

inline void clear_fault(volatile FaultSlot& slot) noexcept { slot.magic = 0u; }

// Returns the recorded fault and forgets it, so it is reported once.
[[nodiscard]] inline std::optional<FaultReport> take_fault(volatile FaultSlot& slot) noexcept {
  const auto report = peek_fault(slot);
  clear_fault(slot);
  return report;
}

// Little-endian bytes of the report, as sent over the bootloader protocol (r0, r1, r2, r3, r12, lr, pc, xpsr, sp).
inline void write_fault_bytes(const FaultReport& report, std::span<std::uint8_t, kFaultReportBytes> out) noexcept {
  const auto words = detail::to_words(report);
  for (auto i = std::size_t{0u}; i < kFaultReportWords; ++i) {
    for (auto b = std::size_t{0u}; b < 4u; ++b) {
      out[i * 4u + b] = static_cast<std::uint8_t>((words[i] >> (8u * b)) & 0xffu);
    }
  }
}

}  // namespace rp2040::boot

#endif
