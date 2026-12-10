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

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: PWM (Simple PWM)

namespace rp2040::regs::svd {

enum class PwmCh0CsrDivmode : std::uint32_t {
  Div = 0x0u,
  Level = 0x1u,
  Rise = 0x2u,
  Fall = 0x3u,
};

enum class PwmCh1CsrDivmode : std::uint32_t {
  Div = 0x0u,
  Level = 0x1u,
  Rise = 0x2u,
  Fall = 0x3u,
};

enum class PwmCh2CsrDivmode : std::uint32_t {
  Div = 0x0u,
  Level = 0x1u,
  Rise = 0x2u,
  Fall = 0x3u,
};

enum class PwmCh3CsrDivmode : std::uint32_t {
  Div = 0x0u,
  Level = 0x1u,
  Rise = 0x2u,
  Fall = 0x3u,
};

enum class PwmCh4CsrDivmode : std::uint32_t {
  Div = 0x0u,
  Level = 0x1u,
  Rise = 0x2u,
  Fall = 0x3u,
};

enum class PwmCh5CsrDivmode : std::uint32_t {
  Div = 0x0u,
  Level = 0x1u,
  Rise = 0x2u,
  Fall = 0x3u,
};

enum class PwmCh6CsrDivmode : std::uint32_t {
  Div = 0x0u,
  Level = 0x1u,
  Rise = 0x2u,
  Fall = 0x3u,
};

enum class PwmCh7CsrDivmode : std::uint32_t {
  Div = 0x0u,
  Level = 0x1u,
  Rise = 0x2u,
  Fall = 0x3u,
};

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Pwm {
  struct Ch0Csr : mmio::Register<Ch0Csr, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Ch0Csr, 0>;
    using PhCorrect = mmio::FlagField<Ch0Csr, 1>;
    using AInv = mmio::FlagField<Ch0Csr, 2>;
    using BInv = mmio::FlagField<Ch0Csr, 3>;
    using Divmode = mmio::EnumField<Ch0Csr, 4, 2, PwmCh0CsrDivmode>;
    using PhRet = mmio::FlagField<Ch0Csr, 6>;
    using PhAdv = mmio::FlagField<Ch0Csr, 7>;
  };
  struct Ch0Div : mmio::Register<Ch0Div, mmio::access::RW, AtomicOps> {
    using Frac = mmio::Field<Ch0Div, 0, 4>;
    using Int_ = mmio::Field<Ch0Div, 4, 8>;
  };
  struct Ch0Ctr : mmio::Register<Ch0Ctr, mmio::access::RW, AtomicOps> {
    using Ch0CtrField = mmio::Field<Ch0Ctr, 0, 16>;
  };
  struct Ch0Cc : mmio::Register<Ch0Cc, mmio::access::RW, AtomicOps> {
    using A = mmio::Field<Ch0Cc, 0, 16>;
    using B = mmio::Field<Ch0Cc, 16, 16>;
  };
  struct Ch0Top : mmio::Register<Ch0Top, mmio::access::RW, AtomicOps> {
    using Ch0TopField = mmio::Field<Ch0Top, 0, 16>;
  };
  struct Ch1Csr : mmio::Register<Ch1Csr, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Ch1Csr, 0>;
    using PhCorrect = mmio::FlagField<Ch1Csr, 1>;
    using AInv = mmio::FlagField<Ch1Csr, 2>;
    using BInv = mmio::FlagField<Ch1Csr, 3>;
    using Divmode = mmio::EnumField<Ch1Csr, 4, 2, PwmCh1CsrDivmode>;
    using PhRet = mmio::FlagField<Ch1Csr, 6>;
    using PhAdv = mmio::FlagField<Ch1Csr, 7>;
  };
  struct Ch1Div : mmio::Register<Ch1Div, mmio::access::RW, AtomicOps> {
    using Frac = mmio::Field<Ch1Div, 0, 4>;
    using Int_ = mmio::Field<Ch1Div, 4, 8>;
  };
  struct Ch1Ctr : mmio::Register<Ch1Ctr, mmio::access::RW, AtomicOps> {
    using Ch1CtrField = mmio::Field<Ch1Ctr, 0, 16>;
  };
  struct Ch1Cc : mmio::Register<Ch1Cc, mmio::access::RW, AtomicOps> {
    using A = mmio::Field<Ch1Cc, 0, 16>;
    using B = mmio::Field<Ch1Cc, 16, 16>;
  };
  struct Ch1Top : mmio::Register<Ch1Top, mmio::access::RW, AtomicOps> {
    using Ch1TopField = mmio::Field<Ch1Top, 0, 16>;
  };
  struct Ch2Csr : mmio::Register<Ch2Csr, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Ch2Csr, 0>;
    using PhCorrect = mmio::FlagField<Ch2Csr, 1>;
    using AInv = mmio::FlagField<Ch2Csr, 2>;
    using BInv = mmio::FlagField<Ch2Csr, 3>;
    using Divmode = mmio::EnumField<Ch2Csr, 4, 2, PwmCh2CsrDivmode>;
    using PhRet = mmio::FlagField<Ch2Csr, 6>;
    using PhAdv = mmio::FlagField<Ch2Csr, 7>;
  };
  struct Ch2Div : mmio::Register<Ch2Div, mmio::access::RW, AtomicOps> {
    using Frac = mmio::Field<Ch2Div, 0, 4>;
    using Int_ = mmio::Field<Ch2Div, 4, 8>;
  };
  struct Ch2Ctr : mmio::Register<Ch2Ctr, mmio::access::RW, AtomicOps> {
    using Ch2CtrField = mmio::Field<Ch2Ctr, 0, 16>;
  };
  struct Ch2Cc : mmio::Register<Ch2Cc, mmio::access::RW, AtomicOps> {
    using A = mmio::Field<Ch2Cc, 0, 16>;
    using B = mmio::Field<Ch2Cc, 16, 16>;
  };
  struct Ch2Top : mmio::Register<Ch2Top, mmio::access::RW, AtomicOps> {
    using Ch2TopField = mmio::Field<Ch2Top, 0, 16>;
  };
  struct Ch3Csr : mmio::Register<Ch3Csr, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Ch3Csr, 0>;
    using PhCorrect = mmio::FlagField<Ch3Csr, 1>;
    using AInv = mmio::FlagField<Ch3Csr, 2>;
    using BInv = mmio::FlagField<Ch3Csr, 3>;
    using Divmode = mmio::EnumField<Ch3Csr, 4, 2, PwmCh3CsrDivmode>;
    using PhRet = mmio::FlagField<Ch3Csr, 6>;
    using PhAdv = mmio::FlagField<Ch3Csr, 7>;
  };
  struct Ch3Div : mmio::Register<Ch3Div, mmio::access::RW, AtomicOps> {
    using Frac = mmio::Field<Ch3Div, 0, 4>;
    using Int_ = mmio::Field<Ch3Div, 4, 8>;
  };
  struct Ch3Ctr : mmio::Register<Ch3Ctr, mmio::access::RW, AtomicOps> {
    using Ch3CtrField = mmio::Field<Ch3Ctr, 0, 16>;
  };
  struct Ch3Cc : mmio::Register<Ch3Cc, mmio::access::RW, AtomicOps> {
    using A = mmio::Field<Ch3Cc, 0, 16>;
    using B = mmio::Field<Ch3Cc, 16, 16>;
  };
  struct Ch3Top : mmio::Register<Ch3Top, mmio::access::RW, AtomicOps> {
    using Ch3TopField = mmio::Field<Ch3Top, 0, 16>;
  };
  struct Ch4Csr : mmio::Register<Ch4Csr, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Ch4Csr, 0>;
    using PhCorrect = mmio::FlagField<Ch4Csr, 1>;
    using AInv = mmio::FlagField<Ch4Csr, 2>;
    using BInv = mmio::FlagField<Ch4Csr, 3>;
    using Divmode = mmio::EnumField<Ch4Csr, 4, 2, PwmCh4CsrDivmode>;
    using PhRet = mmio::FlagField<Ch4Csr, 6>;
    using PhAdv = mmio::FlagField<Ch4Csr, 7>;
  };
  struct Ch4Div : mmio::Register<Ch4Div, mmio::access::RW, AtomicOps> {
    using Frac = mmio::Field<Ch4Div, 0, 4>;
    using Int_ = mmio::Field<Ch4Div, 4, 8>;
  };
  struct Ch4Ctr : mmio::Register<Ch4Ctr, mmio::access::RW, AtomicOps> {
    using Ch4CtrField = mmio::Field<Ch4Ctr, 0, 16>;
  };
  struct Ch4Cc : mmio::Register<Ch4Cc, mmio::access::RW, AtomicOps> {
    using A = mmio::Field<Ch4Cc, 0, 16>;
    using B = mmio::Field<Ch4Cc, 16, 16>;
  };
  struct Ch4Top : mmio::Register<Ch4Top, mmio::access::RW, AtomicOps> {
    using Ch4TopField = mmio::Field<Ch4Top, 0, 16>;
  };
  struct Ch5Csr : mmio::Register<Ch5Csr, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Ch5Csr, 0>;
    using PhCorrect = mmio::FlagField<Ch5Csr, 1>;
    using AInv = mmio::FlagField<Ch5Csr, 2>;
    using BInv = mmio::FlagField<Ch5Csr, 3>;
    using Divmode = mmio::EnumField<Ch5Csr, 4, 2, PwmCh5CsrDivmode>;
    using PhRet = mmio::FlagField<Ch5Csr, 6>;
    using PhAdv = mmio::FlagField<Ch5Csr, 7>;
  };
  struct Ch5Div : mmio::Register<Ch5Div, mmio::access::RW, AtomicOps> {
    using Frac = mmio::Field<Ch5Div, 0, 4>;
    using Int_ = mmio::Field<Ch5Div, 4, 8>;
  };
  struct Ch5Ctr : mmio::Register<Ch5Ctr, mmio::access::RW, AtomicOps> {
    using Ch5CtrField = mmio::Field<Ch5Ctr, 0, 16>;
  };
  struct Ch5Cc : mmio::Register<Ch5Cc, mmio::access::RW, AtomicOps> {
    using A = mmio::Field<Ch5Cc, 0, 16>;
    using B = mmio::Field<Ch5Cc, 16, 16>;
  };
  struct Ch5Top : mmio::Register<Ch5Top, mmio::access::RW, AtomicOps> {
    using Ch5TopField = mmio::Field<Ch5Top, 0, 16>;
  };
  struct Ch6Csr : mmio::Register<Ch6Csr, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Ch6Csr, 0>;
    using PhCorrect = mmio::FlagField<Ch6Csr, 1>;
    using AInv = mmio::FlagField<Ch6Csr, 2>;
    using BInv = mmio::FlagField<Ch6Csr, 3>;
    using Divmode = mmio::EnumField<Ch6Csr, 4, 2, PwmCh6CsrDivmode>;
    using PhRet = mmio::FlagField<Ch6Csr, 6>;
    using PhAdv = mmio::FlagField<Ch6Csr, 7>;
  };
  struct Ch6Div : mmio::Register<Ch6Div, mmio::access::RW, AtomicOps> {
    using Frac = mmio::Field<Ch6Div, 0, 4>;
    using Int_ = mmio::Field<Ch6Div, 4, 8>;
  };
  struct Ch6Ctr : mmio::Register<Ch6Ctr, mmio::access::RW, AtomicOps> {
    using Ch6CtrField = mmio::Field<Ch6Ctr, 0, 16>;
  };
  struct Ch6Cc : mmio::Register<Ch6Cc, mmio::access::RW, AtomicOps> {
    using A = mmio::Field<Ch6Cc, 0, 16>;
    using B = mmio::Field<Ch6Cc, 16, 16>;
  };
  struct Ch6Top : mmio::Register<Ch6Top, mmio::access::RW, AtomicOps> {
    using Ch6TopField = mmio::Field<Ch6Top, 0, 16>;
  };
  struct Ch7Csr : mmio::Register<Ch7Csr, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Ch7Csr, 0>;
    using PhCorrect = mmio::FlagField<Ch7Csr, 1>;
    using AInv = mmio::FlagField<Ch7Csr, 2>;
    using BInv = mmio::FlagField<Ch7Csr, 3>;
    using Divmode = mmio::EnumField<Ch7Csr, 4, 2, PwmCh7CsrDivmode>;
    using PhRet = mmio::FlagField<Ch7Csr, 6>;
    using PhAdv = mmio::FlagField<Ch7Csr, 7>;
  };
  struct Ch7Div : mmio::Register<Ch7Div, mmio::access::RW, AtomicOps> {
    using Frac = mmio::Field<Ch7Div, 0, 4>;
    using Int_ = mmio::Field<Ch7Div, 4, 8>;
  };
  struct Ch7Ctr : mmio::Register<Ch7Ctr, mmio::access::RW, AtomicOps> {
    using Ch7CtrField = mmio::Field<Ch7Ctr, 0, 16>;
  };
  struct Ch7Cc : mmio::Register<Ch7Cc, mmio::access::RW, AtomicOps> {
    using A = mmio::Field<Ch7Cc, 0, 16>;
    using B = mmio::Field<Ch7Cc, 16, 16>;
  };
  struct Ch7Top : mmio::Register<Ch7Top, mmio::access::RW, AtomicOps> {
    using Ch7TopField = mmio::Field<Ch7Top, 0, 16>;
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

  Ch0Csr ch0_csr;  // 0x0000
  Ch0Div ch0_div;  // 0x0004
  Ch0Ctr ch0_ctr;  // 0x0008
  Ch0Cc ch0_cc;  // 0x000c
  Ch0Top ch0_top;  // 0x0010
  Ch1Csr ch1_csr;  // 0x0014
  Ch1Div ch1_div;  // 0x0018
  Ch1Ctr ch1_ctr;  // 0x001c
  Ch1Cc ch1_cc;  // 0x0020
  Ch1Top ch1_top;  // 0x0024
  Ch2Csr ch2_csr;  // 0x0028
  Ch2Div ch2_div;  // 0x002c
  Ch2Ctr ch2_ctr;  // 0x0030
  Ch2Cc ch2_cc;  // 0x0034
  Ch2Top ch2_top;  // 0x0038
  Ch3Csr ch3_csr;  // 0x003c
  Ch3Div ch3_div;  // 0x0040
  Ch3Ctr ch3_ctr;  // 0x0044
  Ch3Cc ch3_cc;  // 0x0048
  Ch3Top ch3_top;  // 0x004c
  Ch4Csr ch4_csr;  // 0x0050
  Ch4Div ch4_div;  // 0x0054
  Ch4Ctr ch4_ctr;  // 0x0058
  Ch4Cc ch4_cc;  // 0x005c
  Ch4Top ch4_top;  // 0x0060
  Ch5Csr ch5_csr;  // 0x0064
  Ch5Div ch5_div;  // 0x0068
  Ch5Ctr ch5_ctr;  // 0x006c
  Ch5Cc ch5_cc;  // 0x0070
  Ch5Top ch5_top;  // 0x0074
  Ch6Csr ch6_csr;  // 0x0078
  Ch6Div ch6_div;  // 0x007c
  Ch6Ctr ch6_ctr;  // 0x0080
  Ch6Cc ch6_cc;  // 0x0084
  Ch6Top ch6_top;  // 0x0088
  Ch7Csr ch7_csr;  // 0x008c
  Ch7Div ch7_div;  // 0x0090
  Ch7Ctr ch7_ctr;  // 0x0094
  Ch7Cc ch7_cc;  // 0x0098
  Ch7Top ch7_top;  // 0x009c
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
static_assert(offsetof(HwPwm, ch0_csr) == 0x0000);
static_assert(offsetof(HwPwm, ch0_div) == 0x0004);
static_assert(offsetof(HwPwm, ch0_ctr) == 0x0008);
static_assert(offsetof(HwPwm, ch0_cc) == 0x000c);
static_assert(offsetof(HwPwm, ch0_top) == 0x0010);
static_assert(offsetof(HwPwm, ch1_csr) == 0x0014);
static_assert(offsetof(HwPwm, ch1_div) == 0x0018);
static_assert(offsetof(HwPwm, ch1_ctr) == 0x001c);
static_assert(offsetof(HwPwm, ch1_cc) == 0x0020);
static_assert(offsetof(HwPwm, ch1_top) == 0x0024);
static_assert(offsetof(HwPwm, ch2_csr) == 0x0028);
static_assert(offsetof(HwPwm, ch2_div) == 0x002c);
static_assert(offsetof(HwPwm, ch2_ctr) == 0x0030);
static_assert(offsetof(HwPwm, ch2_cc) == 0x0034);
static_assert(offsetof(HwPwm, ch2_top) == 0x0038);
static_assert(offsetof(HwPwm, ch3_csr) == 0x003c);
static_assert(offsetof(HwPwm, ch3_div) == 0x0040);
static_assert(offsetof(HwPwm, ch3_ctr) == 0x0044);
static_assert(offsetof(HwPwm, ch3_cc) == 0x0048);
static_assert(offsetof(HwPwm, ch3_top) == 0x004c);
static_assert(offsetof(HwPwm, ch4_csr) == 0x0050);
static_assert(offsetof(HwPwm, ch4_div) == 0x0054);
static_assert(offsetof(HwPwm, ch4_ctr) == 0x0058);
static_assert(offsetof(HwPwm, ch4_cc) == 0x005c);
static_assert(offsetof(HwPwm, ch4_top) == 0x0060);
static_assert(offsetof(HwPwm, ch5_csr) == 0x0064);
static_assert(offsetof(HwPwm, ch5_div) == 0x0068);
static_assert(offsetof(HwPwm, ch5_ctr) == 0x006c);
static_assert(offsetof(HwPwm, ch5_cc) == 0x0070);
static_assert(offsetof(HwPwm, ch5_top) == 0x0074);
static_assert(offsetof(HwPwm, ch6_csr) == 0x0078);
static_assert(offsetof(HwPwm, ch6_div) == 0x007c);
static_assert(offsetof(HwPwm, ch6_ctr) == 0x0080);
static_assert(offsetof(HwPwm, ch6_cc) == 0x0084);
static_assert(offsetof(HwPwm, ch6_top) == 0x0088);
static_assert(offsetof(HwPwm, ch7_csr) == 0x008c);
static_assert(offsetof(HwPwm, ch7_div) == 0x0090);
static_assert(offsetof(HwPwm, ch7_ctr) == 0x0094);
static_assert(offsetof(HwPwm, ch7_cc) == 0x0098);
static_assert(offsetof(HwPwm, ch7_top) == 0x009c);
static_assert(offsetof(HwPwm, en) == 0x00a0);
static_assert(offsetof(HwPwm, intr) == 0x00a4);
static_assert(offsetof(HwPwm, inte) == 0x00a8);
static_assert(offsetof(HwPwm, intf) == 0x00ac);
static_assert(offsetof(HwPwm, ints) == 0x00b0);

}  // namespace rp2040::regs::svd

#endif
