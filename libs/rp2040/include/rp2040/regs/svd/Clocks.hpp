#ifndef CONSULATE_RP2040_REGS_SVD_CLOCKS_HPP
#define CONSULATE_RP2040_REGS_SVD_CLOCKS_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"
#include "rp2040/regs/types/Clocks.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: CLOCKS

namespace rp2040::regs::svd {

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Clocks : rp2040::regs::ClockSliceAccess<Clocks<AtomicOps>, AtomicOps> {
  struct ClockSlice {
    struct Ctrl : mmio::Register<Ctrl, mmio::access::RW, AtomicOps> {
      using Src = mmio::Field<Ctrl, 0, 2>;
      using Auxsrc = mmio::Field<Ctrl, 5, 4>;
      using Kill = mmio::FlagField<Ctrl, 10>;
      using Enable = mmio::FlagField<Ctrl, 11>;
      using Dc50 = mmio::FlagField<Ctrl, 12>;
      using Phase = mmio::Field<Ctrl, 16, 2>;
      using Nudge = mmio::FlagField<Ctrl, 20>;
    };
    struct Div : mmio::Register<Div, mmio::access::RW, AtomicOps> {
      using Frac = mmio::Field<Div, 0, 8>;
      using Int_ = mmio::Field<Div, 8, 24>;
    };
    struct Selected : mmio::Register<Selected, mmio::access::RO, AtomicOps> {
      using Value = mmio::Field<Selected, 0, 32>;
    };

    Ctrl ctrl;  // 0x0000
    Div div;  // 0x0004
    Selected selected;  // 0x0008
  };
  struct Resus {
    struct Ctrl : mmio::Register<Ctrl, mmio::access::RW, AtomicOps> {
      using Timeout = mmio::Field<Ctrl, 0, 8>;
      using Enable = mmio::FlagField<Ctrl, 8>;
      using Frce = mmio::FlagField<Ctrl, 12>;
      using Clear = mmio::FlagField<Ctrl, 16>;
    };
    struct Status : mmio::Register<Status, mmio::access::RO, AtomicOps> {
      using Resussed = mmio::FlagField<Status, 0>;
    };

    Ctrl ctrl;  // 0x0000
    Status status;  // 0x0004
  };
  struct FreqCounter {
    struct RefKhz : mmio::Register<RefKhz, mmio::access::RW, AtomicOps> {
      using Value = mmio::Field<RefKhz, 0, 20>;
    };
    struct MinKhz : mmio::Register<MinKhz, mmio::access::RW, AtomicOps> {
      using Value = mmio::Field<MinKhz, 0, 25>;
    };
    struct MaxKhz : mmio::Register<MaxKhz, mmio::access::RW, AtomicOps> {
      using Value = mmio::Field<MaxKhz, 0, 25>;
    };
    struct Delay : mmio::Register<Delay, mmio::access::RW, AtomicOps> {
      using Value = mmio::Field<Delay, 0, 3>;
    };
    struct Interval : mmio::Register<Interval, mmio::access::RW, AtomicOps> {
      using Value = mmio::Field<Interval, 0, 4>;
    };
    struct Src : mmio::Register<Src, mmio::access::RW, AtomicOps> {
      using Value = mmio::EnumField<Src, 0, 8, rp2040::regs::Fc0Src>;
    };
    struct Status : mmio::Register<Status, mmio::access::RO, AtomicOps> {
      using Pass = mmio::FlagField<Status, 0>;
      using Done = mmio::FlagField<Status, 4>;
      using Running = mmio::FlagField<Status, 8>;
      using Waiting = mmio::FlagField<Status, 12>;
      using Fail = mmio::FlagField<Status, 16>;
      using Slow = mmio::FlagField<Status, 20>;
      using Fast = mmio::FlagField<Status, 24>;
      using Died = mmio::FlagField<Status, 28>;
    };
    struct Result : mmio::Register<Result, mmio::access::RO, AtomicOps> {
      using Frac = mmio::Field<Result, 0, 5>;
      using Khz = mmio::Field<Result, 5, 25>;
    };

    RefKhz ref_khz;  // 0x0000
    MinKhz min_khz;  // 0x0004
    MaxKhz max_khz;  // 0x0008
    Delay delay;  // 0x000c
    Interval interval;  // 0x0010
    Src src;  // 0x0014
    Status status;  // 0x0018
    Result result;  // 0x001c
  };
  struct WakeEn0 : mmio::Register<WakeEn0, mmio::access::RW, AtomicOps> {
    using ClkSysClocks = mmio::FlagField<WakeEn0, 0>;
    using ClkAdcAdc = mmio::FlagField<WakeEn0, 1>;
    using ClkSysAdc = mmio::FlagField<WakeEn0, 2>;
    using ClkSysBusctrl = mmio::FlagField<WakeEn0, 3>;
    using ClkSysBusfabric = mmio::FlagField<WakeEn0, 4>;
    using ClkSysDma = mmio::FlagField<WakeEn0, 5>;
    using ClkSysI2c0 = mmio::FlagField<WakeEn0, 6>;
    using ClkSysI2c1 = mmio::FlagField<WakeEn0, 7>;
    using ClkSysIo = mmio::FlagField<WakeEn0, 8>;
    using ClkSysJtag = mmio::FlagField<WakeEn0, 9>;
    using ClkSysVregAndChipReset = mmio::FlagField<WakeEn0, 10>;
    using ClkSysPads = mmio::FlagField<WakeEn0, 11>;
    using ClkSysPio0 = mmio::FlagField<WakeEn0, 12>;
    using ClkSysPio1 = mmio::FlagField<WakeEn0, 13>;
    using ClkSysPllSys = mmio::FlagField<WakeEn0, 14>;
    using ClkSysPllUsb = mmio::FlagField<WakeEn0, 15>;
    using ClkSysPsm = mmio::FlagField<WakeEn0, 16>;
    using ClkSysPwm = mmio::FlagField<WakeEn0, 17>;
    using ClkSysResets = mmio::FlagField<WakeEn0, 18>;
    using ClkSysRom = mmio::FlagField<WakeEn0, 19>;
    using ClkSysRosc = mmio::FlagField<WakeEn0, 20>;
    using ClkRtcRtc = mmio::FlagField<WakeEn0, 21>;
    using ClkSysRtc = mmio::FlagField<WakeEn0, 22>;
    using ClkSysSio = mmio::FlagField<WakeEn0, 23>;
    using ClkPeriSpi0 = mmio::FlagField<WakeEn0, 24>;
    using ClkSysSpi0 = mmio::FlagField<WakeEn0, 25>;
    using ClkPeriSpi1 = mmio::FlagField<WakeEn0, 26>;
    using ClkSysSpi1 = mmio::FlagField<WakeEn0, 27>;
    using ClkSysSram0 = mmio::FlagField<WakeEn0, 28>;
    using ClkSysSram1 = mmio::FlagField<WakeEn0, 29>;
    using ClkSysSram2 = mmio::FlagField<WakeEn0, 30>;
    using ClkSysSram3 = mmio::FlagField<WakeEn0, 31>;
  };
  struct WakeEn1 : mmio::Register<WakeEn1, mmio::access::RW, AtomicOps> {
    using ClkSysSram4 = mmio::FlagField<WakeEn1, 0>;
    using ClkSysSram5 = mmio::FlagField<WakeEn1, 1>;
    using ClkSysSyscfg = mmio::FlagField<WakeEn1, 2>;
    using ClkSysSysinfo = mmio::FlagField<WakeEn1, 3>;
    using ClkSysTbman = mmio::FlagField<WakeEn1, 4>;
    using ClkSysTimer = mmio::FlagField<WakeEn1, 5>;
    using ClkPeriUart0 = mmio::FlagField<WakeEn1, 6>;
    using ClkSysUart0 = mmio::FlagField<WakeEn1, 7>;
    using ClkPeriUart1 = mmio::FlagField<WakeEn1, 8>;
    using ClkSysUart1 = mmio::FlagField<WakeEn1, 9>;
    using ClkSysUsbctrl = mmio::FlagField<WakeEn1, 10>;
    using ClkUsbUsbctrl = mmio::FlagField<WakeEn1, 11>;
    using ClkSysWatchdog = mmio::FlagField<WakeEn1, 12>;
    using ClkSysXip = mmio::FlagField<WakeEn1, 13>;
    using ClkSysXosc = mmio::FlagField<WakeEn1, 14>;
  };
  struct SleepEn0 : mmio::Register<SleepEn0, mmio::access::RW, AtomicOps> {
    using ClkSysClocks = mmio::FlagField<SleepEn0, 0>;
    using ClkAdcAdc = mmio::FlagField<SleepEn0, 1>;
    using ClkSysAdc = mmio::FlagField<SleepEn0, 2>;
    using ClkSysBusctrl = mmio::FlagField<SleepEn0, 3>;
    using ClkSysBusfabric = mmio::FlagField<SleepEn0, 4>;
    using ClkSysDma = mmio::FlagField<SleepEn0, 5>;
    using ClkSysI2c0 = mmio::FlagField<SleepEn0, 6>;
    using ClkSysI2c1 = mmio::FlagField<SleepEn0, 7>;
    using ClkSysIo = mmio::FlagField<SleepEn0, 8>;
    using ClkSysJtag = mmio::FlagField<SleepEn0, 9>;
    using ClkSysVregAndChipReset = mmio::FlagField<SleepEn0, 10>;
    using ClkSysPads = mmio::FlagField<SleepEn0, 11>;
    using ClkSysPio0 = mmio::FlagField<SleepEn0, 12>;
    using ClkSysPio1 = mmio::FlagField<SleepEn0, 13>;
    using ClkSysPllSys = mmio::FlagField<SleepEn0, 14>;
    using ClkSysPllUsb = mmio::FlagField<SleepEn0, 15>;
    using ClkSysPsm = mmio::FlagField<SleepEn0, 16>;
    using ClkSysPwm = mmio::FlagField<SleepEn0, 17>;
    using ClkSysResets = mmio::FlagField<SleepEn0, 18>;
    using ClkSysRom = mmio::FlagField<SleepEn0, 19>;
    using ClkSysRosc = mmio::FlagField<SleepEn0, 20>;
    using ClkRtcRtc = mmio::FlagField<SleepEn0, 21>;
    using ClkSysRtc = mmio::FlagField<SleepEn0, 22>;
    using ClkSysSio = mmio::FlagField<SleepEn0, 23>;
    using ClkPeriSpi0 = mmio::FlagField<SleepEn0, 24>;
    using ClkSysSpi0 = mmio::FlagField<SleepEn0, 25>;
    using ClkPeriSpi1 = mmio::FlagField<SleepEn0, 26>;
    using ClkSysSpi1 = mmio::FlagField<SleepEn0, 27>;
    using ClkSysSram0 = mmio::FlagField<SleepEn0, 28>;
    using ClkSysSram1 = mmio::FlagField<SleepEn0, 29>;
    using ClkSysSram2 = mmio::FlagField<SleepEn0, 30>;
    using ClkSysSram3 = mmio::FlagField<SleepEn0, 31>;
  };
  struct SleepEn1 : mmio::Register<SleepEn1, mmio::access::RW, AtomicOps> {
    using ClkSysSram4 = mmio::FlagField<SleepEn1, 0>;
    using ClkSysSram5 = mmio::FlagField<SleepEn1, 1>;
    using ClkSysSyscfg = mmio::FlagField<SleepEn1, 2>;
    using ClkSysSysinfo = mmio::FlagField<SleepEn1, 3>;
    using ClkSysTbman = mmio::FlagField<SleepEn1, 4>;
    using ClkSysTimer = mmio::FlagField<SleepEn1, 5>;
    using ClkPeriUart0 = mmio::FlagField<SleepEn1, 6>;
    using ClkSysUart0 = mmio::FlagField<SleepEn1, 7>;
    using ClkPeriUart1 = mmio::FlagField<SleepEn1, 8>;
    using ClkSysUart1 = mmio::FlagField<SleepEn1, 9>;
    using ClkSysUsbctrl = mmio::FlagField<SleepEn1, 10>;
    using ClkUsbUsbctrl = mmio::FlagField<SleepEn1, 11>;
    using ClkSysWatchdog = mmio::FlagField<SleepEn1, 12>;
    using ClkSysXip = mmio::FlagField<SleepEn1, 13>;
    using ClkSysXosc = mmio::FlagField<SleepEn1, 14>;
  };
  struct Enabled0 : mmio::Register<Enabled0, mmio::access::RO, AtomicOps> {
    using ClkSysClocks = mmio::FlagField<Enabled0, 0>;
    using ClkAdcAdc = mmio::FlagField<Enabled0, 1>;
    using ClkSysAdc = mmio::FlagField<Enabled0, 2>;
    using ClkSysBusctrl = mmio::FlagField<Enabled0, 3>;
    using ClkSysBusfabric = mmio::FlagField<Enabled0, 4>;
    using ClkSysDma = mmio::FlagField<Enabled0, 5>;
    using ClkSysI2c0 = mmio::FlagField<Enabled0, 6>;
    using ClkSysI2c1 = mmio::FlagField<Enabled0, 7>;
    using ClkSysIo = mmio::FlagField<Enabled0, 8>;
    using ClkSysJtag = mmio::FlagField<Enabled0, 9>;
    using ClkSysVregAndChipReset = mmio::FlagField<Enabled0, 10>;
    using ClkSysPads = mmio::FlagField<Enabled0, 11>;
    using ClkSysPio0 = mmio::FlagField<Enabled0, 12>;
    using ClkSysPio1 = mmio::FlagField<Enabled0, 13>;
    using ClkSysPllSys = mmio::FlagField<Enabled0, 14>;
    using ClkSysPllUsb = mmio::FlagField<Enabled0, 15>;
    using ClkSysPsm = mmio::FlagField<Enabled0, 16>;
    using ClkSysPwm = mmio::FlagField<Enabled0, 17>;
    using ClkSysResets = mmio::FlagField<Enabled0, 18>;
    using ClkSysRom = mmio::FlagField<Enabled0, 19>;
    using ClkSysRosc = mmio::FlagField<Enabled0, 20>;
    using ClkRtcRtc = mmio::FlagField<Enabled0, 21>;
    using ClkSysRtc = mmio::FlagField<Enabled0, 22>;
    using ClkSysSio = mmio::FlagField<Enabled0, 23>;
    using ClkPeriSpi0 = mmio::FlagField<Enabled0, 24>;
    using ClkSysSpi0 = mmio::FlagField<Enabled0, 25>;
    using ClkPeriSpi1 = mmio::FlagField<Enabled0, 26>;
    using ClkSysSpi1 = mmio::FlagField<Enabled0, 27>;
    using ClkSysSram0 = mmio::FlagField<Enabled0, 28>;
    using ClkSysSram1 = mmio::FlagField<Enabled0, 29>;
    using ClkSysSram2 = mmio::FlagField<Enabled0, 30>;
    using ClkSysSram3 = mmio::FlagField<Enabled0, 31>;
  };
  struct Enabled1 : mmio::Register<Enabled1, mmio::access::RO, AtomicOps> {
    using ClkSysSram4 = mmio::FlagField<Enabled1, 0>;
    using ClkSysSram5 = mmio::FlagField<Enabled1, 1>;
    using ClkSysSyscfg = mmio::FlagField<Enabled1, 2>;
    using ClkSysSysinfo = mmio::FlagField<Enabled1, 3>;
    using ClkSysTbman = mmio::FlagField<Enabled1, 4>;
    using ClkSysTimer = mmio::FlagField<Enabled1, 5>;
    using ClkPeriUart0 = mmio::FlagField<Enabled1, 6>;
    using ClkSysUart0 = mmio::FlagField<Enabled1, 7>;
    using ClkPeriUart1 = mmio::FlagField<Enabled1, 8>;
    using ClkSysUart1 = mmio::FlagField<Enabled1, 9>;
    using ClkSysUsbctrl = mmio::FlagField<Enabled1, 10>;
    using ClkUsbUsbctrl = mmio::FlagField<Enabled1, 11>;
    using ClkSysWatchdog = mmio::FlagField<Enabled1, 12>;
    using ClkSysXip = mmio::FlagField<Enabled1, 13>;
    using ClkSysXosc = mmio::FlagField<Enabled1, 14>;
  };
  struct Intr : mmio::Register<Intr, mmio::access::RO, AtomicOps> {
    using ClkSysResus = mmio::FlagField<Intr, 0>;
  };
  struct Inte : mmio::Register<Inte, mmio::access::RW, AtomicOps> {
    using ClkSysResus = mmio::FlagField<Inte, 0>;
  };
  struct Intf : mmio::Register<Intf, mmio::access::RW, AtomicOps> {
    using ClkSysResus = mmio::FlagField<Intf, 0>;
  };
  struct Ints : mmio::Register<Ints, mmio::access::RO, AtomicOps> {
    using ClkSysResus = mmio::FlagField<Ints, 0>;
  };

  ClockSlice clk[10];  // 0x0000
  Resus resus;  // 0x0078
  FreqCounter fc0;  // 0x0080
  WakeEn0 wake_en0;  // 0x00a0
  WakeEn1 wake_en1;  // 0x00a4
  SleepEn0 sleep_en0;  // 0x00a8
  SleepEn1 sleep_en1;  // 0x00ac
  Enabled0 enabled0;  // 0x00b0
  Enabled1 enabled1;  // 0x00b4
  Intr intr;  // 0x00b8
  Inte inte;  // 0x00bc
  Intf intf;  // 0x00c0
  Ints ints;  // 0x00c4
};

inline constexpr std::uintptr_t kClocksBase = 0x40008000u;
inline Clocks<mmio::Rp2040AtomicOps>& clocks() noexcept {
  return addr::mmio_at<Clocks<mmio::Rp2040AtomicOps>, kClocksBase>();
}

using HwClocks = Clocks<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwClocks>);
static_assert(sizeof(HwClocks) == 0x00c8);
static_assert(offsetof(HwClocks, clk) == 0x0000);
static_assert(std::extent_v<decltype(HwClocks::clk)> == rp2040::regs::kClockCount);
static_assert(sizeof(HwClocks::ClockSlice) == 0x000c);
static_assert(offsetof(HwClocks::ClockSlice, ctrl) == 0x0000);
static_assert(offsetof(HwClocks::ClockSlice, div) == 0x0004);
static_assert(offsetof(HwClocks::ClockSlice, selected) == 0x0008);
static_assert(offsetof(HwClocks, resus) == 0x0078);
static_assert(sizeof(HwClocks::Resus) == 0x0008);
static_assert(offsetof(HwClocks::Resus, ctrl) == 0x0000);
static_assert(offsetof(HwClocks::Resus, status) == 0x0004);
static_assert(offsetof(HwClocks, fc0) == 0x0080);
static_assert(sizeof(HwClocks::FreqCounter) == 0x0020);
static_assert(offsetof(HwClocks::FreqCounter, ref_khz) == 0x0000);
static_assert(offsetof(HwClocks::FreqCounter, min_khz) == 0x0004);
static_assert(offsetof(HwClocks::FreqCounter, max_khz) == 0x0008);
static_assert(offsetof(HwClocks::FreqCounter, delay) == 0x000c);
static_assert(offsetof(HwClocks::FreqCounter, interval) == 0x0010);
static_assert(offsetof(HwClocks::FreqCounter, src) == 0x0014);
static_assert(offsetof(HwClocks::FreqCounter, status) == 0x0018);
static_assert(offsetof(HwClocks::FreqCounter, result) == 0x001c);
static_assert(offsetof(HwClocks, wake_en0) == 0x00a0);
static_assert(offsetof(HwClocks, wake_en1) == 0x00a4);
static_assert(offsetof(HwClocks, sleep_en0) == 0x00a8);
static_assert(offsetof(HwClocks, sleep_en1) == 0x00ac);
static_assert(offsetof(HwClocks, enabled0) == 0x00b0);
static_assert(offsetof(HwClocks, enabled1) == 0x00b4);
static_assert(offsetof(HwClocks, intr) == 0x00b8);
static_assert(offsetof(HwClocks, inte) == 0x00bc);
static_assert(offsetof(HwClocks, intf) == 0x00c0);
static_assert(offsetof(HwClocks, ints) == 0x00c4);

}  // namespace rp2040::regs::svd

#endif
