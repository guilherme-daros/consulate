#ifndef CONSULATE_RP2040_REGS_SVD_PLL_HPP
#define CONSULATE_RP2040_REGS_SVD_PLL_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: PLL_SYS

namespace rp2040::regs::svd {

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Pll {
  struct Cs : mmio::Register<Cs, mmio::access::RW, AtomicOps> {
    using Refdiv = mmio::Field<Cs, 0, 6>;
    using Bypass = mmio::FlagField<Cs, 8>;
    using Lock = mmio::FlagField<Cs, 31>;
  };
  struct Pwr : mmio::Register<Pwr, mmio::access::RW, AtomicOps> {
    using Pd = mmio::FlagField<Pwr, 0>;
    using Dsmpd = mmio::FlagField<Pwr, 2>;
    using Postdivpd = mmio::FlagField<Pwr, 3>;
    using Vcopd = mmio::FlagField<Pwr, 5>;
  };
  struct FbdivInt : mmio::Register<FbdivInt, mmio::access::RW, AtomicOps> {
    using Value = mmio::Field<FbdivInt, 0, 12>;
  };
  struct Prim : mmio::Register<Prim, mmio::access::RW, AtomicOps> {
    using Postdiv2 = mmio::Field<Prim, 12, 3>;
    using Postdiv1 = mmio::Field<Prim, 16, 3>;
  };

  Cs cs;  // 0x0000
  Pwr pwr;  // 0x0004
  FbdivInt fbdiv_int;  // 0x0008
  Prim prim;  // 0x000c
};

inline constexpr std::uintptr_t kPll0Base = 0x40028000u;
inline constexpr std::uintptr_t kPll1Base = 0x4002c000u;

inline Pll<mmio::Rp2040AtomicOps>& pll_sys() noexcept {
  return addr::mmio_at<Pll<mmio::Rp2040AtomicOps>, kPll0Base>();
}
inline Pll<mmio::Rp2040AtomicOps>& pll_usb() noexcept {
  return addr::mmio_at<Pll<mmio::Rp2040AtomicOps>, kPll1Base>();
}

using HwPll = Pll<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwPll>);
static_assert(sizeof(HwPll) == 0x0010);
static_assert(offsetof(HwPll, cs) == 0x0000);
static_assert(offsetof(HwPll, pwr) == 0x0004);
static_assert(offsetof(HwPll, fbdiv_int) == 0x0008);
static_assert(offsetof(HwPll, prim) == 0x000c);

}  // namespace rp2040::regs::svd

#endif
