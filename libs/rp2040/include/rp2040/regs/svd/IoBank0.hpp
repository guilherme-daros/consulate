#ifndef CONSULATE_RP2040_REGS_SVD_IOBANK0_HPP
#define CONSULATE_RP2040_REGS_SVD_IOBANK0_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"
#include "rp2040/regs/types/IoBank0.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: IO_BANK0

namespace rp2040::regs::svd {

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct IoBank0 : rp2040::regs::IoIrqCtrlAccess<IoBank0<AtomicOps>, AtomicOps> {
  struct PinRegs {
    struct Status : mmio::Register<Status, mmio::access::RO, AtomicOps> {
      using Outfromperi = mmio::FlagField<Status, 8>;
      using Outtopad = mmio::FlagField<Status, 9>;
      using Oefromperi = mmio::FlagField<Status, 12>;
      using Oetopad = mmio::FlagField<Status, 13>;
      using Infrompad = mmio::FlagField<Status, 17>;
      using Intoperi = mmio::FlagField<Status, 19>;
      using Irqfrompad = mmio::FlagField<Status, 24>;
      using Irqtoproc = mmio::FlagField<Status, 26>;
    };
    struct Ctrl : mmio::Register<Ctrl, mmio::access::RW, AtomicOps> {
      using Funcsel = mmio::EnumField<Ctrl, 0, 5, rp2040::regs::GpioFunction>;
      using Outover = mmio::EnumField<Ctrl, 8, 2, rp2040::regs::SignalOverride>;
      using Oeover = mmio::EnumField<Ctrl, 12, 2, rp2040::regs::SignalOverride>;
      using Inover = mmio::EnumField<Ctrl, 16, 2, rp2040::regs::SignalOverride>;
      using Irqover = mmio::EnumField<Ctrl, 28, 2, rp2040::regs::SignalOverride>;
    };

    Status status;  // 0x0000
    Ctrl ctrl;  // 0x0004
  };
  struct RawIntrReg : mmio::Register<RawIntrReg, mmio::access::RW1C, AtomicOps> {};
  struct IrqCtrl {
    struct IrqMaskReg : mmio::Register<IrqMaskReg, mmio::access::RW, AtomicOps> {};
    struct IrqStatusReg : mmio::Register<IrqStatusReg, mmio::access::RO, AtomicOps> {};

    IrqMaskReg inte[4];  // 0x0000
    IrqMaskReg intf[4];  // 0x0010
    IrqStatusReg ints[4];  // 0x0020
  };

  PinRegs io[30];  // 0x0000
  RawIntrReg intr[4];  // 0x00f0
  IrqCtrl proc0_irq_ctrl;  // 0x0100
  IrqCtrl proc1_irq_ctrl;  // 0x0130
  IrqCtrl dormant_wake_irq_ctrl;  // 0x0160
};

inline constexpr std::uintptr_t kIoBank0Base = 0x40014000u;
inline IoBank0<mmio::Rp2040AtomicOps>& io_bank0() noexcept {
  return addr::mmio_at<IoBank0<mmio::Rp2040AtomicOps>, kIoBank0Base>();
}

using HwIoBank0 = IoBank0<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwIoBank0>);
static_assert(sizeof(HwIoBank0) == 0x0190);
static_assert(offsetof(HwIoBank0, io) == 0x0000);
static_assert(std::extent_v<decltype(HwIoBank0::io)> == rp2040::regs::kNumBank0Gpios);
static_assert(sizeof(HwIoBank0::PinRegs) == 0x0008);
static_assert(offsetof(HwIoBank0::PinRegs, status) == 0x0000);
static_assert(offsetof(HwIoBank0::PinRegs, ctrl) == 0x0004);
static_assert(offsetof(HwIoBank0, intr) == 0x00f0);
static_assert(offsetof(HwIoBank0, proc0_irq_ctrl) == 0x0100);
static_assert(sizeof(HwIoBank0::IrqCtrl) == 0x0030);
static_assert(offsetof(HwIoBank0::IrqCtrl, inte) == 0x0000);
static_assert(offsetof(HwIoBank0::IrqCtrl, intf) == 0x0010);
static_assert(offsetof(HwIoBank0::IrqCtrl, ints) == 0x0020);
static_assert(offsetof(HwIoBank0, proc1_irq_ctrl) == 0x0130);
static_assert(offsetof(HwIoBank0, dormant_wake_irq_ctrl) == 0x0160);

}  // namespace rp2040::regs::svd

#endif
