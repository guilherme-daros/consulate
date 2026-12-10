#ifndef CONSULATE_RP2040_REGS_SVD_RTC_HPP
#define CONSULATE_RP2040_REGS_SVD_RTC_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: RTC (Register block to control RTC)

namespace rp2040::regs::svd {

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Rtc {
  struct ClkdivM1 : mmio::Register<ClkdivM1, mmio::access::RW, AtomicOps> {
    using ClkdivM1Field = mmio::Field<ClkdivM1, 0, 16>;
  };
  struct Setup0 : mmio::Register<Setup0, mmio::access::RW, AtomicOps> {
    using Day = mmio::Field<Setup0, 0, 5>;
    using Month = mmio::Field<Setup0, 8, 4>;
    using Year = mmio::Field<Setup0, 12, 12>;
  };
  struct Setup1 : mmio::Register<Setup1, mmio::access::RW, AtomicOps> {
    using Sec = mmio::Field<Setup1, 0, 6>;
    using Min = mmio::Field<Setup1, 8, 6>;
    using Hour = mmio::Field<Setup1, 16, 5>;
    using Dotw = mmio::Field<Setup1, 24, 3>;
  };
  struct Ctrl : mmio::Register<Ctrl, mmio::access::RW, AtomicOps> {
    using RtcEnable = mmio::FlagField<Ctrl, 0>;
    using RtcActive = mmio::FlagField<Ctrl, 1>;
    using Load = mmio::FlagField<Ctrl, 4>;
    using ForceNotleapyear = mmio::FlagField<Ctrl, 8>;
  };
  struct IrqSetup0 : mmio::Register<IrqSetup0, mmio::access::RW, AtomicOps> {
    using Day = mmio::Field<IrqSetup0, 0, 5>;
    using Month = mmio::Field<IrqSetup0, 8, 4>;
    using Year = mmio::Field<IrqSetup0, 12, 12>;
    using DayEna = mmio::FlagField<IrqSetup0, 24>;
    using MonthEna = mmio::FlagField<IrqSetup0, 25>;
    using YearEna = mmio::FlagField<IrqSetup0, 26>;
    using MatchEna = mmio::FlagField<IrqSetup0, 28>;
    using MatchActive = mmio::FlagField<IrqSetup0, 29>;
  };
  struct IrqSetup1 : mmio::Register<IrqSetup1, mmio::access::RW, AtomicOps> {
    using Sec = mmio::Field<IrqSetup1, 0, 6>;
    using Min = mmio::Field<IrqSetup1, 8, 6>;
    using Hour = mmio::Field<IrqSetup1, 16, 5>;
    using Dotw = mmio::Field<IrqSetup1, 24, 3>;
    using SecEna = mmio::FlagField<IrqSetup1, 28>;
    using MinEna = mmio::FlagField<IrqSetup1, 29>;
    using HourEna = mmio::FlagField<IrqSetup1, 30>;
    using DotwEna = mmio::FlagField<IrqSetup1, 31>;
  };
  struct Rtc1 : mmio::Register<Rtc1, mmio::access::RO, AtomicOps> {
    using Day = mmio::Field<Rtc1, 0, 5>;
    using Month = mmio::Field<Rtc1, 8, 4>;
    using Year = mmio::Field<Rtc1, 12, 12>;
  };
  struct Rtc0 : mmio::Register<Rtc0, mmio::access::RO, AtomicOps> {
    using Sec = mmio::Field<Rtc0, 0, 6>;
    using Min = mmio::Field<Rtc0, 8, 6>;
    using Hour = mmio::Field<Rtc0, 16, 5>;
    using Dotw = mmio::Field<Rtc0, 24, 3>;
  };
  struct Intr : mmio::Register<Intr, mmio::access::RO, AtomicOps> {
    using Rtc = mmio::FlagField<Intr, 0>;
  };
  struct Inte : mmio::Register<Inte, mmio::access::RW, AtomicOps> {
    using Rtc = mmio::FlagField<Inte, 0>;
  };
  struct Intf : mmio::Register<Intf, mmio::access::RW, AtomicOps> {
    using Rtc = mmio::FlagField<Intf, 0>;
  };
  struct Ints : mmio::Register<Ints, mmio::access::RO, AtomicOps> {
    using Rtc = mmio::FlagField<Ints, 0>;
  };

  ClkdivM1 clkdiv_m1;  // 0x0000
  Setup0 setup_0;  // 0x0004
  Setup1 setup_1;  // 0x0008
  Ctrl ctrl;  // 0x000c
  IrqSetup0 irq_setup_0;  // 0x0010
  IrqSetup1 irq_setup_1;  // 0x0014
  Rtc1 rtc_1;  // 0x0018
  Rtc0 rtc_0;  // 0x001c
  Intr intr;  // 0x0020
  Inte inte;  // 0x0024
  Intf intf;  // 0x0028
  Ints ints;  // 0x002c
};

inline constexpr std::uintptr_t kRtcBase = 0x4005c000u;
inline Rtc<mmio::Rp2040AtomicOps>& rtc() noexcept {
  return addr::mmio_at<Rtc<mmio::Rp2040AtomicOps>, kRtcBase>();
}

using HwRtc = Rtc<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwRtc>);
static_assert(sizeof(HwRtc) == 0x0030);
static_assert(offsetof(HwRtc, clkdiv_m1) == 0x0000);
static_assert(offsetof(HwRtc, setup_0) == 0x0004);
static_assert(offsetof(HwRtc, setup_1) == 0x0008);
static_assert(offsetof(HwRtc, ctrl) == 0x000c);
static_assert(offsetof(HwRtc, irq_setup_0) == 0x0010);
static_assert(offsetof(HwRtc, irq_setup_1) == 0x0014);
static_assert(offsetof(HwRtc, rtc_1) == 0x0018);
static_assert(offsetof(HwRtc, rtc_0) == 0x001c);
static_assert(offsetof(HwRtc, intr) == 0x0020);
static_assert(offsetof(HwRtc, inte) == 0x0024);
static_assert(offsetof(HwRtc, intf) == 0x0028);
static_assert(offsetof(HwRtc, ints) == 0x002c);

}  // namespace rp2040::regs::svd

#endif
