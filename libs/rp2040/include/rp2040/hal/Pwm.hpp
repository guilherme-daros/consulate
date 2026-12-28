#ifndef CONSULATE_RP2040_HAL_PWM_HPP
#define CONSULATE_RP2040_HAL_PWM_HPP

#include <array>
#include <cstdint>
#include <type_traits>

#include "drivers/Concepts.hpp"
#include "rp2040/AtomicOps.hpp"
#include "rp2040/PinMap.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/regs/svd/Pwm.hpp"

namespace rp2040::hal {

using pinmap::PwmChannel;
using regs::PwmDivMode;

struct PwmConfig {
  std::uint16_t wrap = 0xffffu;
  std::uint8_t div_int = 1u;
  std::uint8_t div_frac = 0u;  // 0..15 (1/16ths), more traps
  bool phase_correct = false;
  bool invert_a = false;
  bool invert_b = false;
  PwmDivMode div_mode = PwmDivMode::FreeRunning;
  bool enable = true;
};

// Compile-time checked RP2040 PWM Slice (0..7).
template <unsigned SliceNum, typename AtomicOps = rp2040::HwAtomicOps>
class PwmSlice {
  static_assert(SliceNum < regs::kNumPwmSlices, "RP2040 only has PWM slices 0..7!");

 public:
  using Regs = regs::svd::Pwm<AtomicOps>;
  using SliceRegs = typename Regs::Slice;

  static constexpr unsigned kSlice = SliceNum;
  static constexpr std::uint32_t kMask = std::uint32_t{1} << SliceNum;

  PwmSlice() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : regs_(regs::svd::pwm()) {}

  explicit PwmSlice(Regs& regs) noexcept : regs_(regs) {}

  PwmSlice(const PwmSlice&) = delete;
  PwmSlice& operator=(const PwmSlice&) = delete;

  PwmSlice& configure(const PwmConfig& cfg = {}) noexcept {
    auto& s = slice();
    s.csr.template clear<typename SliceRegs::Csr::En>();
    s.ctr.write(SliceRegs::Ctr::Value::value(0u));
    s.cc.write(SliceRegs::Cc::A::value(0u), SliceRegs::Cc::B::value(0u));
    s.top.write(SliceRegs::Top::Value::value(cfg.wrap));
    s.div.write(SliceRegs::Div::Int_::value(cfg.div_int), SliceRegs::Div::Frac::value(cfg.div_frac));
    s.csr.write(SliceRegs::Csr::PhCorrect::value(cfg.phase_correct), SliceRegs::Csr::AInv::value(cfg.invert_a),
                SliceRegs::Csr::BInv::value(cfg.invert_b), SliceRegs::Csr::Divmode::value(cfg.div_mode),
                SliceRegs::Csr::En::value(cfg.enable));
    return *this;
  }

  PwmSlice& set_enabled(bool enabled) noexcept {
    if (enabled) {
      slice().csr.template set<typename SliceRegs::Csr::En>();
    } else {
      slice().csr.template clear<typename SliceRegs::Csr::En>();
    }
    return *this;
  }

  bool is_enabled() const noexcept { return slice().csr.template read<typename SliceRegs::Csr::En>(); }

  PwmSlice& set_wrap(std::uint16_t wrap) noexcept {
    slice().top.write(SliceRegs::Top::Value::value(wrap));
    return *this;
  }
  std::uint16_t wrap() const noexcept {
    return static_cast<std::uint16_t>(slice().top.template read<typename SliceRegs::Top::Value>());
  }

  // `div_frac` is in 1/16ths, 0..15; more traps.
  PwmSlice& set_clkdiv(std::uint8_t div_int, std::uint8_t div_frac = 0u) noexcept {
    slice().div.write(SliceRegs::Div::Int_::value(div_int), SliceRegs::Div::Frac::value(div_frac));
    return *this;
  }

  PwmSlice& set_level(PwmChannel ch, std::uint16_t level) noexcept {
    if (ch == PwmChannel::A) {
      slice().cc.modify(SliceRegs::Cc::A::value(level));
    } else {
      slice().cc.modify(SliceRegs::Cc::B::value(level));
    }
    return *this;
  }

  std::uint16_t level(PwmChannel ch) const noexcept {
    if (ch == PwmChannel::A) {
      return static_cast<std::uint16_t>(slice().cc.template read<typename SliceRegs::Cc::A>());
    }
    return static_cast<std::uint16_t>(slice().cc.template read<typename SliceRegs::Cc::B>());
  }

  PwmSlice& set_irq_enabled(bool enabled) noexcept {
    if (enabled) {
      regs_.inte.set_mask(kMask);
    } else {
      regs_.inte.clear_mask(kMask);
    }
    return *this;
  }

  PwmSlice& clear_irq() noexcept {
    regs_.intr.clear_flags_mask(kMask);
    return *this;
  }
  bool is_irq_pending() const noexcept { return (regs_.ints.read() & kMask) != 0u; }

  SliceRegs& slice() noexcept { return regs_.slice[SliceNum]; }
  const SliceRegs& slice() const noexcept { return regs_.slice[SliceNum]; }

 private:
  Regs& regs_;
};

// Pin-bound PWM output: automatically deduces RP2040 PWM slice & A/B channel
// from PinNum at compile time via rp2040::pinmap.
template <unsigned PinNum, typename AtomicOps = rp2040::HwAtomicOps>
class PwmOutput {
  static_assert(pinmap::is_valid_gpio(PinNum), "RP2040 Bank 0 only supports GPIO pins 0..29!");

 public:
  static constexpr unsigned kPin = PinNum;
  static constexpr auto kPins = std::array{PinNum};        // for PinPlan.hpp
  static constexpr auto kPinFunction = GpioFunction::Pwm;  // for BinaryInfo.hpp
  static constexpr unsigned kSlice = pinmap::pwm_slice(PinNum);
  static constexpr PwmChannel kChannel = pinmap::pwm_channel(PinNum);

  using Pin = GpioPin<PinNum, AtomicOps>;
  using Slice = PwmSlice<kSlice, AtomicOps>;

  PwmOutput() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : pin_(), slice_() {}

  // On a GPIO that another object owns, such as the LED's.
  explicit PwmOutput(Unowned unowned) noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : pin_(unowned), slice_() {}

  PwmOutput(typename Pin::IoRegs& io, typename Pin::PadsRegs& pads, typename Pin::SioRegs& sio_regs,
            typename Slice::Regs& pwm_regs) noexcept
      : pin_(io, pads, sio_regs), slice_(pwm_regs) {}

  PwmOutput(const PwmOutput&) = delete;
  PwmOutput& operator=(const PwmOutput&) = delete;

  PwmOutput& init(const PwmConfig& cfg = {}) noexcept {
    pin_.set_function(GpioFunction::Pwm);
    slice_.configure(cfg);
    return *this;
  }

  PwmOutput& set_level(std::uint16_t level) noexcept {
    slice_.set_level(kChannel, level);
    return *this;
  }
  std::uint16_t level() const noexcept { return slice_.level(kChannel); }

  PwmOutput& set_enabled(bool enabled) noexcept {
    slice_.set_enabled(enabled);
    return *this;
  }
  Slice& slice() noexcept { return slice_; }
  Pin& pin() noexcept { return pin_; }

 private:
  Pin pin_;
  Slice slice_;
};

static_assert(drivers::PwmChannel<PwmOutput<25>>);

}  // namespace rp2040::hal

#endif
