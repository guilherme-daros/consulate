#ifndef CONSULATE_RP2040_HAL_UARTPLATFORM_HPP
#define CONSULATE_RP2040_HAL_UARTPLATFORM_HPP

#include <cstdint>

#include "mmio/AtomicOps.hpp"
#include "rp2040/hal/Clocks.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/Uart.hpp"

// What hal::Uart needs from the chip for one PL011 on real hardware: the peripheral clock, the block's reset line, a
// microsecond wait and a spin hint. Uart itself takes it as a template parameter so the driver stays free of the
// hardware HALs (the host tests give it a simulated platform instead, tests/support/SimulatedPlatform.hpp).
// `kInstance` tells Uart::init(tx, rx) which pins are this UART's.
//
//   auto platform = rp2040::hal::Uart0Platform{};
//   auto uart = rp2040::hal::NativeUart<0>{rp2040::regs::uart<0>(), platform};
//   uart.init(tx_pin, rx_pin, {.baudrate = 115200});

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

// The PL011 `Instance` on real hardware.
template <unsigned Instance>
using NativeUart = Uart<mmio::Rp2040AtomicOps, UartPlatform<Instance>>;

}  // namespace rp2040::hal

#endif  // CONSULATE_RP2040_HAL_UARTPLATFORM_HPP
