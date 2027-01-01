#ifndef CONSULATE_RP2040_HAL_GPIO_HPP
#define CONSULATE_RP2040_HAL_GPIO_HPP

#include <array>
#include <concepts>
#include <cstdint>
#include <type_traits>

#include "drivers/Concepts.hpp"
#include "rp2040/AtomicOps.hpp"
#include "rp2040/PinMap.hpp"
#include "rp2040/hal/PinClaims.hpp"
#include "rp2040/regs/svd/IoBank0.hpp"
#include "rp2040/regs/svd/PadsBank0.hpp"
#include "rp2040/regs/svd/Sio.hpp"
#include "rp2040/regs/types/IoBank0.hpp"

namespace rp2040::hal {

using regs::DriveStrength;
using regs::GpioFunction;
using regs::PadVoltage;
using regs::SignalOverride;
using regs::SlewRate;

inline constexpr std::uint32_t kAllBank0Mask = (std::uint32_t{1} << regs::kNumBank0Gpios) - 1u;

enum class Pull {
  None,
  Up,
  Down,
  BusKeep,  // RP2040: PUE=1 & PDE=1 weakly holds current pin state
};

// RP2040 GPIO interrupt event bitmask (4 bits per pin in INTR/INTE/INTF/INTS)
enum class IrqEvent : std::uint32_t {
  None = 0x0u,
  LevelLow = 0x1u,
  LevelHigh = 0x2u,
  EdgeFall = 0x4u,
  EdgeRise = 0x8u,
  EdgeBoth = EdgeFall | EdgeRise,
  All = LevelLow | LevelHigh | EdgeFall | EdgeRise,
};

constexpr IrqEvent operator|(IrqEvent a, IrqEvent b) noexcept {
  return static_cast<IrqEvent>(static_cast<std::uint32_t>(a) | static_cast<std::uint32_t>(b));
}

constexpr IrqEvent operator&(IrqEvent a, IrqEvent b) noexcept {
  return static_cast<IrqEvent>(static_cast<std::uint32_t>(a) & static_cast<std::uint32_t>(b));
}

constexpr bool any(IrqEvent e) noexcept { return static_cast<std::uint32_t>(e) != 0u; }

struct GpioIrqEvent {
  unsigned pin = 0;
  IrqEvent events = IrqEvent::None;
};

enum class IrqTarget {
  CurrentCore,  // Selects proc0 or proc1 using SIO.CPUID
  Proc0,
  Proc1,
  DormantWake,
};

// Decoded snapshot of IO_BANK0.GPIOx_STATUS
struct PinStatus {
  bool out_from_peri = false;
  bool out_to_pad = false;
  bool oe_from_peri = false;
  bool oe_to_pad = false;
  bool in_from_pad = false;
  bool in_to_peri = false;
  bool irq_from_pad = false;
  bool irq_to_proc = false;
};

// Compile-time checked RP2040 Bank 0 GPIO pin driver (GPIO 0..29).
// Satisfies drivers::OutputPin and drivers::InputPin.
// Owns its GPIO: making a second one stops the CPU, unless it is made with kUnowned (PinClaims.hpp).
template <unsigned PinNum, typename AtomicOps = rp2040::HwAtomicOps>
class GpioPin {
  static_assert(PinNum < regs::kNumBank0Gpios, "RP2040 Bank 0 only supports GPIO pins 0..29!");

 public:
  static constexpr auto kPins = std::array{PinNum};  // for PinPlan.hpp

  using IoRegs = regs::svd::IoBank0<AtomicOps>;
  using PadsRegs = regs::svd::PadsBank0<AtomicOps>;
  using SioRegs = regs::svd::Sio<AtomicOps>;

  static constexpr unsigned kPin = PinNum;
  static constexpr std::uint32_t kMask = std::uint32_t{1} << PinNum;
  static constexpr unsigned kIrqWord = PinNum / 8u;
  static constexpr unsigned kIrqShift = (PinNum % 8u) * 4u;

  // Always inline, so that a claim is reported at the code that made the pin.
  [[gnu::always_inline]] GpioPin() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : io_(regs::svd::io_bank0()), pads_(regs::svd::pads_bank0()), sio_(regs::svd::sio()) {}

  explicit GpioPin(Unowned unowned) noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : GpioPin(unowned, regs::svd::io_bank0(), regs::svd::pads_bank0(), regs::svd::sio()) {}

