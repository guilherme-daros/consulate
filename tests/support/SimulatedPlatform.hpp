#ifndef CONSULATE_TESTS_SUPPORT_SIMULATEDPLATFORM_HPP
#define CONSULATE_TESTS_SUPPORT_SIMULATEDPLATFORM_HPP

#include <cstdint>

#include "mmio/AtomicOps.hpp"
#include "mmio/Register.hpp"
#include "rp2040/regs/svd/Uart.hpp"

namespace test_support {

// Host-side mock of RP2040 clocks, resets, and busy-wait timer for unit tests.
struct SimulatedPlatform {
  using Regs = rp2040::regs::svd::Uart<mmio::SimulatedRp2040AtomicOps>;
  static constexpr unsigned kInstance = 0u;

  Regs& regs;
  std::uint32_t peri_clock_hz = 125'000'000u;
  std::uint32_t resets = 0;
  std::uint32_t unresets = 0;
  std::uint32_t total_wait_us = 0;

  std::uint32_t clock_hz() const noexcept { return peri_clock_hz; }

  void reset() noexcept {
    ++resets;
    mmio::simulate_hw_state(regs.dr, 0x00000000u);
    mmio::simulate_hw_state(regs.rsr, 0x00000000u);
    mmio::simulate_hw_state(regs.fr, 0x00000090u);  // TXFE=1, RXFE=1
    mmio::simulate_hw_state(regs.ilpr, 0x00000000u);
    mmio::simulate_hw_state(regs.ibrd, 0x00000000u);
    mmio::simulate_hw_state(regs.fbrd, 0x00000000u);
    mmio::simulate_hw_state(regs.lcr_h, 0x00000000u);
    mmio::simulate_hw_state(regs.cr, 0x00000300u);  // RXE=1, TXE=1, UARTEN=0
    mmio::simulate_hw_state(regs.ifls, 0x00000012u);
    mmio::simulate_hw_state(regs.imsc, 0x00000000u);
    mmio::simulate_hw_state(regs.ris, 0x00000000u);
    mmio::simulate_hw_state(regs.mis, 0x00000000u);
    mmio::simulate_hw_state(regs.dmacr, 0x00000000u);
  }

  void unreset() noexcept { ++unresets; }
  void busy_wait_us(std::uint32_t us) noexcept { total_wait_us += us; }
  void tight_loop() const noexcept {}
};

}  // namespace test_support

#endif
