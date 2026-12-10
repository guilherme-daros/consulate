#ifndef CONSULATE_RP2040_REGS_NVIC_HPP
#define CONSULATE_RP2040_REGS_NVIC_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// RP2040 Cortex-M0+ NVIC and System Control Block (SCB) register maps matching pico-sdk:
//   - src/rp2040/hardware_regs/include/hardware/regs/intctrl.h
//   - src/rp2040/hardware_regs/include/hardware/regs/m0plus.h
//   - src/rp2040/hardware_structs/include/hardware/structs/nvic.h
//   - src/rp2040/hardware_structs/include/hardware/structs/scb.h
//
// Important hardware note: PPB (0xe0000000) sits on the Cortex-M0+ private peripheral
// bus and does NOT support RP2040's +0x1000/+0x2000/+0x3000 APB atomic aliases. All
// writable registers therefore use mmio::access::Fifo (direct 32-bit read/write only).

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

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Nvic {
  struct Iser : mmio::Register<Iser, mmio::access::Fifo, AtomicOps> {};
  struct Icer : mmio::Register<Icer, mmio::access::Fifo, AtomicOps> {};
  struct Ispr : mmio::Register<Ispr, mmio::access::Fifo, AtomicOps> {};
  struct Icpr : mmio::Register<Icpr, mmio::access::Fifo, AtomicOps> {};
  struct Ipr : mmio::Register<Ipr, mmio::access::Fifo, AtomicOps> {};

  Iser iser;                // 0x0000 (PPB + 0xe100)
  std::uint32_t _pad0[31];  // 0x0004..0x007c
  Icer icer;                // 0x0080 (PPB + 0xe180)
  std::uint32_t _pad1[31];  // 0x0084..0x00fc
  Ispr ispr;                // 0x0100 (PPB + 0xe200)
  std::uint32_t _pad2[31];  // 0x0104..0x017c
  Icpr icpr;                // 0x0180 (PPB + 0xe280)
  std::uint32_t _pad3[95];  // 0x0184..0x02fc
  Ipr ipr[8];               // 0x0300..0x031c (PPB + 0xe400..0xe41c)

  // Write-1-to-set / write-1-to-clear helpers with faithful simulation on host.
  void set_enable_mask(std::uint32_t mask) noexcept {
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      const std::uint32_t next = iser.read() | mask;
      iser.write_raw(next);
      icer.write_raw(next);
    } else {
      iser.write_raw(mask);
    }
  }

  void clear_enable_mask(std::uint32_t mask) noexcept {
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      const std::uint32_t next = iser.read() & ~mask;
      iser.write_raw(next);
      icer.write_raw(next);
    } else {
      icer.write_raw(mask);
    }
  }

  void set_pending_mask(std::uint32_t mask) noexcept {
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      const std::uint32_t next = ispr.read() | mask;
      ispr.write_raw(next);
      icpr.write_raw(next);
    } else {
      ispr.write_raw(mask);
    }
  }

  void clear_pending_mask(std::uint32_t mask) noexcept {
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      const std::uint32_t next = ispr.read() & ~mask;
      ispr.write_raw(next);
      icpr.write_raw(next);
    } else {
      icpr.write_raw(mask);
    }
  }
};

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Scb {
  struct Cpuid : mmio::Register<Cpuid, mmio::access::RO, AtomicOps> {};
  struct Icsr : mmio::Register<Icsr, mmio::access::Fifo, AtomicOps> {};
  struct Vtor : mmio::Register<Vtor, mmio::access::Fifo, AtomicOps> {};
  struct Aircr : mmio::Register<Aircr, mmio::access::Fifo, AtomicOps> {};
  struct Scr : mmio::Register<Scr, mmio::access::Fifo, AtomicOps> {};

  Cpuid cpuid;  // 0x0000 (PPB + 0xed00)
  Icsr icsr;    // 0x0004 (PPB + 0xed04)
  Vtor vtor;    // 0x0008 (PPB + 0xed08)
  Aircr aircr;  // 0x000c (PPB + 0xed0c)
  Scr scr;      // 0x0010 (PPB + 0xed10)
};

inline Nvic<mmio::Rp2040AtomicOps>& nvic() noexcept {
  return addr::mmio_at<Nvic<mmio::Rp2040AtomicOps>, addr::kNvic>();
}

inline Scb<mmio::Rp2040AtomicOps>& scb() noexcept { return addr::mmio_at<Scb<mmio::Rp2040AtomicOps>, addr::kScb>(); }

using HwNvic = Nvic<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwNvic>);
static_assert(sizeof(HwNvic) == 0x0320);
static_assert(offsetof(HwNvic, iser) == 0x0000);
static_assert(offsetof(HwNvic, icer) == 0x0080);
static_assert(offsetof(HwNvic, ispr) == 0x0100);
static_assert(offsetof(HwNvic, icpr) == 0x0180);
static_assert(offsetof(HwNvic, ipr) == 0x0300);

using HwScb = Scb<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwScb>);
static_assert(sizeof(HwScb) == 0x0014);
static_assert(offsetof(HwScb, cpuid) == 0x0000);
static_assert(offsetof(HwScb, icsr) == 0x0004);
static_assert(offsetof(HwScb, vtor) == 0x0008);
static_assert(offsetof(HwScb, aircr) == 0x000c);
static_assert(offsetof(HwScb, scr) == 0x0010);

}  // namespace rp2040::regs

#endif
