#ifndef CONSULATE_RP2040_REGS_PWM_HPP
#define CONSULATE_RP2040_REGS_PWM_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// RP2040 PWM register block matching pico-sdk:
//   - src/rp2040/hardware_regs/include/hardware/regs/pwm.h
//   - src/rp2040/hardware_structs/include/hardware/structs/pwm.h

namespace rp2040::regs {

inline constexpr unsigned kNumPwmSlices = 8u;

enum class PwmDivMode : std::uint32_t {
  FreeRunning = 0,  // Free-running counting at fractional divider rate
  GatedHigh = 1,    // Fractional divider gated by PWM B pin high
  RisingEdge = 2,   // Advance on PWM B rising edge
  FallingEdge = 3,  // Advance on PWM B falling edge
};

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Pwm {
  struct Slice {
    struct Csr : mmio::Register<Csr, mmio::access::RW, AtomicOps> {
      using En = mmio::FlagField<Csr, 0>;                      // [0]   EN
      using PhCorrect = mmio::FlagField<Csr, 1>;               // [1]   PH_CORRECT
      using AInv = mmio::FlagField<Csr, 2>;                    // [2]   A_INV
      using BInv = mmio::FlagField<Csr, 3>;                    // [3]   B_INV
      using DivMode = mmio::EnumField<Csr, 4, 2, PwmDivMode>;  // [5:4] DIVMODE
      using PhRet = mmio::FlagField<Csr, 6>;                   // [6]   PH_RET
      using PhAdv = mmio::FlagField<Csr, 7>;                   // [7]   PH_ADV
    };

    struct Div : mmio::Register<Div, mmio::access::RW, AtomicOps> {
      using Frac = mmio::Field<Div, 0, 4>;  // [3:0]  FRAC (1/16ths)
      using Int = mmio::Field<Div, 4, 8>;   // [11:4] INT
    };

    struct Ctr : mmio::Register<Ctr, mmio::access::RW, AtomicOps> {
      using Value = mmio::Field<Ctr, 0, 16>;  // [15:0]
    };

    struct Cc : mmio::Register<Cc, mmio::access::RW, AtomicOps> {
      using A = mmio::Field<Cc, 0, 16>;   // [15:0]  Channel A compare
      using B = mmio::Field<Cc, 16, 16>;  // [31:16] Channel B compare
    };

    struct Top : mmio::Register<Top, mmio::access::RW, AtomicOps> {
      using Value = mmio::Field<Top, 0, 16>;  // [15:0] Counter wrap value
    };

    Csr csr;
    Div div;
    Ctr ctr;
    Cc cc;
    Top top;
  };

  struct EnReg : mmio::Register<EnReg, mmio::access::RW, AtomicOps> {};
  struct IntrReg : mmio::Register<IntrReg, mmio::access::RW1C, AtomicOps> {};
  struct InteReg : mmio::Register<InteReg, mmio::access::RW, AtomicOps> {};
  struct IntfReg : mmio::Register<IntfReg, mmio::access::RW, AtomicOps> {};
  struct IntsReg : mmio::Register<IntsReg, mmio::access::RO, AtomicOps> {};

  Slice slice[kNumPwmSlices];  // 0x00..0x9f
  EnReg en;                    // 0xa0
  IntrReg intr;                // 0xa4
  InteReg inte;                // 0xa8
  IntfReg intf;                // 0xac
  IntsReg ints;                // 0xb0
};

inline Pwm<mmio::Rp2040AtomicOps>& pwm() noexcept { return addr::mmio_at<Pwm<mmio::Rp2040AtomicOps>, addr::kPwm>(); }

using HwPwm = Pwm<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwPwm>);
static_assert(sizeof(HwPwm) == 0x00b4);
static_assert(offsetof(HwPwm, slice) == 0x0000);
static_assert(offsetof(HwPwm, en) == 0x00a0);
static_assert(offsetof(HwPwm, intr) == 0x00a4);
static_assert(offsetof(HwPwm, inte) == 0x00a8);
static_assert(offsetof(HwPwm, intf) == 0x00ac);
static_assert(offsetof(HwPwm, ints) == 0x00b0);

}  // namespace rp2040::regs

#endif
