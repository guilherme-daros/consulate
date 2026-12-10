#ifndef CONSULATE_RP2040_REGS_PLL_HPP
#define CONSULATE_RP2040_REGS_PLL_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// RP2040 PLL register block (PLL_SYS and PLL_USB) matching pico-sdk:
//   - src/rp2040/hardware_regs/include/hardware/regs/pll.h
//   - src/rp2040/hardware_structs/include/hardware/structs/pll.h

namespace rp2040::regs {

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Pll {
  struct Cs : mmio::Register<Cs, mmio::access::RW, AtomicOps> {
    using RefDiv = mmio::Field<Cs, 0, 6>;
    using Bypass = mmio::FlagField<Cs, 8>;
    using Lock = mmio::FlagField<Cs, 31>;
  };

  struct Pwr : mmio::Register<Pwr, mmio::access::RW, AtomicOps> {
    using Pd = mmio::FlagField<Pwr, 0>;
    using DsmPd = mmio::FlagField<Pwr, 2>;
    using PostDivPd = mmio::FlagField<Pwr, 3>;
    using VcoPd = mmio::FlagField<Pwr, 5>;
  };

  struct FbDivInt : mmio::Register<FbDivInt, mmio::access::RW, AtomicOps> {
    using Value = mmio::Field<FbDivInt, 0, 12>;
  };

  struct Prim : mmio::Register<Prim, mmio::access::RW, AtomicOps> {
    using PostDiv2 = mmio::Field<Prim, 12, 3>;
    using PostDiv1 = mmio::Field<Prim, 16, 3>;
  };

  Cs cs;               // 0x00
  Pwr pwr;             // 0x04
  FbDivInt fbdiv_int;  // 0x08
  Prim prim;           // 0x0c
};

inline Pll<mmio::Rp2040AtomicOps>& pll_sys() noexcept {
  return addr::mmio_at<Pll<mmio::Rp2040AtomicOps>, addr::kPllSys>();
}

inline Pll<mmio::Rp2040AtomicOps>& pll_usb() noexcept {
  return addr::mmio_at<Pll<mmio::Rp2040AtomicOps>, addr::kPllUsb>();
}

using HwPll = Pll<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwPll>);
static_assert(sizeof(HwPll) == 0x0010);
static_assert(offsetof(HwPll, cs) == 0x0000);
static_assert(offsetof(HwPll, pwr) == 0x0004);
static_assert(offsetof(HwPll, fbdiv_int) == 0x0008);
static_assert(offsetof(HwPll, prim) == 0x000c);

}  // namespace rp2040::regs

#endif
