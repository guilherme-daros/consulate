#ifndef CONSULATE_RP2040_HAL_I2S_PINS_HPP
#define CONSULATE_RP2040_HAL_I2S_PINS_HPP

#include <type_traits>

#include "rp2040/AtomicOps.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/regs/types/IoBank0.hpp"

namespace rp2040::hal::i2s_detail {

// The four pins of I2s.hpp. LRCLK is the pin after BCLK.
template <unsigned DoutPin, unsigned DinPin, unsigned BclkPin, typename AtomicOps>
class Pins {
  static_assert(BclkPin + 1u < regs::kNumBank0Gpios && DoutPin < regs::kNumBank0Gpios && DinPin < regs::kNumBank0Gpios,
                "I2S pins must be GPIO 0..29, with room for LRCLK after BCLK");
  static_assert(DoutPin != DinPin && DoutPin != BclkPin && DoutPin != BclkPin + 1u && DinPin != BclkPin &&
                    DinPin != BclkPin + 1u,
                "I2S DOUT, DIN, BCLK and LRCLK need four different pins");

 public:
  // Always inline like GpioPin's, so that a pin claimed twice is still reported at the code that made the I2s.
  [[gnu::always_inline]] Pins() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
  {}

  Pins(regs::svd::IoBank0<AtomicOps>& io, regs::svd::PadsBank0<AtomicOps>& pads,
       regs::svd::Sio<AtomicOps>& sio) noexcept
      : dout_(io, pads, sio), din_(io, pads, sio), bclk_(io, pads, sio), lrclk_(io, pads, sio) {}

  // Gives the pins in use to the state machine and sets their directions. Call after configuring it, while stopped.
  template <typename StateMachine>
  void attach(StateMachine& sm, bool transmits, bool receives) noexcept {
    sm.set_consecutive_pindirs(BclkPin, 2u, true);
    StateMachine::take_pin(bclk_);
    StateMachine::take_pin(lrclk_);
    if (transmits) {
      sm.set_consecutive_pindirs(DoutPin, 1u, true);
      StateMachine::take_pin(dout_);
    }
    if (receives) {
      sm.set_consecutive_pindirs(DinPin, 1u, false);
      StateMachine::take_pin(din_);  // also enables the input buffer
    }
  }

 private:
  GpioPin<DoutPin, AtomicOps> dout_{};
  GpioPin<DinPin, AtomicOps> din_{};
  GpioPin<BclkPin, AtomicOps> bclk_{};
  GpioPin<BclkPin + 1u, AtomicOps> lrclk_{};
};

}  // namespace rp2040::hal::i2s_detail

#endif
