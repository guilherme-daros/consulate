#ifndef PICO_DRIVERS_CONCEPTS_HPP
#define PICO_DRIVERS_CONCEPTS_HPP

#include <concepts>

namespace drivers {

// Chip-agnostic digital output pin concept. Any MCU HAL pin (RP2040, RP2350,
// STM32, or a host mock pin) satisfying this concept works with drivers::Led
// and other output-driven devices.
template <typename PinT>
concept OutputPin = requires(PinT& pin, const PinT& cpin, bool level) {
  { pin.init_output(level) } noexcept;
  { pin.write(level) } noexcept;
  { pin.toggle() } noexcept;
  { cpin.read_out() } noexcept -> std::convertible_to<bool>;
};

// Chip-agnostic digital input pin concept.
template <typename PinT>
concept InputPin = requires(const PinT& cpin) {
  { cpin.read_in() } noexcept -> std::convertible_to<bool>;
};

}  // namespace drivers

#endif
