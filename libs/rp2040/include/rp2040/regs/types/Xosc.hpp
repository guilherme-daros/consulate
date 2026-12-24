#ifndef CONSULATE_RP2040_REGS_TYPES_XOSC_HPP
#define CONSULATE_RP2040_REGS_TYPES_XOSC_HPP

#include <cstddef>
#include <cstdint>

// What the XOSC register values mean (the magic words it expects).

namespace rp2040::regs {

enum class XoscEnable : std::uint32_t {
  Disable = 0xd1eu,
  Enable = 0xfabu,
};

enum class XoscFreqRange : std::uint32_t {
  Range1To15MHz = 0xaa0u,
};

enum class XoscDormantMode : std::uint32_t {
  Dormant = 0x636f6d61u,
  Wake = 0x77616b65u,
};

}  // namespace rp2040::regs

#endif
