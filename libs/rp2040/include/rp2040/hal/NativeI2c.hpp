#ifndef CONSULATE_RP2040_HAL_NATIVEI2C_HPP
#define CONSULATE_RP2040_HAL_NATIVEI2C_HPP

#include <array>
#include <cstdint>
#include <expected>
#include <type_traits>
#include <utility>

#include "rp2040/AtomicOps.hpp"
#include "rp2040/PinMap.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/I2c.hpp"
#include "rp2040/regs/types/Resets.hpp"

// An I2C block with its SDA/SCL pins fixed in the type:
//
//   rp2040::hal::Resets{}.reset_unreset_block_blocking<rp2040::hal::ResetBlock::I2c0>();  // the caller's job
//   auto i2c = rp2040::board::pico::I2c0{};   // = NativeI2c<0, 4, 5>: I2C0 on GP4 (SDA) / GP5 (SCL)
//   i2c.init({.baudrate_hz = 100'000});       // muxes both pins (pull-ups on), then enables the block
//
// The chip decides which pins an I2C block can use, so a pair that is not this block's does not compile; which pair a
// board wires up is the board's business. It is an I2c, so everything I2c does works on it (and a function taking
// `I2c<0>&` accepts it). The host tests build the same type from a simulated board (tests/support/SimulatedBoard.hpp).

namespace rp2040::hal {

template <unsigned Index, unsigned SdaPin, unsigned SclPin, typename AtomicOps = rp2040::HwAtomicOps>
class NativeI2c : public I2c<Index, AtomicOps> {
  static_assert(pinmap::is_i2c_sda(SdaPin, Index),
                "SdaPin is not an SDA pin of this I2C block (I2C0: GP0/4/8/..., I2C1: GP2/6/10/...)");
  static_assert(pinmap::is_i2c_scl(SclPin, Index),
                "SclPin is not an SCL pin of this I2C block (I2C0: GP1/5/9/..., I2C1: GP3/7/11/...)");

  using Base = I2c<Index, AtomicOps>;

 public:
  static constexpr auto kPins = std::array{SdaPin, SclPin};  // for PinPlan.hpp
  static constexpr auto kPinFunction = GpioFunction::I2c;    // for BinaryInfo.hpp

  NativeI2c() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : Base(), sda_(), scl_() {}

  NativeI2c(typename Base::Regs& regs, GpioPin<SdaPin, AtomicOps> sda, GpioPin<SclPin, AtomicOps> scl) noexcept
      : Base(regs), sda_(std::move(sda)), scl_(std::move(scl)) {}

  [[nodiscard]] std::expected<std::uint32_t, drivers::BusError> init(const I2cConfig& cfg = {}) noexcept {
    return Base::init(sda_, scl_, cfg);
  }

  [[nodiscard]] std::expected<void, drivers::BusError> init_slave(std::uint8_t own_addr7,
                                                                  const I2cConfig& cfg = {}) noexcept {
    return Base::init_slave(own_addr7, sda_, scl_, cfg);
  }

  GpioPin<SdaPin, AtomicOps>& sda() noexcept { return sda_; }
  GpioPin<SclPin, AtomicOps>& scl() noexcept { return scl_; }

 private:
  GpioPin<SdaPin, AtomicOps> sda_;
  GpioPin<SclPin, AtomicOps> scl_;
};

}  // namespace rp2040::hal

#endif  // CONSULATE_RP2040_HAL_NATIVEI2C_HPP
