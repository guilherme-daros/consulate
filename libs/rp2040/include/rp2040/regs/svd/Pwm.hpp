#ifndef CONSULATE_RP2040_REGS_SVD_PWM_HPP
#define CONSULATE_RP2040_REGS_SVD_PWM_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"
#include "rp2040/regs/types/Pwm.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: PWM (Simple PWM)

namespace rp2040::regs::svd {

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Pwm {
  struct Slice {
    struct Csr : mmio::Register<Csr, mmio::access::RW, AtomicOps> {
      using En = mmio::FlagField<Csr, 0>;
      using PhCorrect = mmio::FlagField<Csr, 1>;
      using AInv = mmio::FlagField<Csr, 2>;
      using BInv = mmio::FlagField<Csr, 3>;
      using Divmode = mmio::EnumField<Csr, 4, 2, rp2040::regs::PwmDivMode>;
      using PhRet = mmio::FlagField<Csr, 6>;
      using PhAdv = mmio::FlagField<Csr, 7>;
    };
    struct Div : mmio::Register<Div, mmio::access::RW, AtomicOps> {
      using Frac = mmio::Field<Div, 0, 4>;
      using Int_ = mmio::Field<Div, 4, 8>;
    };
    struct Ctr : mmio::Register<Ctr, mmio::access::RW, AtomicOps> {
      using Value = mmio::Field<Ctr, 0, 16>;
    };
    struct Cc : mmio::Register<Cc, mmio::access::RW, AtomicOps> {
      using A = mmio::Field<Cc, 0, 16>;
      using B = mmio::Field<Cc, 16, 16>;
    };
    struct Top : mmio::Register<Top, mmio::access::RW, AtomicOps> {
      using Value = mmio::Field<Top, 0, 16>;
    };

    Csr csr;  // 0x0000
    Div div;  // 0x0004
    Ctr ctr;  // 0x0008
    Cc cc;  // 0x000c
    Top top;  // 0x0010
  };
  struct En : mmio::Register<En, mmio::access::RW, AtomicOps> {
    using Ch0 = mmio::FlagField<En, 0>;
    using Ch1 = mmio::FlagField<En, 1>;
    using Ch2 = mmio::FlagField<En, 2>;
    using Ch3 = mmio::FlagField<En, 3>;
    using Ch4 = mmio::FlagField<En, 4>;
    using Ch5 = mmio::FlagField<En, 5>;
    using Ch6 = mmio::FlagField<En, 6>;
    using Ch7 = mmio::FlagField<En, 7>;
  };
  struct Intr : mmio::Register<Intr, mmio::access::RW1C, AtomicOps> {
    using Ch0 = mmio::FlagField<Intr, 0>;
    using Ch1 = mmio::FlagField<Intr, 1>;
    using Ch2 = mmio::FlagField<Intr, 2>;
    using Ch3 = mmio::FlagField<Intr, 3>;
    using Ch4 = mmio::FlagField<Intr, 4>;
    using Ch5 = mmio::FlagField<Intr, 5>;
    using Ch6 = mmio::FlagField<Intr, 6>;
    using Ch7 = mmio::FlagField<Intr, 7>;
  };
  struct Inte : mmio::Register<Inte, mmio::access::RW, AtomicOps> {
    using Ch0 = mmio::FlagField<Inte, 0>;
    using Ch1 = mmio::FlagField<Inte, 1>;
    using Ch2 = mmio::FlagField<Inte, 2>;
    using Ch3 = mmio::FlagField<Inte, 3>;
    using Ch4 = mmio::FlagField<Inte, 4>;
    using Ch5 = mmio::FlagField<Inte, 5>;
    using Ch6 = mmio::FlagField<Inte, 6>;
    using Ch7 = mmio::FlagField<Inte, 7>;
  };
  struct Intf : mmio::Register<Intf, mmio::access::RW, AtomicOps> {
    using Ch0 = mmio::FlagField<Intf, 0>;
    using Ch1 = mmio::FlagField<Intf, 1>;
    using Ch2 = mmio::FlagField<Intf, 2>;
    using Ch3 = mmio::FlagField<Intf, 3>;
    using Ch4 = mmio::FlagField<Intf, 4>;
    using Ch5 = mmio::FlagField<Intf, 5>;
    using Ch6 = mmio::FlagField<Intf, 6>;
    using Ch7 = mmio::FlagField<Intf, 7>;
  };
  struct Ints : mmio::Register<Ints, mmio::access::RO, AtomicOps> {
    using Ch0 = mmio::FlagField<Ints, 0>;
    using Ch1 = mmio::FlagField<Ints, 1>;
    using Ch2 = mmio::FlagField<Ints, 2>;
    using Ch3 = mmio::FlagField<Ints, 3>;
    using Ch4 = mmio::FlagField<Ints, 4>;
    using Ch5 = mmio::FlagField<Ints, 5>;
    using Ch6 = mmio::FlagField<Ints, 6>;
    using Ch7 = mmio::FlagField<Ints, 7>;
  };

  Slice slice[8];  // 0x0000
  En en;  // 0x00a0
  Intr intr;  // 0x00a4
  Inte inte;  // 0x00a8
  Intf intf;  // 0x00ac
  Ints ints;  // 0x00b0
};

inline constexpr std::uintptr_t kPwmBase = 0x40050000u;
inline Pwm<mmio::Rp2040AtomicOps>& pwm() noexcept {
  return addr::mmio_at<Pwm<mmio::Rp2040AtomicOps>, kPwmBase>();
}

using HwPwm = Pwm<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwPwm>);
static_assert(sizeof(HwPwm) == 0x00b4);
static_assert(offsetof(HwPwm, slice) == 0x0000);
static_assert(std::extent_v<decltype(HwPwm::slice)> == rp2040::regs::kNumPwmSlices);
static_assert(sizeof(HwPwm::Slice) == 0x0014);
static_assert(offsetof(HwPwm::Slice, csr) == 0x0000);
static_assert(offsetof(HwPwm::Slice, div) == 0x0004);
static_assert(offsetof(HwPwm::Slice, ctr) == 0x0008);
static_assert(offsetof(HwPwm::Slice, cc) == 0x000c);
static_assert(offsetof(HwPwm::Slice, top) == 0x0010);
static_assert(offsetof(HwPwm, en) == 0x00a0);
static_assert(offsetof(HwPwm, intr) == 0x00a4);
static_assert(offsetof(HwPwm, inte) == 0x00a8);
static_assert(offsetof(HwPwm, intf) == 0x00ac);
static_assert(offsetof(HwPwm, ints) == 0x00b0);

}  // namespace rp2040::regs::svd

#endif
