#ifndef CONSULATE_RP2040_REGS_IOBANK0_HPP
#define CONSULATE_RP2040_REGS_IOBANK0_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// RP2040 User Bank 0 IO register block matching pico-sdk:
//   - src/rp2040/hardware_regs/include/hardware/regs/io_bank0.h
//   - src/rp2040/hardware_structs/include/hardware/structs/io_bank0.h

namespace rp2040::regs {

inline constexpr unsigned kNumBank0Gpios = 30u;

enum class GpioFunction : std::uint32_t {
  Xip = 0,
  Spi = 1,
  Uart = 2,
  I2c = 3,
  Pwm = 4,
  Sio = 5,
  Pio0 = 6,
  Pio1 = 7,
  Gpck = 8,
  Usb = 9,
  Null = 0x1f,
};

enum class SignalOverride : std::uint32_t {
  Normal = 0,
  Invert = 1,
  Low = 2,
  High = 3,
};

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct IoBank0 {
  // GPIO status register (read-only)
  struct Status : mmio::Register<Status, mmio::access::RO, AtomicOps> {
    using OutFromPeri = mmio::FlagField<Status, 8>;  // [8]  OUTFROMPERI
    using OutToPad = mmio::FlagField<Status, 9>;     // [9]  OUTTOPAD
    using OeFromPeri = mmio::FlagField<Status, 12>;  // [12] OEFROMPERI
    using OeToPad = mmio::FlagField<Status, 13>;     // [13] OETOPAD
    using InFromPad = mmio::FlagField<Status, 17>;   // [17] INFROMPAD
    using InToPeri = mmio::FlagField<Status, 19>;    // [19] INTOPERI
    using IrqFromPad = mmio::FlagField<Status, 24>;  // [24] IRQFROMPAD
    using IrqToProc = mmio::FlagField<Status, 26>;   // [26] IRQTOPROC
  };

  // GPIO control register: function select + signal overrides
  struct Ctrl : mmio::Register<Ctrl, mmio::access::RW, AtomicOps> {
    using FuncSel = mmio::EnumField<Ctrl, 0, 5, GpioFunction>;     // [4:0]   FUNCSEL
    using OutOver = mmio::EnumField<Ctrl, 8, 2, SignalOverride>;   // [9:8]   OUTOVER
    using OeOver = mmio::EnumField<Ctrl, 12, 2, SignalOverride>;   // [13:12] OEOVER
    using InOver = mmio::EnumField<Ctrl, 16, 2, SignalOverride>;   // [17:16] INOVER
    using IrqOver = mmio::EnumField<Ctrl, 28, 2, SignalOverride>;  // [29:28] IRQOVER
  };

  struct PinRegs {
    Status status;
    Ctrl ctrl;
  };

  // Raw interrupts (readable + write-1-to-clear; 8 GPIOs x 4 event bits per word)
  struct RawIntrReg : mmio::Register<RawIntrReg, mmio::access::RW1C, AtomicOps> {};
  struct IrqMaskReg : mmio::Register<IrqMaskReg, mmio::access::RW, AtomicOps> {};
  struct IrqStatusReg : mmio::Register<IrqStatusReg, mmio::access::RO, AtomicOps> {};

  struct IrqCtrl {
    IrqMaskReg inte[4];
    IrqMaskReg intf[4];
    IrqStatusReg ints[4];
  };

  PinRegs io[kNumBank0Gpios];
  RawIntrReg intr[4];
  IrqCtrl proc0_irq_ctrl;
  IrqCtrl proc1_irq_ctrl;
  IrqCtrl dormant_wake_irq_ctrl;

  IrqCtrl& irq_ctrl_for_core(std::uint32_t core) noexcept { return (core == 0u) ? proc0_irq_ctrl : proc1_irq_ctrl; }
  const IrqCtrl& irq_ctrl_for_core(std::uint32_t core) const noexcept {
    return (core == 0u) ? proc0_irq_ctrl : proc1_irq_ctrl;
  }
};

inline IoBank0<mmio::Rp2040AtomicOps>& io_bank0() noexcept {
  return addr::mmio_at<IoBank0<mmio::Rp2040AtomicOps>, addr::kIoBank0>();
}

using HwIoBank0 = IoBank0<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwIoBank0>);
static_assert(sizeof(HwIoBank0) == 0x0190);
static_assert(offsetof(HwIoBank0, io) == 0x0000);
static_assert(offsetof(HwIoBank0, intr) == 0x00f0);
static_assert(offsetof(HwIoBank0, proc0_irq_ctrl) == 0x0100);
static_assert(offsetof(HwIoBank0, proc1_irq_ctrl) == 0x0130);
static_assert(offsetof(HwIoBank0, dormant_wake_irq_ctrl) == 0x0160);

}  // namespace rp2040::regs

#endif
