#ifndef CONSULATE_RP2040_BOOT_FAULT_REPORT_HPP
#define CONSULATE_RP2040_BOOT_FAULT_REPORT_HPP

#include <cstdint>
#include <optional>

// Remembers where a HardFault happened across the watchdog reset that recovers from it.
//
// The fault handler calls `record_fault()` with the stacked PC and LR and then reboots; the next boot calls
// `take_fault()` to learn about it. The data lives in watchdog SCRATCH0..3, which survive a watchdog reset
// (SCRATCH4..7 are used by the bootrom and `Watchdog::reboot_to`). The report is protected by a magic value and a
// check word, so a cold boot, where the scratch registers hold garbage, is not mistaken for a fault.

namespace rp2040::boot {

inline constexpr std::uint32_t kFaultReportMagic = 0xfa17ed00u;

struct FaultReport {
  std::uint32_t pc = 0u;  // address of the faulting instruction
  std::uint32_t lr = 0u;  // link register at the time of the fault
};

// `Wdt` is an `rp2040::hal::Watchdog<...>`.
template <typename Wdt>
void record_fault(const Wdt& watchdog, FaultReport report) noexcept {
  watchdog.template write_scratch<1>(report.pc);
  watchdog.template write_scratch<2>(report.lr);
  watchdog.template write_scratch<3>(kFaultReportMagic ^ report.pc ^ report.lr);
  watchdog.template write_scratch<0>(kFaultReportMagic);
}

// Returns the recorded fault, if any, and forgets it so it is reported once.
template <typename Wdt>
[[nodiscard]] std::optional<FaultReport> take_fault(const Wdt& watchdog) noexcept {
  if (watchdog.template read_scratch<0>() != kFaultReportMagic) {
    return std::nullopt;
  }
  const auto report = FaultReport{.pc = watchdog.template read_scratch<1>(), .lr = watchdog.template read_scratch<2>()};
  const auto check = watchdog.template read_scratch<3>();
  watchdog.template write_scratch<0>(0u);
  if (check != (kFaultReportMagic ^ report.pc ^ report.lr)) {
    return std::nullopt;
  }
  return report;
}

}  // namespace rp2040::boot

#endif
