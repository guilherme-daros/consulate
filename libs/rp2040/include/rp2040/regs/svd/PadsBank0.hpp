#ifndef CONSULATE_RP2040_REGS_SVD_PADSBANK0_HPP
#define CONSULATE_RP2040_REGS_SVD_PADSBANK0_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"
#include "rp2040/regs/types/PadsBank0.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: PADS_BANK0

namespace rp2040::regs::svd {

enum class PadsBank0SwclkDrive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0SwdDrive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct PadsBank0 {
  struct VoltageSelect : mmio::Register<VoltageSelect, mmio::access::RW, AtomicOps> {
    using Value = mmio::EnumField<VoltageSelect, 0, 1, rp2040::regs::PadVoltage>;
  };
  struct PadCtrl : mmio::Register<PadCtrl, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::EnumField<PadCtrl, 0, 1, rp2040::regs::SlewRate>;
    using Schmitt = mmio::FlagField<PadCtrl, 1>;
    using Pde = mmio::FlagField<PadCtrl, 2>;
    using Pue = mmio::FlagField<PadCtrl, 3>;
    using Drive = mmio::EnumField<PadCtrl, 4, 2, rp2040::regs::DriveStrength>;
    using Ie = mmio::FlagField<PadCtrl, 6>;
    using Od = mmio::FlagField<PadCtrl, 7>;
  };
  struct Swclk : mmio::Register<Swclk, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Swclk, 0>;
    using Schmitt = mmio::FlagField<Swclk, 1>;
    using Pde = mmio::FlagField<Swclk, 2>;
    using Pue = mmio::FlagField<Swclk, 3>;
    using Drive = mmio::EnumField<Swclk, 4, 2, PadsBank0SwclkDrive>;
    using Ie = mmio::FlagField<Swclk, 6>;
    using Od = mmio::FlagField<Swclk, 7>;
  };
  struct Swd : mmio::Register<Swd, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Swd, 0>;
    using Schmitt = mmio::FlagField<Swd, 1>;
    using Pde = mmio::FlagField<Swd, 2>;
    using Pue = mmio::FlagField<Swd, 3>;
    using Drive = mmio::EnumField<Swd, 4, 2, PadsBank0SwdDrive>;
    using Ie = mmio::FlagField<Swd, 6>;
    using Od = mmio::FlagField<Swd, 7>;
  };

  VoltageSelect voltage_select;  // 0x0000
  PadCtrl io[30];  // 0x0004
  Swclk swclk;  // 0x007c
  Swd swd;  // 0x0080
};

inline constexpr std::uintptr_t kPadsBank0Base = 0x4001c000u;
inline PadsBank0<mmio::Rp2040AtomicOps>& pads_bank0() noexcept {
  return addr::mmio_at<PadsBank0<mmio::Rp2040AtomicOps>, kPadsBank0Base>();
}

using HwPadsBank0 = PadsBank0<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwPadsBank0>);
static_assert(sizeof(HwPadsBank0) == 0x0084);
static_assert(offsetof(HwPadsBank0, voltage_select) == 0x0000);
static_assert(offsetof(HwPadsBank0, io) == 0x0004);
static_assert(std::extent_v<decltype(HwPadsBank0::io)> == rp2040::regs::kNumBank0Gpios);
static_assert(offsetof(HwPadsBank0, swclk) == 0x007c);
static_assert(offsetof(HwPadsBank0, swd) == 0x0080);

}  // namespace rp2040::regs::svd

#endif
