#ifndef CONSULATE_RP2040_HAL_CLOCKOUTPUT_HPP
#define CONSULATE_RP2040_HAL_CLOCKOUTPUT_HPP

#include <array>
#include <cstdint>
#include <type_traits>

#include "rp2040/AtomicOps.hpp"
#include "rp2040/PinMap.hpp"
#include "rp2040/hal/Clocks.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/regs/svd/Clocks.hpp"

namespace rp2040::hal {

using regs::GpoutSrc;

// Puts a clock of the chip on a pin (CLK_GPOUT0..3), divided, without using the CPU. Only GPIO 21, 23, 24 and 25 can do
// it; a Pico has just 21 on its header, 23 and 24 are its power supply's, and 25 is the LED.
//
//   auto output = ClockOutput<21>{};
//   output.start(GpoutSrc::Xosc, 12u);  // 1 MHz
//
// The output keeps going when this object is gone; stop() ends it. The datasheet does not promise a clean signal above
// 50 MHz.
template <unsigned PinNum, typename AtomicOps = rp2040::HwAtomicOps>
class ClockOutput {
  static_assert(pinmap::is_clock_out_pin(PinNum), "RP2040 clock outputs are GPIO 21, 23, 24 and 25!");

 public:
  static constexpr unsigned kPin = PinNum;
  static constexpr auto kPins = std::array{PinNum};         // for PinPlan.hpp
  static constexpr auto kPinFunction = GpioFunction::Gpck;  // for BinaryInfo.hpp
  static constexpr auto kClock = static_cast<regs::ClockId>(pinmap::clock_out_index(PinNum));

  using Pin = GpioPin<PinNum, AtomicOps>;
  using Regs = regs::svd::Clocks<AtomicOps>;

  ClockOutput() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : pin_(), regs_(regs::svd::clocks()) {}

  // On a GPIO that another object owns, such as the LED's.
  explicit ClockOutput(Unowned unowned) noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : pin_(unowned), regs_(regs::svd::clocks()) {}

  ClockOutput(typename Pin::IoRegs& io, typename Pin::PadsRegs& pads, typename Pin::SioRegs& sio_regs,
              Regs& clocks_regs) noexcept
      : pin_(io, pads, sio_regs), regs_(clocks_regs) {}

  ClockOutput(const ClockOutput&) = delete;
  ClockOutput& operator=(const ClockOutput&) = delete;

  // Divides by div_int + div_frac / 256. A div_int of 0 means 65536. One above 24 bits traps, and so does 1 with a
  // fraction: the hardware divides by 1, or by 2 and more. A fraction makes some periods one source cycle longer than
  // others. The output stops for a moment when a running one is given another source.
  ClockOutput& start(GpoutSrc src, std::uint32_t div_int = 1u, std::uint8_t div_frac = 0u) noexcept {
    auto& ctrl = regs_.slice(kClock).ctrl;
    const auto old_src = static_cast<GpoutSrc>(ctrl.template read<typename Ctrl::Auxsrc>());
    if (is_running() && old_src != src) {
      // The source may only be changed while the generator is stopped. A pin's clock may be as slow as clk_rtc.
      stop();
      detail::wait_clock_stopped(old_src == GpoutSrc::ClkRtc || old_src == GpoutSrc::Gpin0 ||
                                 old_src == GpoutSrc::Gpin1);
    }
    ctrl.modify(Ctrl::Auxsrc::value(static_cast<std::uint32_t>(src)));
    set_divider(div_int, div_frac);
    ctrl.template set<typename Ctrl::Enable>();
    pin_.set_function(GpioFunction::Gpck);
    return *this;
  }

  // Can be changed while the output runs. The limits are those of start().
  ClockOutput& set_divider(std::uint32_t div_int, std::uint8_t div_frac = 0u) noexcept {
    auto& slice = regs_.slice(kClock);
    if (div_int == 1u && div_frac != 0u) {
      AtomicOps::bad_value(reinterpret_cast<std::uintptr_t>(&slice.div), mmio::BadValueOp::Write, Div::Frac::offset,
                           Div::Frac::width, div_frac);
    }
    slice.div.write(Div::Int_::value(div_int), Div::Frac::value(div_frac));
    // DC50 keeps the output high for half the period when the divisor is odd.
    slice.ctrl.modify(Ctrl::Dc50::value(div_frac == 0u));
    return *this;
  }

  // Finishes the current period, then stays low.
  ClockOutput& stop() noexcept {
    regs_.slice(kClock).ctrl.template clear<typename Ctrl::Enable>();
    return *this;
  }

  [[nodiscard]] bool is_running() const noexcept {
    return regs_.slice(kClock).ctrl.template read<typename Ctrl::Enable>();
  }
  Pin& pin() noexcept { return pin_; }

 private:
  using Ctrl = typename Regs::ClockSlice::Ctrl;
  using Div = typename Regs::ClockSlice::Div;

  Pin pin_;
  Regs& regs_;
};

}  // namespace rp2040::hal

#endif
