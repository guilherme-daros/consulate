#ifndef CONSULATE_RP2040_HAL_PIN_PLAN_HPP
#define CONSULATE_RP2040_HAL_PIN_PLAN_HPP

#include <concepts>
#include <cstdint>

#include "rp2040/PinMap.hpp"

// Compile-time check that no two ports of a program use the same GPIO:
//
//   static_assert(rp2040::hal::pins_are_exclusive<board::pico::Uart0, board::pico::I2c0, hal::GpioPin<14>>());
//
// Anything with a constexpr list of GPIO numbers called kPins can be listed: the Native* ports, I2s, I2sMasterClock,
// PwmOutput, PwmInput, ClockOutput, and GpioPin for a plain pin. Only what is listed is checked; a GpioPin made
// elsewhere is caught at run time (PinClaims.hpp). Nothing but GPIOs is compared (two PwmOutputs may still share a PWM
// slice and channel).
//
// - List a pin once, even if the program uses it in two ways at different times (GPIO, then PWM).
// - A type that derives from a port and drives more pins must declare its own kPins; it inherits the port's otherwise.
// - A NativeSpi master does not include a chip select: list it as a GpioPin.
// - List board::pico::LedPin for the LED, not OnboardLed.

namespace rp2040::hal {

// What first_shared_pin() returns when no pin is used twice.
inline constexpr unsigned kNoSharedPin = ~0u;

template <typename T>
concept PinUser = requires {
  { *T::kPins.begin() } -> std::convertible_to<unsigned>;
  T::kPins.end();
};

namespace detail {
// Not constexpr: reaching it during first_shared_pin() is the compile error.
void pin_number_above_gpio29();
}  // namespace detail

// The first GPIO, in listing order, that appears a second time.
template <PinUser... Users>
[[nodiscard]] consteval unsigned first_shared_pin() noexcept {
  auto used = std::uint64_t{0u};
  auto shared = kNoSharedPin;
  [[maybe_unused]] const auto add = [&](const auto& pins) {
    for (const auto pin : pins) {
      if (!pinmap::is_valid_gpio(static_cast<unsigned>(pin))) {
        detail::pin_number_above_gpio29();
      }
      const auto bit = std::uint64_t{1u} << pin;
      if ((used & bit) != 0u && shared == kNoSharedPin) {
        shared = pin;
      }
      used |= bit;
    }
  };
  (add(Users::kPins), ...);
  return shared;
}

namespace detail {
// The shared pin is a template argument so that the compiler's error names it.
template <unsigned SharedPin>
struct PinConflictCheck {
  static_assert(SharedPin == kNoSharedPin,
                "two entries use the same GPIO: its number is the template argument of PinConflictCheck");
  static constexpr bool kOk = true;
};
}  // namespace detail

// True, or a compile error naming the first GPIO that two entries use.
template <PinUser... Users>
[[nodiscard]] consteval bool pins_are_exclusive() noexcept {
  return detail::PinConflictCheck<first_shared_pin<Users...>()>::kOk;
}

}  // namespace rp2040::hal

#endif  // CONSULATE_RP2040_HAL_PIN_PLAN_HPP
