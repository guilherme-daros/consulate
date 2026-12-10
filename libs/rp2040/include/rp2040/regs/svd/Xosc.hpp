#ifndef CONSULATE_RP2040_REGS_SVD_XOSC_HPP
#define CONSULATE_RP2040_REGS_SVD_XOSC_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: XOSC (Controls the crystal oscillator)

namespace rp2040::regs::svd {

enum class XoscCtrlFreqRange : std::uint32_t {
  V115mhz = 0xaa0u,
  Reserved1 = 0xaa1u,
  Reserved2 = 0xaa2u,
  Reserved3 = 0xaa3u,
};

enum class XoscCtrlEnable : std::uint32_t {
  Disable = 0xd1eu,
  Enable = 0xfabu,
};

enum class XoscStatusFreqRange : std::uint32_t {
  V115mhz = 0x0u,
  Reserved1 = 0x1u,
  Reserved2 = 0x2u,
  Reserved3 = 0x3u,
};

enum class XoscDormantDormant : std::uint32_t {
  Dormant = 0x636f6d61u,
  Wake = 0x77616b65u,
};

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Xosc {
  struct Ctrl : mmio::Register<Ctrl, mmio::access::RW, AtomicOps> {
    using FreqRange = mmio::EnumField<Ctrl, 0, 12, XoscCtrlFreqRange>;
    using Enable = mmio::EnumField<Ctrl, 12, 12, XoscCtrlEnable>;
  };
  struct Status : mmio::Register<Status, mmio::access::RW1C, AtomicOps> {
    using FreqRange = mmio::EnumField<Status, 0, 2, XoscStatusFreqRange>;
    using Enabled = mmio::FlagField<Status, 12>;
    using Badwrite = mmio::FlagField<Status, 24>;
    using Stable = mmio::FlagField<Status, 31>;
  };
  struct Dormant : mmio::Register<Dormant, mmio::access::RW, AtomicOps> {
    using DormantField = mmio::EnumField<Dormant, 0, 32, XoscDormantDormant>;
  };
  struct Startup : mmio::Register<Startup, mmio::access::RW, AtomicOps> {
    using Delay = mmio::Field<Startup, 0, 14>;
    using X4 = mmio::FlagField<Startup, 20>;
  };
  struct Count : mmio::Register<Count, mmio::access::RW, AtomicOps> {
    using CountField = mmio::Field<Count, 0, 8>;
  };

  Ctrl ctrl;  // 0x0000
  Status status;  // 0x0004
  Dormant dormant;  // 0x0008
  Startup startup;  // 0x000c
  std::uint32_t _pad0[3];
  Count count;  // 0x001c
};

inline constexpr std::uintptr_t kXoscBase = 0x40024000u;
inline Xosc<mmio::Rp2040AtomicOps>& xosc() noexcept {
  return addr::mmio_at<Xosc<mmio::Rp2040AtomicOps>, kXoscBase>();
}

using HwXosc = Xosc<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwXosc>);
static_assert(sizeof(HwXosc) == 0x0020);
static_assert(offsetof(HwXosc, ctrl) == 0x0000);
static_assert(offsetof(HwXosc, status) == 0x0004);
static_assert(offsetof(HwXosc, dormant) == 0x0008);
static_assert(offsetof(HwXosc, startup) == 0x000c);
static_assert(offsetof(HwXosc, count) == 0x001c);

}  // namespace rp2040::regs::svd

#endif
