#ifndef CONSULATE_DRIVERS_LED_HPP
#define CONSULATE_DRIVERS_LED_HPP

#include <type_traits>
#include <utility>

#include "drivers/Concepts.hpp"

namespace drivers {

enum class LedPolarity {
  ActiveHigh,  // Logical ON drives pin HIGH (e.g. Raspberry Pi Pico GP25)
  ActiveLow,   // Logical ON drives pin LOW (common for external sinking LEDs)
};

// Zero-overhead, chip-agnostic LED driver parameterized over any OutputPin.
template <OutputPin PinT, LedPolarity Polarity = LedPolarity::ActiveHigh>
class Led {
 public:
  using Pin = PinT;

  Led() noexcept
    requires std::is_default_constructible_v<PinT>
      : pin_() {}

  template <typename... Args>
    requires(sizeof...(Args) > 0 && std::is_constructible_v<PinT, Args...>)
  explicit Led(Args&&... args) noexcept : pin_(std::forward<Args>(args)...) {}

  Led(const Led&) = delete;
  Led& operator=(const Led&) = delete;

  void init(bool initial_on = false) noexcept { pin_.init_output(to_pin_level(initial_on)); }

  void on() noexcept { pin_.write(to_pin_level(true)); }
  void off() noexcept { pin_.write(to_pin_level(false)); }
  void set(bool enabled) noexcept { pin_.write(to_pin_level(enabled)); }
  void toggle() noexcept { pin_.toggle(); }

  bool is_on() const noexcept { return from_pin_level(pin_.read_out()); }

  Pin& pin() noexcept { return pin_; }
  const Pin& pin() const noexcept { return pin_; }

 private:
  static constexpr bool to_pin_level(bool logical_on) noexcept {
    if constexpr (Polarity == LedPolarity::ActiveHigh) {
      return logical_on;
    } else {
      return !logical_on;
    }
  }

  static constexpr bool from_pin_level(bool pin_high) noexcept {
    if constexpr (Polarity == LedPolarity::ActiveHigh) {
      return pin_high;
    } else {
      return !pin_high;
    }
  }

  Pin pin_;
};

}  // namespace drivers

#endif