  GpioPin(IoRegs& io, PadsRegs& pads, SioRegs& sio_regs) noexcept : io_(io), pads_(pads), sio_(sio_regs) {}

  GpioPin(Unowned unowned, IoRegs& io, PadsRegs& pads, SioRegs& sio_regs) noexcept
      : claim_(unowned), io_(io), pads_(pads), sio_(sio_regs) {}

  GpioPin(const GpioPin&) = delete;
  GpioPin(GpioPin&&) noexcept = default;  // lets a driver own its pins
  GpioPin& operator=(const GpioPin&) = delete;

  // --- Function muxing & lifecycle ---

  // Mirrors pico-sdk gpio_set_function(): enables input & clears output disable
  // on the pad, then sets FUNCSEL (clearing all signal overrides).
  GpioPin& set_function(GpioFunction fn) noexcept {
    pads_.io[PinNum].modify(PadsRegs::PadCtrl::Ie::enable(), PadsRegs::PadCtrl::Od::disable());
    io_.io[PinNum].ctrl.write(IoRegs::PinRegs::Ctrl::Funcsel::value(fn));
    return *this;
  }

  GpioFunction function() const noexcept {
    return io_.io[PinNum].ctrl.template read<typename IoRegs::PinRegs::Ctrl::Funcsel>();
  }

  // Glitch-free SIO output initialization: disables OE, sets initial output
  // level, muxes pin to SIO, then enables OE.
  GpioPin& init_output(bool initial_high = false) noexcept {
    sio_.clr_oe_mask(kMask);
    if (initial_high) {
      sio_.set_out_mask(kMask);
    } else {
      sio_.clr_out_mask(kMask);
    }
    set_function(GpioFunction::Sio);
    sio_.set_oe_mask(kMask);
    return *this;
  }

  GpioPin& init_input(Pull pull = Pull::None) noexcept {
    sio_.clr_oe_mask(kMask);
    set_pulls(pull);
    set_function(GpioFunction::Sio);
    return *this;
  }

  // Disconnects pin from peripherals (mirrors pico-sdk gpio_deinit()).
  GpioPin& deinit() noexcept {
    sio_.clr_oe_mask(kMask);
    set_function(GpioFunction::Null);
    return *this;
  }

  // --- Signal overrides (IO_BANK0 CTRL) ---

  GpioPin& set_out_override(SignalOverride ov) noexcept {
    io_.io[PinNum].ctrl.modify(IoRegs::PinRegs::Ctrl::Outover::value(ov));
    return *this;
  }
  SignalOverride out_override() const noexcept {
    return io_.io[PinNum].ctrl.template read<typename IoRegs::PinRegs::Ctrl::Outover>();
  }

  GpioPin& set_oe_override(SignalOverride ov) noexcept {
    io_.io[PinNum].ctrl.modify(IoRegs::PinRegs::Ctrl::Oeover::value(ov));
    return *this;
  }
  SignalOverride oe_override() const noexcept {
    return io_.io[PinNum].ctrl.template read<typename IoRegs::PinRegs::Ctrl::Oeover>();
  }

  GpioPin& set_in_override(SignalOverride ov) noexcept {
    io_.io[PinNum].ctrl.modify(IoRegs::PinRegs::Ctrl::Inover::value(ov));
    return *this;
  }
  SignalOverride in_override() const noexcept {
    return io_.io[PinNum].ctrl.template read<typename IoRegs::PinRegs::Ctrl::Inover>();
  }

  GpioPin& set_irq_override(SignalOverride ov) noexcept {
    io_.io[PinNum].ctrl.modify(IoRegs::PinRegs::Ctrl::Irqover::value(ov));
    return *this;
  }
  SignalOverride irq_override() const noexcept {
    return io_.io[PinNum].ctrl.template read<typename IoRegs::PinRegs::Ctrl::Irqover>();
  }

  // --- Pad electrical controls (PADS_BANK0) ---

  GpioPin& set_pulls(Pull pull) noexcept {
    const bool up = (pull == Pull::Up || pull == Pull::BusKeep);
    const bool down = (pull == Pull::Down || pull == Pull::BusKeep);
    pads_.io[PinNum].modify(PadsRegs::PadCtrl::Pue::value(up), PadsRegs::PadCtrl::Pde::value(down));
    return *this;
  }

