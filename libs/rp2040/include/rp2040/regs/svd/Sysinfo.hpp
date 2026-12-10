#ifndef CONSULATE_RP2040_REGS_SVD_SYSINFO_HPP
#define CONSULATE_RP2040_REGS_SVD_SYSINFO_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: SYSINFO

namespace rp2040::regs::svd {

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Sysinfo {
  struct ChipId : mmio::Register<ChipId, mmio::access::RO, AtomicOps> {
    using Manufacturer = mmio::Field<ChipId, 0, 12>;
    using Part = mmio::Field<ChipId, 12, 16>;
    using Revision = mmio::Field<ChipId, 28, 4>;
  };
  struct Platform : mmio::Register<Platform, mmio::access::RO, AtomicOps> {
    using Fpga = mmio::FlagField<Platform, 0>;
    using Asic = mmio::FlagField<Platform, 1>;
  };
  struct GitrefRp2040 : mmio::Register<GitrefRp2040, mmio::access::RO, AtomicOps> {
    using GitrefRp2040Field = mmio::Field<GitrefRp2040, 0, 32>;
  };

  ChipId chip_id;  // 0x0000
  Platform platform;  // 0x0004
  std::uint32_t _pad0[14];
  GitrefRp2040 gitref_rp2040;  // 0x0040
};

inline constexpr std::uintptr_t kSysinfoBase = 0x40000000u;
inline Sysinfo<mmio::Rp2040AtomicOps>& sysinfo() noexcept {
  return addr::mmio_at<Sysinfo<mmio::Rp2040AtomicOps>, kSysinfoBase>();
}

using HwSysinfo = Sysinfo<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwSysinfo>);
static_assert(sizeof(HwSysinfo) == 0x0044);
static_assert(offsetof(HwSysinfo, chip_id) == 0x0000);
static_assert(offsetof(HwSysinfo, platform) == 0x0004);
static_assert(offsetof(HwSysinfo, gitref_rp2040) == 0x0040);

}  // namespace rp2040::regs::svd

#endif
