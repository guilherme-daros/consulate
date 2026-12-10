#ifndef CONSULATE_RP2040_REGS_CLOCKS_HPP
#define CONSULATE_RP2040_REGS_CLOCKS_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// RP2040 CLOCKS register block matching pico-sdk:
//   - src/rp2040/hardware_regs/include/hardware/regs/clocks.h
//   - src/rp2040/hardware_structs/include/hardware/structs/clocks.h

namespace rp2040::regs {

enum class ClockId : std::uint8_t {
  Gpout0 = 0,
  Gpout1 = 1,
  Gpout2 = 2,
  Gpout3 = 3,
  Ref = 4,
  Sys = 5,
  Peri = 6,
  Usb = 7,
  Adc = 8,
  Rtc = 9,
};

inline constexpr std::size_t kClockCount = 10u;

// Glitchless mux sources for CLK_REF (CTRL.SRC [1:0])
enum class ClkRefSrc : std::uint32_t {
  Rosc = 0u,
  Aux = 1u,
  Xosc = 2u,
};

// Aux mux sources for CLK_REF (CTRL.AUXSRC [6:5])
enum class ClkRefAuxSrc : std::uint32_t {
  PllUsb = 0u,
  Gpin0 = 1u,
  Gpin1 = 2u,
};

// Glitchless mux sources for CLK_SYS (CTRL.SRC [0])
enum class ClkSysSrc : std::uint32_t {
  ClkRef = 0u,
  Aux = 1u,
};

// Aux mux sources for CLK_SYS (CTRL.AUXSRC [7:5])
enum class ClkSysAuxSrc : std::uint32_t {
  PllSys = 0u,
  PllUsb = 1u,
  Rosc = 2u,
  Xosc = 3u,
  Gpin0 = 4u,
  Gpin1 = 5u,
};

// Aux mux sources for CLK_PERI (CTRL.AUXSRC [7:5])
enum class ClkPeriAuxSrc : std::uint32_t {
  ClkSys = 0u,
  PllSys = 1u,
  PllUsb = 2u,
  Rosc = 3u,
  Xosc = 4u,
  Gpin0 = 5u,
  Gpin1 = 6u,
};

// Aux mux sources for CLK_USB, CLK_ADC, and CLK_RTC (CTRL.AUXSRC [7:5])
enum class ClkUsbAdcRtcAuxSrc : std::uint32_t {
  PllUsb = 0u,
  PllSys = 1u,
  Rosc = 2u,
  Xosc = 3u,
  Gpin0 = 4u,
  Gpin1 = 5u,
};

// Frequency counter FC0_SRC selection codes
enum class Fc0Src : std::uint32_t {
  Null = 0x00u,
  PllSys = 0x01u,
  PllUsb = 0x02u,
  Rosc = 0x03u,
  RoscPh = 0x04u,
  Xosc = 0x05u,
  Gpin0 = 0x06u,
  Gpin1 = 0x07u,
  ClkRef = 0x08u,
  ClkSys = 0x09u,
  ClkPeri = 0x0au,
  ClkUsb = 0x0bu,
  ClkAdc = 0x0cu,
  ClkRtc = 0x0du,
};

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Clocks {
  struct ClockSlice {
    struct Ctrl : mmio::Register<Ctrl, mmio::access::RW, AtomicOps> {
      using Src = mmio::Field<Ctrl, 0, 2>;
      using AuxSrc = mmio::Field<Ctrl, 5, 4>;
      using Kill = mmio::FlagField<Ctrl, 10>;
      using Enable = mmio::FlagField<Ctrl, 11>;
      using Dc50 = mmio::FlagField<Ctrl, 12>;
      using Phase = mmio::Field<Ctrl, 16, 2>;
      using Nudge = mmio::FlagField<Ctrl, 20>;
    };

    struct Div : mmio::Register<Div, mmio::access::RW, AtomicOps> {
      using Frac = mmio::Field<Div, 0, 8>;
      using Int = mmio::Field<Div, 8, 24>;
    };

    struct Selected : mmio::Register<Selected, mmio::access::RO, AtomicOps> {};

    Ctrl ctrl;          // +0x00
    Div div;            // +0x04
    Selected selected;  // +0x08
  };

  struct Resus {
    struct Ctrl : mmio::Register<Ctrl, mmio::access::RW, AtomicOps> {
      using Timeout = mmio::Field<Ctrl, 0, 8>;
      using Enable = mmio::FlagField<Ctrl, 8>;
      using Force = mmio::FlagField<Ctrl, 12>;
      using Clear = mmio::FlagField<Ctrl, 16>;
    };

    struct Status : mmio::Register<Status, mmio::access::RO, AtomicOps> {
      using Resussed = mmio::FlagField<Status, 0>;
    };

    Ctrl ctrl;      // +0x00
    Status status;  // +0x04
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
      using Value = mmio::EnumField<Src, 0, 8, Fc0Src>;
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

    RefKhz ref_khz;     // +0x00
    MinKhz min_khz;     // +0x04
    MaxKhz max_khz;     // +0x08
    Delay delay;        // +0x0c
    Interval interval;  // +0x10
    Src src;            // +0x14
    Status status;      // +0x18
    Result result;      // +0x1c
  };

  struct MaskReg : mmio::Register<MaskReg, mmio::access::RW, AtomicOps> {};
  struct StatusMaskReg : mmio::Register<StatusMaskReg, mmio::access::RO, AtomicOps> {};

  struct IrqReg : mmio::Register<IrqReg, mmio::access::RW, AtomicOps> {
    using ClkSysResus = mmio::FlagField<IrqReg, 0>;
  };

  struct IrqStatusReg : mmio::Register<IrqStatusReg, mmio::access::RO, AtomicOps> {
    using ClkSysResus = mmio::FlagField<IrqStatusReg, 0>;
  };

  ClockSlice clk[kClockCount];  // 0x00..0x74
  Resus resus;                  // 0x78..0x7c
  FreqCounter fc0;              // 0x80..0x9c
  MaskReg wake_en[2];           // 0xa0..0xa4
  MaskReg sleep_en[2];          // 0xa8..0xac
  StatusMaskReg enabled[2];     // 0xb0..0xb4
  IrqStatusReg intr;            // 0xb8
  IrqReg inte;                  // 0xbc
  IrqReg intf;                  // 0xc0
  IrqStatusReg ints;            // 0xc4

  [[nodiscard]] ClockSlice& slice(ClockId id) noexcept { return clk[static_cast<std::size_t>(id)]; }
  [[nodiscard]] const ClockSlice& slice(ClockId id) const noexcept { return clk[static_cast<std::size_t>(id)]; }
};

inline Clocks<mmio::Rp2040AtomicOps>& clocks() noexcept {
  return addr::mmio_at<Clocks<mmio::Rp2040AtomicOps>, addr::kClocks>();
}

using HwClocks = Clocks<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwClocks>);
static_assert(sizeof(HwClocks) == 0x00c8);
static_assert(offsetof(HwClocks, clk) == 0x0000);
static_assert(offsetof(HwClocks, resus) == 0x0078);
static_assert(offsetof(HwClocks, fc0) == 0x0080);
static_assert(offsetof(HwClocks, wake_en) == 0x00a0);
static_assert(offsetof(HwClocks, sleep_en) == 0x00a8);
static_assert(offsetof(HwClocks, enabled) == 0x00b0);
static_assert(offsetof(HwClocks, intr) == 0x00b8);
static_assert(offsetof(HwClocks, inte) == 0x00bc);
static_assert(offsetof(HwClocks, intf) == 0x00c0);
static_assert(offsetof(HwClocks, ints) == 0x00c4);

}  // namespace rp2040::regs

#endif
