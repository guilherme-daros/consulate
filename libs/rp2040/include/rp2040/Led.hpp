#ifndef PICO_RP2040_LED_HPP
#define PICO_RP2040_LED_HPP

#include <type_traits>

#include "mmio/AtomicOps.hpp"
#include "rp2040/Gpio.hpp"

namespace rp2040 {

enum class LedPolarity {
  ActiveHigh,  // Logical ON drives pin HIGH (e.g. Raspberry Pi Pico onboard GP25)
  ActiveLow,   // Logical ON drives pin LOW (common for external sinking LEDs)
};

// Zero-overhead typed LED driver built on rp2040::GpioPin.
template <unsigned PinNum, LedPolarity Polarity = LedPolarity::ActiveHigh, typename AtomicOps = mmio::Rp2040AtomicOps>
class Led {
 public:
  using Pin = GpioPin<PinNum, AtomicOps>;

  Led() noexcept
    requires std::is_same_v<AtomicOps, mmio::Rp2040AtomicOps>
      : pin_() {}

  Led(typename Pin::IoHw& io, typename Pin::PadsHw& pads, typename Pin::Sio& sio_regs) noexcept
      : pin_(io, pads, sio_regs) {}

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

// Convenience alias for the standard Raspberry Pi Pico onboard LED (GP25, active-high).
template <typename AtomicOps = mmio::Rp2040AtomicOps>
using PicoOnboardLed = Led<25, LedPolarity::ActiveHigh, AtomicOps>;

}  // namespace rp2040

#endif
