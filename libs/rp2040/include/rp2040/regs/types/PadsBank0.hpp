#ifndef CONSULATE_RP2040_REGS_TYPES_PADSBANK0_HPP
#define CONSULATE_RP2040_REGS_TYPES_PADSBANK0_HPP

#include <cstdint>
#include "rp2040/regs/types/IoBank0.hpp"

// What the PADS_BANK0 register values mean.

namespace rp2040::regs {

enum class PadVoltage : std::uint32_t {
  V3_3 = 0,
  V1_8 = 1,
};

enum class DriveStrength : std::uint32_t {
  Ma2 = 0,
  Ma4 = 1,
  Ma8 = 2,
  Ma12 = 3,
};

enum class SlewRate : std::uint32_t {
  Slow = 0,
  Fast = 1,
};

}  // namespace rp2040::regs

#endif
