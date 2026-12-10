#ifndef CONSULATE_RP2040_REGS_ADC_HPP
#define CONSULATE_RP2040_REGS_ADC_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// RP2040 12-bit SAR ADC register block matching pico-sdk:
//   - src/rp2040/hardware_regs/include/hardware/regs/adc.h
//   - src/rp2040/hardware_structs/include/hardware/structs/adc.h

namespace rp2040::regs {

enum class AdcInput : std::uint32_t {
  Ch0 = 0,         // GP26
  Ch1 = 1,         // GP27
  Ch2 = 2,         // GP28
  Ch3 = 3,         // GP29
  TempSensor = 4,  // On-chip temperature sensor
};

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Adc {
  // 0x00: Control and Status
  struct Cs : mmio::Register<Cs, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Cs, 0>;                    // [0]     EN
    using TsEn = mmio::FlagField<Cs, 1>;                  // [1]     TS_EN
    using StartOnce = mmio::FlagField<Cs, 2>;             // [2]     START_ONCE
    using StartMany = mmio::FlagField<Cs, 3>;             // [3]     START_MANY
    using Ready = mmio::FlagField<Cs, 8>;                 // [8]     READY (RO in hw)
    using Err = mmio::FlagField<Cs, 9>;                   // [9]     ERR (RO in hw)
    using ErrSticky = mmio::FlagField<Cs, 10>;            // [10]    ERR_STICKY (WC)
    using AinSel = mmio::EnumField<Cs, 12, 3, AdcInput>;  // [14:12] AINSEL
    using RRobin = mmio::Field<Cs, 16, 5>;                // [20:16] RROBIN
  };

  // 0x04: Most recent 12-bit conversion result
  struct Result : mmio::Register<Result, mmio::access::RO, AtomicOps> {
    using Value = mmio::Field<Result, 0, 12>;  // [11:0]
  };

  // 0x08: FIFO Control and Status
  struct Fcs : mmio::Register<Fcs, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Fcs, 0>;      // [0]     EN
    using Shift = mmio::FlagField<Fcs, 1>;   // [1]     SHIFT
    using Err = mmio::FlagField<Fcs, 2>;     // [2]     ERR
    using DreqEn = mmio::FlagField<Fcs, 3>;  // [3]     DREQ_EN
    using Empty = mmio::FlagField<Fcs, 8>;   // [8]     EMPTY
    using Full = mmio::FlagField<Fcs, 9>;    // [9]     FULL
    using Under = mmio::FlagField<Fcs, 10>;  // [10]    UNDER
    using Over = mmio::FlagField<Fcs, 11>;   // [11]    OVER
    using Level = mmio::Field<Fcs, 16, 4>;   // [19:16] LEVEL
    using Thresh = mmio::Field<Fcs, 24, 4>;  // [27:24] THRESH
  };

  // 0x0c: Conversion result FIFO (read pops sample)
  struct Fifo : mmio::Register<Fifo, mmio::access::RO, AtomicOps> {
    using Val = mmio::Field<Fifo, 0, 12>;   // [11:0]
    using Err = mmio::FlagField<Fifo, 15>;  // [15]
  };

  // 0x10: Clock divider
  struct Div : mmio::Register<Div, mmio::access::RW, AtomicOps> {
    using Frac = mmio::Field<Div, 0, 8>;  // [7:0]
    using Int = mmio::Field<Div, 8, 16>;  // [23:8]
  };

  struct Intr : mmio::Register<Intr, mmio::access::RO, AtomicOps> {
    using Fifo = mmio::FlagField<Intr, 0>;
  };

  struct Inte : mmio::Register<Inte, mmio::access::RW, AtomicOps> {
    using Fifo = mmio::FlagField<Inte, 0>;
  };

  struct Intf : mmio::Register<Intf, mmio::access::RW, AtomicOps> {
    using Fifo = mmio::FlagField<Intf, 0>;
  };

  struct Ints : mmio::Register<Ints, mmio::access::RO, AtomicOps> {
    using Fifo = mmio::FlagField<Ints, 0>;
  };

  Cs cs;          // 0x00
  Result result;  // 0x04
  Fcs fcs;        // 0x08
  Fifo fifo;      // 0x0c
  Div div;        // 0x10
  Intr intr;      // 0x14
  Inte inte;      // 0x18
  Intf intf;      // 0x1c
  Ints ints;      // 0x20
};

inline Adc<mmio::Rp2040AtomicOps>& adc() noexcept { return addr::mmio_at<Adc<mmio::Rp2040AtomicOps>, addr::kAdc>(); }

using HwAdc = Adc<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwAdc>);
static_assert(sizeof(HwAdc) == 0x0024);
static_assert(offsetof(HwAdc, cs) == 0x0000);
static_assert(offsetof(HwAdc, result) == 0x0004);
static_assert(offsetof(HwAdc, fcs) == 0x0008);
static_assert(offsetof(HwAdc, fifo) == 0x000c);
static_assert(offsetof(HwAdc, div) == 0x0010);
static_assert(offsetof(HwAdc, intr) == 0x0014);
static_assert(offsetof(HwAdc, inte) == 0x0018);
static_assert(offsetof(HwAdc, intf) == 0x001c);
static_assert(offsetof(HwAdc, ints) == 0x0020);

}  // namespace rp2040::regs

#endif
