#ifndef CONSULATE_RP2040_REGS_TYPES_NVIC_HPP
#define CONSULATE_RP2040_REGS_TYPES_NVIC_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>
#include "mmio/AtomicOps.hpp"

// Interrupt numbers, vector table layout and the NVIC mask helpers. PPB has no APB atomic aliases.

namespace rp2040::regs {

inline constexpr std::size_t kIrqCount = 32u;
inline constexpr std::size_t kVtableFirstIrq = 16u;
inline constexpr std::size_t kVtableEntryCount = kVtableFirstIrq + kIrqCount;

enum class Irq : std::uint8_t {
  Timer0 = 0,
  Timer1 = 1,
  Timer2 = 2,
  Timer3 = 3,
  PwmWrap = 4,
  UsbCtrl = 5,
  Xip = 6,
  Pio0Irq0 = 7,
  Pio0Irq1 = 8,
  Pio1Irq0 = 9,
  Pio1Irq1 = 10,
  Dma0 = 11,
  Dma1 = 12,
  IoBank0 = 13,
  IoQspi = 14,
  SioProc0 = 15,
  SioProc1 = 16,
  Clocks = 17,
  Spi0 = 18,
  Spi1 = 19,
  Uart0 = 20,
  Uart1 = 21,
  AdcFifo = 22,
  I2c0 = 23,
  I2c1 = 24,
  Rtc = 25,
  Spare0 = 26,
  Spare1 = 27,
  Spare2 = 28,
  Spare3 = 29,
  Spare4 = 30,
  Spare5 = 31,
};

// Mixed into svd::Nvic.
template <typename Derived, typename AtomicOps>
struct NvicMaskOps {
  // Write-1-to-set / write-1-to-clear helpers with faithful simulation on host.
  void set_enable_mask(std::uint32_t mask) noexcept {
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      const std::uint32_t next = self().iser.read() | mask;
      self().iser.write_raw(next);
      self().icer.write_raw(next);
    } else {
      self().iser.write_raw(mask);
    }
  }

  void clear_enable_mask(std::uint32_t mask) noexcept {
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      const std::uint32_t next = self().iser.read() & ~mask;
      self().iser.write_raw(next);
      self().icer.write_raw(next);
    } else {
      self().icer.write_raw(mask);
    }
  }

  void set_pending_mask(std::uint32_t mask) noexcept {
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      const std::uint32_t next = self().ispr.read() | mask;
      self().ispr.write_raw(next);
      self().icpr.write_raw(next);
    } else {
      self().ispr.write_raw(mask);
    }
  }

  void clear_pending_mask(std::uint32_t mask) noexcept {
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      const std::uint32_t next = self().ispr.read() & ~mask;
      self().ispr.write_raw(next);
      self().icpr.write_raw(next);
    } else {
      self().icpr.write_raw(mask);
    }
  }

 private:
  [[nodiscard]] Derived& self() noexcept { return static_cast<Derived&>(*this); }
};

}  // namespace rp2040::regs

#endif
