#ifndef CONSULATE_RP2040_HAL_NATIVESPI_HPP
#define CONSULATE_RP2040_HAL_NATIVESPI_HPP

#include <array>
#include <cstdint>
#include <expected>
#include <type_traits>
#include <utility>

#include "rp2040/AtomicOps.hpp"
#include "rp2040/PinMap.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/Spi.hpp"
#include "rp2040/regs/types/Resets.hpp"

// An SPI block with its pins fixed in the type, as a master or as a slave:
//
//   rp2040::hal::Resets{}.reset_unreset_block_blocking<rp2040::hal::ResetBlock::Spi0>();  // the caller's job
//   auto spi = rp2040::board::pico::Spi0{};   // = NativeSpi<0, 18, 19, 16>: SCK GP18, TX GP19, RX GP16
//   spi.init({.baudrate_hz = 1'000'000});     // enables the block as a master, then muxes the pins
//
// NativeSpi leaves chip select to you (a plain GPIO). NativeSpiSlave also takes the CSn pad and muxes it. "TX" and "RX"
// are the block's own pads: MOSI and MISO as a master, the other way round as a slave. The chip decides which pads a
// block has (pin % 4: 0 RX, 1 CSn, 2 SCK, 3 TX), so a pad that is not this block's does not compile; which pins a board
// wires up is the board's business. The host tests build the same types from a simulated board
// (tests/support/SimulatedBoard.hpp).

namespace rp2040::hal {

template <unsigned Index, unsigned SckPin, unsigned TxPin, unsigned RxPin, typename AtomicOps = rp2040::HwAtomicOps>
class NativeSpi : public Spi<Index, AtomicOps> {
  static_assert(pinmap::is_spi_sck(SckPin, Index),
                "SckPin is not an SCK pad of this SPI block (SPI0: GP2/6/18/22, SPI1: GP10/14/26)");
  static_assert(pinmap::is_spi_tx(TxPin, Index),
                "TxPin is not a TX pad of this SPI block (SPI0: GP3/7/19/23, SPI1: GP11/15/27)");
  static_assert(pinmap::is_spi_rx(RxPin, Index),
                "RxPin is not an RX pad of this SPI block (SPI0: GP0/4/16/20, SPI1: GP8/12/24/28)");

  using Base = Spi<Index, AtomicOps>;

 public:
  static constexpr auto kPins = std::array{SckPin, TxPin, RxPin};  // for PinPlan.hpp
  static constexpr auto kPinFunction = GpioFunction::Spi;          // for BinaryInfo.hpp

  NativeSpi() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : Base(), sck_(), tx_(), rx_() {}

  NativeSpi(typename Base::Regs& regs, GpioPin<SckPin, AtomicOps> sck, GpioPin<TxPin, AtomicOps> tx,
            GpioPin<RxPin, AtomicOps> rx) noexcept
      : Base(regs), sck_(std::move(sck)), tx_(std::move(tx)), rx_(std::move(rx)) {}

  [[nodiscard]] std::expected<std::uint32_t, drivers::BusError> init(const SpiConfig& cfg = {}) noexcept {
    return Base::init(sck_, tx_, rx_, cfg);
  }

 private:
  GpioPin<SckPin, AtomicOps> sck_;
  GpioPin<TxPin, AtomicOps> tx_;
  GpioPin<RxPin, AtomicOps> rx_;
};

template <unsigned Index, unsigned SckPin, unsigned TxPin, unsigned RxPin, unsigned CsnPin,
          typename AtomicOps = rp2040::HwAtomicOps>
class NativeSpiSlave : public Spi<Index, AtomicOps> {
  static_assert(pinmap::is_spi_sck(SckPin, Index),
                "SckPin is not an SCK pad of this SPI block (SPI0: GP2/6/18/22, SPI1: GP10/14/26)");
  static_assert(pinmap::is_spi_tx(TxPin, Index),
                "TxPin is not a TX pad of this SPI block (SPI0: GP3/7/19/23, SPI1: GP11/15/27)");
  static_assert(pinmap::is_spi_rx(RxPin, Index),
                "RxPin is not an RX pad of this SPI block (SPI0: GP0/4/16/20, SPI1: GP8/12/24/28)");
  static_assert(pinmap::is_spi_csn(CsnPin, Index),
                "CsnPin is not a CSn pad of this SPI block (SPI0: GP1/5/17/21, SPI1: GP9/13/25/29)");

  using Base = Spi<Index, AtomicOps>;

 public:
  static constexpr auto kPins = std::array{SckPin, TxPin, RxPin, CsnPin};  // for PinPlan.hpp
  static constexpr auto kPinFunction = GpioFunction::Spi;                  // for BinaryInfo.hpp

  NativeSpiSlave() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : Base(), sck_(), tx_(), rx_(), csn_() {}

  NativeSpiSlave(typename Base::Regs& regs, GpioPin<SckPin, AtomicOps> sck, GpioPin<TxPin, AtomicOps> tx,
                 GpioPin<RxPin, AtomicOps> rx, GpioPin<CsnPin, AtomicOps> csn) noexcept
      : Base(regs), sck_(std::move(sck)), tx_(std::move(tx)), rx_(std::move(rx)), csn_(std::move(csn)) {}

  [[nodiscard]] std::expected<std::uint32_t, drivers::BusError> init_slave(const SpiConfig& cfg = {}) noexcept {
    return Base::init_slave(sck_, tx_, rx_, csn_, cfg);
  }

 private:
  GpioPin<SckPin, AtomicOps> sck_;
  GpioPin<TxPin, AtomicOps> tx_;
  GpioPin<RxPin, AtomicOps> rx_;
  GpioPin<CsnPin, AtomicOps> csn_;
};

}  // namespace rp2040::hal

#endif  // CONSULATE_RP2040_HAL_NATIVESPI_HPP
