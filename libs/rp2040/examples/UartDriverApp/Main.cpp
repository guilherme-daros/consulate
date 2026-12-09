#include <bitset>
#include <cstdint>
#include <iomanip>
#include <iostream>

#include "mmio/AtomicOps.hpp"
#include "mmio/Register.hpp"
#include "rp2040/Uart.hpp"
#include "rp2040/UartDriver.hpp"

namespace {

// Minimal host platform shim so the example runs on Linux without hardware.
// On RP2040 silicon this wraps hardware_clocks / hardware_resets / hardware_timer.
struct DemoPlatform {
  using Hw = rp2040::UartHw<mmio::SimulatedRp2040AtomicOps>;

  Hw& hw;
  std::uint32_t last_wait_us = 0;

  std::uint32_t clock_hz() const noexcept { return 125'000'000u; }

  void reset() noexcept {
    mmio::simulate_hw_state(hw.fr, 0x00000090u);  // TXFE=1, RXFE=1
    mmio::simulate_hw_state(hw.cr, 0x00000300u);  // RXE=1, TXE=1, UARTEN=0
    mmio::simulate_hw_state(hw.ifls, 0x00000012u);
  }

  void unreset() noexcept {}
  void busy_wait_us(std::uint32_t us) noexcept { last_wait_us = us; }
  void tight_loop() const noexcept {}
};

void print_reg(const char* name, std::uint32_t val) {
  std::cout << std::left << std::setw(10) << name << ": 0x" << std::right << std::hex << std::setw(8)
            << std::setfill('0') << val << " (" << std::bitset<16>(val) << ")\n"
            << std::dec << std::setfill(' ');
}

}  // namespace

int main() {
  using Uart = rp2040::UartHw<mmio::SimulatedRp2040AtomicOps>;
  using Driver = rp2040::UartDriver<mmio::SimulatedRp2040AtomicOps, DemoPlatform>;

  Uart hw{};
  DemoPlatform platform{hw};
  Driver uart(hw, platform);

  const std::uint32_t actual_baud = uart.init({.baudrate = 115200});
  uart.set_format(rp2040::WordLength::Bits7, rp2040::StopBits::Two, rp2040::Parity::Even);
  uart.set_hw_flow(/*cts=*/true, /*rts=*/true);
  uart.set_irqs_enabled(/*rx_has_data=*/true, /*tx_needs_data=*/false);
  uart.clear_irqs<Uart::Icr::RxIc, Uart::Icr::RtIc>();
  uart.puts("Hello RP2040");

  print_reg("UARTIBRD", hw.ibrd.read());
  print_reg("UARTFBRD", hw.fbrd.read());
  print_reg("UARTLCR_H", hw.lcr_h.read());
  print_reg("UARTCR", hw.cr.read());
  print_reg("UARTIFLS", hw.ifls.read());
  print_reg("UARTIMSC", hw.imsc.read());
  print_reg("UARTDMACR", hw.dmacr.read());

  std::cout << "\nConfigured baudrate : " << actual_baud << " Hz\n"
            << "LCR drain wait      : " << platform.last_wait_us << " us\n";

  return 0;
}
