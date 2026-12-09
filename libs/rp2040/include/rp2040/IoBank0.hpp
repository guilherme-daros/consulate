#ifndef PICO_RP2040_IOBANK0_HPP
#define PICO_RP2040_IOBANK0_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"

// RP2040 User Bank 0 IO register block matching pico-sdk:
//   - src/rp2040/hardware_regs/include/hardware/regs/io_bank0.h
//   - src/rp2040/hardware_structs/include/hardware/structs/io_bank0.h

namespace rp2040 {

inline constexpr std::uintptr_t kIoBank0Base = 0x40014000u;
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
struct IoBank0Hw {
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

  struct IntrReg : mmio::Register<IntrReg, mmio::access::RW, AtomicOps> {};
  struct IrqStatusReg : mmio::Register<IrqStatusReg, mmio::access::RO, AtomicOps> {};

  struct IrqCtrl {
    IntrReg inte[4];
    IntrReg intf[4];
    IrqStatusReg ints[4];
  };

  PinRegs io[kNumBank0Gpios];
  IntrReg intr[4];
  IrqCtrl proc0_irq_ctrl;
  IrqCtrl proc1_irq_ctrl;
  IrqCtrl dormant_wake_irq_ctrl;
};

inline IoBank0Hw<mmio::Rp2040AtomicOps>& io_bank0() noexcept {
  return *reinterpret_cast<IoBank0Hw<mmio::Rp2040AtomicOps>*>(kIoBank0Base);
}

using HwIoBank0 = IoBank0Hw<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwIoBank0>);
static_assert(sizeof(HwIoBank0) == 0x0190);
static_assert(offsetof(HwIoBank0, io) == 0x0000);
static_assert(offsetof(HwIoBank0, intr) == 0x00f0);
static_assert(offsetof(HwIoBank0, proc0_irq_ctrl) == 0x0100);
static_assert(offsetof(HwIoBank0, proc1_irq_ctrl) == 0x0130);
static_assert(offsetof(HwIoBank0, dormant_wake_irq_ctrl) == 0x0160);

}  // namespace rp2040

#endif
