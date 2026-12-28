#ifndef CONSULATE_RP2040_HAL_NATIVEUART_HPP
#define CONSULATE_RP2040_HAL_NATIVEUART_HPP

#include <array>
#include <concepts>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "rp2040/AtomicOps.hpp"
#include "rp2040/PinMap.hpp"
#include "rp2040/hal/Clocks.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/Uart.hpp"
#include "rp2040/regs/types/Resets.hpp"

// A PL011 UART with its pins fixed in the type, so a program never names pins or a platform:
//
//   auto uart = rp2040::board::pico::Uart0{};   // = NativeUart<0, 0, 1>: UART0 on GP0 (TX) / GP1 (RX)
//   uart.init({.baudrate = 115200});            // muxes both pins, then brings the UART up
//
// The chip fixes which pins a UART can use, so that is checked here (hal): TX and RX must be this UART's, or it does
// not compile. Which pins a board wires up is the board's business (rp2040/board/Pico.hpp names the defaults).
// UartPlatform<N> is what hal::Uart needs from the chip: the peripheral clock, the block's reset line, a microsecond
// wait and a spin hint; `kInstance` tells Uart::init(tx, rx) which pins are this UART's. Uart takes it as a template
// parameter so the driver stays free of the hardware HALs: the host tests give NativeUart a simulated platform and
// simulated registers instead (tests/support/SimulatedBoard.hpp), through the second constructor.

namespace rp2040::hal {

template <unsigned Instance>
struct UartPlatform {
  static_assert(Instance < 2u, "RP2040 only has UART0 and UART1");

  static constexpr unsigned kInstance = Instance;

  std::uint32_t clock_hz() const noexcept { return Clocks{}.peri_clock_hz(); }
  void reset() const noexcept { Resets{}.reset_block<kBlock>(); }
  void unreset() const noexcept { Resets{}.unreset_block_blocking<kBlock>(); }
  void busy_wait_us(std::uint32_t us) const noexcept { Timer{}.busy_wait_us(us); }
  void tight_loop() const noexcept { asm volatile("" ::: "memory"); }

 private:
  static constexpr ResetBlock kBlock = Instance == 0u ? ResetBlock::Uart0 : ResetBlock::Uart1;
};

using Uart0Platform = UartPlatform<0>;
using Uart1Platform = UartPlatform<1>;

namespace detail {
// Declared before Uart in NativeUart's bases so the platform exists when Uart takes a reference to it.
template <typename Platform>
struct UartPlatformHolder {
  Platform platform;
};
}  // namespace detail

template <unsigned Instance, unsigned TxPin, unsigned RxPin, typename AtomicOps = rp2040::HwAtomicOps,
          typename Platform = UartPlatform<Instance>>
class NativeUart : private detail::UartPlatformHolder<Platform>, public Uart<AtomicOps, Platform> {
  static_assert(pinmap::is_uart_tx(TxPin, Instance),
                "TxPin is not a TX pin of this UART (UART0: GP0/12/16/28, UART1: GP4/8/20/24)");
  static_assert(pinmap::is_uart_rx(RxPin, Instance),
                "RxPin is not an RX pin of this UART (UART0: GP1/13/17/29, UART1: GP5/9/21/25)");

  using Base = Uart<AtomicOps, Platform>;

 public:
  static constexpr auto kPins = std::array{TxPin, RxPin};   // for PinPlan.hpp
  static constexpr auto kPinFunction = GpioFunction::Uart;  // for BinaryInfo.hpp

  // The real block on real hardware.
  NativeUart() noexcept
    requires(std::is_same_v<AtomicOps, rp2040::HwAtomicOps> && std::default_initializable<Platform>)
      : NativeUart(regs::svd::uart<Instance>(), Platform{}, GpioPin<TxPin, AtomicOps>{}, GpioPin<RxPin, AtomicOps>{}) {}

  // Any registers, platform and pins: how the host tests bring a simulated board's UART up.
  NativeUart(typename Base::Regs& regs, Platform platform, GpioPin<TxPin, AtomicOps> tx,
             GpioPin<RxPin, AtomicOps> rx) noexcept
      : detail::UartPlatformHolder<Platform>{std::move(platform)},
        Base(regs, this->detail::UartPlatformHolder<Platform>::platform),
        tx_(std::move(tx)),
        rx_(std::move(rx)) {}

  // Muxes TX and RX to the UART and brings it up; returns the actual baud rate (0 for a stopped clock or zero baud, in
  // which case the pins are left alone). `cfg.rx_pull_up` pulls the idle RX line high.
  std::uint32_t init(const UartConfig& cfg = {}) noexcept { return Base::init(tx_, rx_, cfg); }

  GpioPin<TxPin, AtomicOps>& tx() noexcept { return tx_; }
  GpioPin<RxPin, AtomicOps>& rx() noexcept { return rx_; }

 private:
  GpioPin<TxPin, AtomicOps> tx_;
  GpioPin<RxPin, AtomicOps> rx_;
};

}  // namespace rp2040::hal

#endif  // CONSULATE_RP2040_HAL_NATIVEUART_HPP
