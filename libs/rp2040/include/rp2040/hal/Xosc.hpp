#ifndef CONSULATE_RP2040_HAL_XOSC_HPP
#define CONSULATE_RP2040_HAL_XOSC_HPP

#include <cstdint>

#include "rp2040/AtomicOps.hpp"
#include "rp2040/hal/ClockTypes.hpp"
#include "rp2040/regs/svd/Xosc.hpp"

// The crystal oscillator. Use it through Clocks.

namespace rp2040::hal {

namespace detail {

[[nodiscard]] constexpr std::uint32_t xosc_startup_delay(std::uint32_t xosc_hz,
                                                         std::uint32_t multiplier = 1u) noexcept {
  return (((xosc_hz / 1000u) + 128u) / 256u) * multiplier;
}

}  // namespace detail

template <typename AtomicOps = rp2040::HwAtomicOps>
class Xosc {
 public:
  using Regs = regs::svd::Xosc<AtomicOps>;

  constexpr explicit Xosc(Regs& regs) noexcept : regs_(regs) {}

  // See Clocks::start_xosc for the limit of `delay_multiplier`.
  template <typename WaitFn>
  void start(std::uint32_t xosc_hz, std::uint32_t delay_multiplier, WaitFn& on_wait) const noexcept {
    using Ctrl = typename Regs::Ctrl;
    using Startup = typename Regs::Startup;

    regs_.ctrl.write(Ctrl::FreqRange::value(regs::XoscFreqRange::Range1To15MHz));
    regs_.startup.write(Startup::Delay::value(detail::xosc_startup_delay(xosc_hz, delay_multiplier)));
    regs_.ctrl.modify(Ctrl::Enable::value(regs::XoscEnable::Enable));

    while (!stable()) {
      on_wait();
    }
  }

  [[nodiscard]] bool stable() const noexcept { return regs_.status.template read<typename Regs::Status::Stable>(); }

 private:
  Regs& regs_;
};

}  // namespace rp2040::hal

#endif
