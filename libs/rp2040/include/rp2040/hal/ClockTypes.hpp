#ifndef CONSULATE_RP2040_HAL_CLOCKTYPES_HPP
#define CONSULATE_RP2040_HAL_CLOCKTYPES_HPP

#include <cstdint>
#include <type_traits>

#include "rp2040/regs/types/Clocks.hpp"

// Names, reference frequencies and wait helpers that the clock classes share.

namespace rp2040::hal {

using ClockId = regs::ClockId;
using ClkRefSrc = regs::ClkRefSrc;
using ClkRefAuxSrc = regs::ClkRefAuxSrc;
using ClkSysSrc = regs::ClkSysSrc;
using ClkSysAuxSrc = regs::ClkSysAuxSrc;
using ClkPeriAuxSrc = regs::ClkPeriAuxSrc;
using ClkUsbAdcRtcAuxSrc = regs::ClkUsbAdcRtcAuxSrc;
using Fc0Src = regs::Fc0Src;

inline constexpr std::uint32_t kDefaultXoscHz = 12'000'000u;
inline constexpr std::uint32_t kNominalRoscHz = 6'500'000u;

namespace detail {

struct NoOpClockWait {
  constexpr void operator()() const noexcept {}
};

// 5 or 6 cycles of clk_sys each.
inline void spin(std::uint32_t times) noexcept {
  for (auto i = std::uint32_t{0u}; i < times; ++i) {
#if defined(__arm__) || defined(__thumb__)
    asm volatile("nop");  // keeps the loop from being optimised away
#endif
  }
}

// Calls a wait hook. One that returns bool can end the wait by returning false.
template <typename WaitFn>
[[nodiscard]] bool keep_waiting(WaitFn& on_wait) noexcept {
  if constexpr (std::is_same_v<std::invoke_result_t<WaitFn&>, bool>) {
    return on_wait();
  } else {
    on_wait();
    return true;
  }
}

}  // namespace detail

}  // namespace rp2040::hal

#endif
