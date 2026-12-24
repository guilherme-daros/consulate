#ifndef CONSULATE_RP2040_REGS_TYPES_PWM_HPP
#define CONSULATE_RP2040_REGS_TYPES_PWM_HPP

#include <cstddef>
#include <cstdint>

// What the PWM register values mean.

namespace rp2040::regs {

inline constexpr unsigned kNumPwmSlices = 8u;

enum class PwmDivMode : std::uint32_t {
  FreeRunning = 0,  // Free-running counting at fractional divider rate
  GatedHigh = 1,    // Fractional divider gated by PWM B pin high
  RisingEdge = 2,   // Advance on PWM B rising edge
  FallingEdge = 3,  // Advance on PWM B falling edge
};

}  // namespace rp2040::regs

#endif
