#ifndef PICO_RP2040_GPIO_HPP
#define PICO_RP2040_GPIO_HPP

#include <cstdint>
#include <type_traits>

#include "mmio/AtomicOps.hpp"
#include "rp2040/IoBank0.hpp"
#include "rp2040/PadsBank0.hpp"
#include "rp2040/Sio.hpp"

namespace rp2040 {

enum class Pull {
  None,
  Up,
  Down,
  BusKeep,  // RP2040: PUE=1 & PDE=1 weakly holds current pin state
};

// Compile-time checked RP2040 Bank 0 GPIO pin driver (GPIO 0..29).
// On real hardware, default-constructs directly against IO_BANK0/PADS_BANK0/SIO;
// on host, accepts mock register blocks for unit testing.
template <unsigned PinNum, typename AtomicOps = mmio::Rp2040AtomicOps>
class GpioPin {
  static_assert(PinNum < kNumBank0Gpios, "RP2040 Bank 0 only supports GPIO pins 0..29!");

 public:
  using IoHw = IoBank0Hw<AtomicOps>;
  using PadsHw = PadsBank0Hw<AtomicOps>;
  using Sio = SioHw<AtomicOps>;

  static constexpr unsigned kPin = PinNum;
  static constexpr std::uint32_t kMask = std::uint32_t{1} << PinNum;

  // Real hardware constructor (zero runtime overhead)
  GpioPin() noexcept
    requires std::is_same_v<AtomicOps, mmio::Rp2040AtomicOps>
      : io_(io_bank0()), pads_(pads_bank0()), sio_(sio()) {}

  // Dependency-injected constructor (for host simulation / unit tests)
  GpioPin(IoHw& io, PadsHw& pads, Sio& sio_regs) noexcept : io_(io), pads_(pads), sio_(sio_regs) {}

  GpioPin(const GpioPin&) = delete;
  GpioPin& operator=(const GpioPin&) = delete;

  // Mirrors pico-sdk gpio_set_function(): enables input & clears output disable
  // on the pad, then sets FUNCSEL (clearing all signal overrides).
  void set_function(GpioFunction fn) noexcept {
    pads_.io[PinNum].modify(PadsHw::PadCtrl::Ie::enable(), PadsHw::PadCtrl::Od::disable());
    io_.io[PinNum].ctrl.write(IoHw::Ctrl::FuncSel::value(fn));
  }

  GpioFunction function() const noexcept { return io_.io[PinNum].ctrl.template read<typename IoHw::Ctrl::FuncSel>(); }

  void set_pulls(Pull pull) noexcept {
    const bool up = (pull == Pull::Up || pull == Pull::BusKeep);
    const bool down = (pull == Pull::Down || pull == Pull::BusKeep);
    pads_.io[PinNum].modify(PadsHw::PadCtrl::Pue::value(up), PadsHw::PadCtrl::Pde::value(down));
  }

  void set_drive_strength(DriveStrength drive) noexcept {
    pads_.io[PinNum].modify(PadsHw::PadCtrl::Drive::value(drive));
  }

  void set_slew_rate(SlewRate slew) noexcept { pads_.io[PinNum].modify(PadsHw::PadCtrl::SlewFast::value(slew)); }

  // Glitch-free SIO output initialization: disables OE, sets initial output
  // level, muxes pin to SIO, then enables OE.
  void init_output(bool initial_high = false) noexcept {
    sio_.clr_oe_mask(kMask);
    if (initial_high) {
      sio_.set_out_mask(kMask);
    } else {
      sio_.clr_out_mask(kMask);
    }
    set_function(GpioFunction::Sio);
    sio_.set_oe_mask(kMask);
  }

  void init_input(Pull pull = Pull::None) noexcept {
    sio_.clr_oe_mask(kMask);
    set_pulls(pull);
    set_function(GpioFunction::Sio);
  }

  void set_high() noexcept { sio_.set_out_mask(kMask); }
  void set_low() noexcept { sio_.clr_out_mask(kMask); }
  void write(bool high) noexcept { high ? set_high() : set_low(); }
  void toggle() noexcept { sio_.xor_out_mask(kMask); }

  bool read_out() const noexcept { return (sio_.gpio_out.read() & kMask) != 0u; }
  bool read_in() const noexcept { return (sio_.gpio_in.read() & kMask) != 0u; }
  bool is_output() const noexcept { return (sio_.gpio_oe.read() & kMask) != 0u; }

 private:
  IoHw& io_;
  PadsHw& pads_;
  Sio& sio_;
};

}  // namespace rp2040

#endif