  Pull pull() const noexcept {
    const bool up = pads_.io[PinNum].template read<typename PadsRegs::PadCtrl::Pue>();
    const bool down = pads_.io[PinNum].template read<typename PadsRegs::PadCtrl::Pde>();
    if (up && down) {
      return Pull::BusKeep;
    }
    if (up) {
      return Pull::Up;
    }
    if (down) {
      return Pull::Down;
    }
    return Pull::None;
  }

  GpioPin& set_drive_strength(DriveStrength drive) noexcept {
    pads_.io[PinNum].modify(PadsRegs::PadCtrl::Drive::value(drive));
    return *this;
  }
  DriveStrength drive_strength() const noexcept {
    return pads_.io[PinNum].template read<typename PadsRegs::PadCtrl::Drive>();
  }

  GpioPin& set_slew_rate(SlewRate slew) noexcept {
    pads_.io[PinNum].modify(PadsRegs::PadCtrl::Slewfast::value(slew));
    return *this;
  }
  SlewRate slew_rate() const noexcept { return pads_.io[PinNum].template read<typename PadsRegs::PadCtrl::Slewfast>(); }

  GpioPin& set_hysteresis(bool enabled) noexcept {
    pads_.io[PinNum].modify(PadsRegs::PadCtrl::Schmitt::value(enabled));
    return *this;
  }
  bool hysteresis_enabled() const noexcept {
    return pads_.io[PinNum].template read<typename PadsRegs::PadCtrl::Schmitt>();
  }

  GpioPin& set_input_enabled(bool enabled) noexcept {
    pads_.io[PinNum].modify(PadsRegs::PadCtrl::Ie::value(enabled));
    return *this;
  }
  bool input_enabled() const noexcept { return pads_.io[PinNum].template read<typename PadsRegs::PadCtrl::Ie>(); }

  GpioPin& set_output_disabled(bool disabled) noexcept {
    pads_.io[PinNum].modify(PadsRegs::PadCtrl::Od::value(disabled));
    return *this;
  }
  bool output_disabled() const noexcept { return pads_.io[PinNum].template read<typename PadsRegs::PadCtrl::Od>(); }

  // --- SIO digital I/O & status ---

  GpioPin& set_dir_output() noexcept {
    sio_.set_oe_mask(kMask);
    return *this;
  }
  GpioPin& set_dir_input() noexcept {
    sio_.clr_oe_mask(kMask);
    return *this;
  }
  bool is_output() const noexcept { return (sio_.gpio_oe.read() & kMask) != 0u; }

  GpioPin& set_high() noexcept {
    sio_.set_out_mask(kMask);
    return *this;
  }
  GpioPin& set_low() noexcept {
    sio_.clr_out_mask(kMask);
    return *this;
  }
  GpioPin& write(bool high) noexcept {
    high ? set_high() : set_low();
    return *this;
  }
  GpioPin& toggle() noexcept {
    sio_.xor_out_mask(kMask);
    return *this;
  }

  bool read_out() const noexcept { return (sio_.gpio_out.read() & kMask) != 0u; }
  bool read_in() const noexcept { return (sio_.gpio_in.read() & kMask) != 0u; }

  // Raw pad level bypassing muxing & overrides (mirrors pico-sdk gpio_get_pad()).
  bool read_pad() noexcept {
    pads_.io[PinNum].template set<typename PadsRegs::PadCtrl::Ie>();
    return io_.io[PinNum].status.template read<typename IoRegs::PinRegs::Status::Infrompad>();
  }

  PinStatus status() const noexcept {
    const std::uint32_t raw = io_.io[PinNum].status.read();
    return PinStatus{
        IoRegs::PinRegs::Status::Outfromperi::extract(raw), IoRegs::PinRegs::Status::Outtopad::extract(raw),
        IoRegs::PinRegs::Status::Oefromperi::extract(raw),  IoRegs::PinRegs::Status::Oetopad::extract(raw),
        IoRegs::PinRegs::Status::Infrompad::extract(raw),   IoRegs::PinRegs::Status::Intoperi::extract(raw),
        IoRegs::PinRegs::Status::Irqfrompad::extract(raw),  IoRegs::PinRegs::Status::Irqtoproc::extract(raw),
    };
  }

  // --- Per-pin interrupts & dormant wake (IO_BANK0 INTR/INTE/INTF/INTS) ---

