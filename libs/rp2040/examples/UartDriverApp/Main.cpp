#include <bitset>
#include <cstdint>
#include <iomanip>
#include <iostream>

#include "mmio/AtomicOps.hpp"
#include "mmio/Register.hpp"
#include "rp2040/hal/Uart.hpp"

namespace {

// Minimal host platform shim so the example runs on Linux without hardware.
// On RP2040 silicon this wraps hardware_clocks / hardware_resets / rp2040::hal::Timer.
struct DemoPlatform {
  using Regs = rp2040::regs::Uart<mmio::SimulatedRp2040AtomicOps>;

  Regs& regs;
  std::uint32_t last_wait_us = 0;

  std::uint32_t clock_hz() const noexcept { return 125'000'000u; }

  void reset() noexcept {
    mmio::simulate_hw_state(regs.fr, 0x00000090u);  // TXFE=1, RXFE=1
    mmio::simulate_hw_state(regs.cr, 0x00000300u);  // RXE=1, TXE=1, UARTEN=0
    mmio::simulate_hw_state(regs.ifls, 0x00000012u);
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
  using UartRegs = rp2040::regs::Uart<mmio::SimulatedRp2040AtomicOps>;
  using Uart = rp2040::hal::Uart<mmio::SimulatedRp2040AtomicOps, DemoPlatform>;

  UartRegs regs{};
  DemoPlatform platform{regs};
  Uart uart(regs, platform);

  const std::uint32_t actual_baud = uart.init({.baudrate = 115200});
  uart.set_format(rp2040::hal::WordLength::Bits7, rp2040::hal::StopBits::Two, rp2040::hal::Parity::Even);
  uart.set_hw_flow(/*cts=*/true, /*rts=*/true);
  uart.set_irqs_enabled(/*rx_has_data=*/true, /*tx_needs_data=*/false);
  uart.clear_irqs<UartRegs::Icr::RxIc, UartRegs::Icr::RtIc>();
  uart.puts("Hello RP2040");

  print_reg("UARTIBRD", regs.ibrd.read());
  print_reg("UARTFBRD", regs.fbrd.read());
  print_reg("UARTLCR_H", regs.lcr_h.read());
  print_reg("UARTCR", regs.cr.read());
  print_reg("UARTIFLS", regs.ifls.read());
  print_reg("UARTIMSC", regs.imsc.read());
  print_reg("UARTDMACR", regs.dmacr.read());

  std::cout << "\nConfigured baudrate : " << actual_baud << " Hz\n"
            << "LCR drain wait      : " << platform.last_wait_us << " us\n";

  return 0;
}
