#ifndef CONSULATE_RP2040_BOARD_STATUS_LED_HPP
#define CONSULATE_RP2040_BOARD_STATUS_LED_HPP

// An LED on a pin of the RP2040, whichever board the build is for: for programs that want an LED without the wireless
// chip's firmware, or that drive it with PWM or PIO. On a Pico it is the board's own (GP25). A Pico W's own is on the
// wireless chip, so there it is an external one on GP16 (Pin 21), through a resistor to GND. That is also SPI0's
// default RX pin. Board.hpp has the board's own LED on both.

#include "drivers/Led.hpp"
#include "rp2040/AtomicOps.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Gpio.hpp"

namespace rp2040::board {

#if defined(CONSULATE_BOARD_PICO_W) && CONSULATE_BOARD_PICO_W
inline constexpr unsigned kStatusLedPin = 16u;
#else
inline constexpr unsigned kStatusLedPin = pico::kLedPin;
#endif

template <typename AtomicOps = rp2040::HwAtomicOps>
using StatusLed = drivers::Led<hal::GpioPin<kStatusLedPin, AtomicOps>, drivers::LedPolarity::ActiveHigh>;

// The LED as a plain pin, to list in a pin check.
using StatusLedPin = hal::GpioPin<kStatusLedPin>;

}  // namespace rp2040::board

#endif
