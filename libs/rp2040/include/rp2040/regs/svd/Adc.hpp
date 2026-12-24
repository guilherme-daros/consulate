#ifndef CONSULATE_RP2040_REGS_SVD_ADC_HPP
#define CONSULATE_RP2040_REGS_SVD_ADC_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"
#include "rp2040/regs/types/Adc.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: ADC (Control and data interface to SAR ADC)

namespace rp2040::regs::svd {

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Adc {
  struct Cs : mmio::Register<Cs, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Cs, 0>;
    using TsEn = mmio::FlagField<Cs, 1>;
    using StartOnce = mmio::FlagField<Cs, 2>;
    using StartMany = mmio::FlagField<Cs, 3>;
    using Ready = mmio::FlagField<Cs, 8>;
    using Err = mmio::FlagField<Cs, 9>;
    using ErrSticky = mmio::FlagField<Cs, 10>;
    using Ainsel = mmio::EnumField<Cs, 12, 3, rp2040::regs::AdcInput>;
    using Rrobin = mmio::Field<Cs, 16, 5>;
  };
  struct Result : mmio::Register<Result, mmio::access::RO, AtomicOps> {
    using Value = mmio::Field<Result, 0, 12>;
  };
  struct Fcs : mmio::Register<Fcs, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Fcs, 0>;
    using Shift = mmio::FlagField<Fcs, 1>;
    using Err = mmio::FlagField<Fcs, 2>;
    using DreqEn = mmio::FlagField<Fcs, 3>;
    using Empty = mmio::FlagField<Fcs, 8>;
    using Full = mmio::FlagField<Fcs, 9>;
    using Under = mmio::FlagField<Fcs, 10>;
    using Over = mmio::FlagField<Fcs, 11>;
    using Level = mmio::Field<Fcs, 16, 4>;
    using Thresh = mmio::Field<Fcs, 24, 4>;
  };
  struct Fifo : mmio::Register<Fifo, mmio::access::RO, AtomicOps> {
    using Val = mmio::Field<Fifo, 0, 12>;
    using Err = mmio::FlagField<Fifo, 15>;
  };
  struct Div : mmio::Register<Div, mmio::access::RW, AtomicOps> {
    using Frac = mmio::Field<Div, 0, 8>;
    using Int_ = mmio::Field<Div, 8, 16>;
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

  Cs cs;  // 0x0000
  Result result;  // 0x0004
  Fcs fcs;  // 0x0008
  Fifo fifo;  // 0x000c
  Div div;  // 0x0010
  Intr intr;  // 0x0014
  Inte inte;  // 0x0018
  Intf intf;  // 0x001c
  Ints ints;  // 0x0020
};

inline constexpr std::uintptr_t kAdcBase = 0x4004c000u;
inline Adc<mmio::Rp2040AtomicOps>& adc() noexcept {
  return addr::mmio_at<Adc<mmio::Rp2040AtomicOps>, kAdcBase>();
}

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

}  // namespace rp2040::regs::svd

#endif
