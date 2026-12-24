#ifndef CONSULATE_TESTS_SUPPORT_SIMULATEDBOARD_HPP
#define CONSULATE_TESTS_SUPPORT_SIMULATEDBOARD_HPP

#include "mmio/AtomicOps.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/NativeI2c.hpp"
#include "rp2040/hal/NativeSpi.hpp"
#include "rp2040/hal/NativeUart.hpp"
#include "rp2040/regs/svd/I2c.hpp"
#include "rp2040/regs/svd/Spi.hpp"
#include "rp2040/regs/svd/Uart.hpp"
#include "support/PinBoard.hpp"
#include "support/SimulatedPlatform.hpp"

namespace test_support {

namespace pico = rp2040::board::pico;

// The host-side twin of rp2040::board::pico: the same pin numbers and the same Native* types, but on simulated
// registers and a simulated UART platform, so a test sees exactly which function and pull each pin was given. A test
// uses `board.uart0()` where firmware writes `rp2040::board::pico::Uart0{}`. Not movable: the peripherals point into
// it.
struct SimulatedBoard {
  using Ops = mmio::SimulatedRp2040AtomicOps;
  using Uart0 = rp2040::hal::NativeUart<0, pico::kDefaultUart0TxPin, pico::kDefaultUart0RxPin, Ops, SimulatedPlatform>;
  using I2c0 = rp2040::hal::NativeI2c<0, pico::kDefaultI2c0SdaPin, pico::kDefaultI2c0SclPin, Ops>;
  using Spi0 =
      rp2040::hal::NativeSpi<0, pico::kDefaultSpi0SckPin, pico::kDefaultSpi0TxPin, pico::kDefaultSpi0RxPin, Ops>;
  using Spi0Slave = rp2040::hal::NativeSpiSlave<0, pico::kDefaultSpi0SckPin, pico::kDefaultSpi0TxPin,
                                                pico::kDefaultSpi0RxPin, pico::kDefaultSpi0CsnPin, Ops>;

  PinBoard pins{};
  rp2040::regs::svd::Uart<Ops> uart0_regs{};
  rp2040::regs::svd::I2c<Ops> i2c0_regs{};
  rp2040::regs::svd::Spi<Ops> spi0_regs{};

  Uart0 uart0() {
    return Uart0{uart0_regs, SimulatedPlatform{uart0_regs}, pins.pin<pico::kDefaultUart0TxPin>(),
                 pins.pin<pico::kDefaultUart0RxPin>()};
  }
  I2c0 i2c0() { return I2c0{i2c0_regs, pins.pin<pico::kDefaultI2c0SdaPin>(), pins.pin<pico::kDefaultI2c0SclPin>()}; }
  Spi0 spi0() {
    return Spi0{spi0_regs, pins.pin<pico::kDefaultSpi0SckPin>(), pins.pin<pico::kDefaultSpi0TxPin>(),
                pins.pin<pico::kDefaultSpi0RxPin>()};
  }
  Spi0Slave spi0_slave() {
    return Spi0Slave{spi0_regs, pins.pin<pico::kDefaultSpi0SckPin>(), pins.pin<pico::kDefaultSpi0TxPin>(),
                     pins.pin<pico::kDefaultSpi0RxPin>(), pins.pin<pico::kDefaultSpi0CsnPin>()};
  }
};

}  // namespace test_support

#endif
