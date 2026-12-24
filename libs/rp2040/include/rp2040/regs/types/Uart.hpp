#ifndef CONSULATE_RP2040_REGS_TYPES_UART_HPP
#define CONSULATE_RP2040_REGS_TYPES_UART_HPP

#include <cstddef>
#include <cstdint>

// What the UART register values mean.

namespace rp2040::regs {

enum class WordLength : std::uint32_t {
  Bits5 = 0b00,
  Bits6 = 0b01,
  Bits7 = 0b10,
  Bits8 = 0b11,
};

enum class StopBits : std::uint32_t {
  One = 0,
  Two = 1,
};

enum class ParitySelect : std::uint32_t {
  Odd = 0,
  Even = 1,
};

enum class FifoLevel : std::uint32_t {
  Eighth = 0b000,         // >= 1/8 full (RX) or <= 1/8 full (TX)
  Quarter = 0b001,        // >= 1/4 full (RX) or <= 1/4 full (TX)
  Half = 0b010,           // >= 1/2 full (RX) or <= 1/2 full (TX)
  ThreeQuarters = 0b011,  // >= 3/4 full (RX) or <= 3/4 full (TX)
  SevenEighths = 0b100,   // >= 7/8 full (RX) or <= 7/8 full (TX)
};

}  // namespace rp2040::regs

#endif
