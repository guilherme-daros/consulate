#ifndef CONSULATE_RP2040_HAL_PIOPROGRAM_HPP
#define CONSULATE_RP2040_HAL_PIOPROGRAM_HPP

#include <cstdint>
#include <span>

// An assembled PIO program. scripts/pioasm writes these from .pio files (cmake/pioasm.cmake runs it during the build).

namespace rp2040::hal {

struct PioProgram {
  std::span<const std::uint16_t> instructions;
  std::uint8_t wrap_target = 0u;  // relative to the program's first instruction
  std::uint8_t wrap = 0u;
  std::uint8_t sideset_bits = 0u;  // N of .side_set N
  bool sideset_optional = false;   // .side_set N opt
  bool sideset_pindirs = false;    // .side_set N pindirs
  int origin = -1;                 // .origin: the only offset the program may be loaded at, -1 for any
};

}  // namespace rp2040::hal

#endif