  GpioPin& acknowledge_irq(IrqEvent events) noexcept {
    const std::uint32_t bits = (static_cast<std::uint32_t>(events) & 0xfu) << kIrqShift;
    io_.intr[kIrqWord].clear_flags_mask(bits);
    return *this;
  }

  GpioPin& set_irq_enabled(IrqEvent events, bool enabled, IrqTarget target = IrqTarget::CurrentCore) noexcept {
    // Clear stale edge events before enabling to avoid spurious IRQ entry.
    acknowledge_irq(events);
    const std::uint32_t bits = (static_cast<std::uint32_t>(events) & 0xfu) << kIrqShift;
    auto& ctrl = irq_ctrl(target);
    if (enabled) {
      ctrl.inte[kIrqWord].set_mask(bits);
    } else {
      ctrl.inte[kIrqWord].clear_mask(bits);
    }
    return *this;
  }

  GpioPin& force_irq(IrqEvent events, bool forced, IrqTarget target = IrqTarget::CurrentCore) noexcept {
    const std::uint32_t bits = (static_cast<std::uint32_t>(events) & 0xfu) << kIrqShift;
    auto& ctrl = irq_ctrl(target);
    if (forced) {
      ctrl.intf[kIrqWord].set_mask(bits);
    } else {
      ctrl.intf[kIrqWord].clear_mask(bits);
    }
    return *this;
  }

  IrqEvent irq_events_raw() const noexcept {
    return static_cast<IrqEvent>((io_.intr[kIrqWord].read() >> kIrqShift) & 0xfu);
  }

  IrqEvent irq_events_pending(IrqTarget target = IrqTarget::CurrentCore) const noexcept {
    return static_cast<IrqEvent>((irq_ctrl(target).ints[kIrqWord].read() >> kIrqShift) & 0xfu);
  }

 private:
  typename IoRegs::IrqCtrl& irq_ctrl(IrqTarget target) noexcept {
    switch (target) {
      case IrqTarget::Proc0:
        return io_.proc0_irq_ctrl;
      case IrqTarget::Proc1:
        return io_.proc1_irq_ctrl;
      case IrqTarget::DormantWake:
        return io_.dormant_wake_irq_ctrl;
      case IrqTarget::CurrentCore:
      default:
        return io_.irq_ctrl_for_core(sio_.cpuid.read());
    }
  }

  const typename IoRegs::IrqCtrl& irq_ctrl(IrqTarget target) const noexcept {
    switch (target) {
      case IrqTarget::Proc0:
        return io_.proc0_irq_ctrl;
      case IrqTarget::Proc1:
        return io_.proc1_irq_ctrl;
      case IrqTarget::DormantWake:
        return io_.dormant_wake_irq_ctrl;
      case IrqTarget::CurrentCore:
      default:
        return io_.irq_ctrl_for_core(sio_.cpuid.read());
    }
  }

  [[no_unique_address]] PinClaim<PinNum, AtomicOps> claim_{};
  IoRegs& io_;
  PadsRegs& pads_;
  SioRegs& sio_;
};

// Bank-wide / multi-pin atomic GPIO controller (mirrors pico-sdk *_masked APIs,
// bank voltage selection, and core-aware GPIO IRQ dispatching).
template <typename AtomicOps = rp2040::HwAtomicOps>
class GpioPort {
 public:
  using IoRegs = regs::svd::IoBank0<AtomicOps>;
  using PadsRegs = regs::svd::PadsBank0<AtomicOps>;
  using SioRegs = regs::svd::Sio<AtomicOps>;

  GpioPort() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : io_(regs::svd::io_bank0()), pads_(regs::svd::pads_bank0()), sio_(regs::svd::sio()) {}

  GpioPort(IoRegs& io, PadsRegs& pads, SioRegs& sio_regs) noexcept : io_(io), pads_(pads), sio_(sio_regs) {}

  GpioPort(const GpioPort&) = delete;
  GpioPort& operator=(const GpioPort&) = delete;

  void set_bank_voltage(PadVoltage voltage) noexcept {
    pads_.voltage_select.modify(PadsRegs::VoltageSelect::Value::value(voltage));
  }

  PadVoltage bank_voltage() const noexcept {
    return pads_.voltage_select.template read<typename PadsRegs::VoltageSelect::Value>();
  }

  void set_function_masked(std::uint32_t mask, GpioFunction fn) noexcept {
    mask &= kAllBank0Mask;
    for (unsigned pin = 0; mask != 0u && pin < regs::kNumBank0Gpios; ++pin, mask >>= 1u) {
      if ((mask & 1u) != 0u) {
        pads_.io[pin].modify(PadsRegs::PadCtrl::Ie::enable(), PadsRegs::PadCtrl::Od::disable());
        io_.io[pin].ctrl.write(IoRegs::PinRegs::Ctrl::Funcsel::value(fn));
      }
    }
  }

  void init_mask(std::uint32_t mask) noexcept {
    mask &= kAllBank0Mask;
    set_dir_in_masked(mask);
    clr_mask(mask);
    set_function_masked(mask, GpioFunction::Sio);
  }

  // Single-cycle atomic multi-pin SIO operations
  void set_mask(std::uint32_t mask) noexcept { sio_.set_out_mask(mask & kAllBank0Mask); }
  void clr_mask(std::uint32_t mask) noexcept { sio_.clr_out_mask(mask & kAllBank0Mask); }
  void xor_mask(std::uint32_t mask) noexcept { sio_.xor_out_mask(mask & kAllBank0Mask); }

  // Atomic masked output update (mirrors pico-sdk gpio_put_masked)
  void put_masked(std::uint32_t mask, std::uint32_t values) noexcept {
    sio_.xor_out_mask((sio_.gpio_out.read() ^ values) & (mask & kAllBank0Mask));
  }

  void put_all(std::uint32_t values) noexcept { sio_.gpio_out.write_raw(values & kAllBank0Mask); }
  std::uint32_t get_all() const noexcept { return sio_.gpio_in.read() & kAllBank0Mask; }
  std::uint32_t get_out_all() const noexcept { return sio_.gpio_out.read() & kAllBank0Mask; }

  void set_dir_out_masked(std::uint32_t mask) noexcept { sio_.set_oe_mask(mask & kAllBank0Mask); }
  void set_dir_in_masked(std::uint32_t mask) noexcept { sio_.clr_oe_mask(mask & kAllBank0Mask); }

  void set_dir_masked(std::uint32_t mask, std::uint32_t dir_bits) noexcept {
    sio_.xor_oe_mask((sio_.gpio_oe.read() ^ dir_bits) & (mask & kAllBank0Mask));
  }

  // Scans pending GPIO IRQs for `target`, acknowledges edge events via INTR
  // W1C, and invokes `callback(GpioIrqEvent)` or `callback(unsigned pin, IrqEvent events)`.
  template <typename Callback>
  void dispatch_irqs(Callback&& callback, IrqTarget target = IrqTarget::CurrentCore) noexcept {
    const auto& ctrl = irq_ctrl(target);
    for (unsigned word = 0; word < 4u; ++word) {
      std::uint32_t events8 = ctrl.ints[word].read();
      const unsigned base_pin = word * 8u;
      for (unsigned offset = 0; events8 != 0u && offset < 8u; ++offset, events8 >>= 4u) {
        const unsigned pin = base_pin + offset;
        if (pin >= regs::kNumBank0Gpios) {
          break;
        }
        const std::uint32_t nibble = events8 & 0xfu;
        if (nibble != 0u) {
          io_.intr[word].clear_flags_mask(nibble << (offset * 4u));
          const auto events = static_cast<IrqEvent>(nibble);
          if constexpr (std::invocable<Callback&, GpioIrqEvent>) {
            callback(GpioIrqEvent{.pin = pin, .events = events});
          } else {
            callback(pin, events);
          }
        }
      }
    }
  }

 private:
  const typename IoRegs::IrqCtrl& irq_ctrl(IrqTarget target) const noexcept {
    switch (target) {
      case IrqTarget::Proc0:
        return io_.proc0_irq_ctrl;
      case IrqTarget::Proc1:
        return io_.proc1_irq_ctrl;
      case IrqTarget::DormantWake:
        return io_.dormant_wake_irq_ctrl;
      case IrqTarget::CurrentCore:
      default:
        return io_.irq_ctrl_for_core(sio_.cpuid.read());
    }
  }

  IoRegs& io_;
  PadsRegs& pads_;
  SioRegs& sio_;
};

static_assert(drivers::OutputPin<GpioPin<0>>);
static_assert(drivers::InputPin<GpioPin<0>>);

}  // namespace rp2040::hal

#endif
