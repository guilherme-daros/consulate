#ifndef CONSULATE_RP2040_REGS_SVD_VREGANDCHIPRESET_HPP
#define CONSULATE_RP2040_REGS_SVD_VREGANDCHIPRESET_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: VREG_AND_CHIP_RESET (control and status for on-chip voltage regulator and chip level reset subsystem)

namespace rp2040::regs::svd {

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct VregAndChipReset {
  struct Vreg : mmio::Register<Vreg, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Vreg, 0>;
    using Hiz = mmio::FlagField<Vreg, 1>;
    using Vsel = mmio::Field<Vreg, 4, 4>;
    using Rok = mmio::FlagField<Vreg, 12>;
  };
  struct Bod : mmio::Register<Bod, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Bod, 0>;
    using Vsel = mmio::Field<Bod, 4, 4>;
  };
  struct ChipReset : mmio::Register<ChipReset, mmio::access::RW1C, AtomicOps> {
    using HadPor = mmio::FlagField<ChipReset, 8>;
    using HadRun = mmio::FlagField<ChipReset, 16>;
    using HadPsmRestart = mmio::FlagField<ChipReset, 20>;
    using PsmRestartFlag = mmio::FlagField<ChipReset, 24>;
  };

  Vreg vreg;  // 0x0000
  Bod bod;  // 0x0004
  ChipReset chip_reset;  // 0x0008
};

inline constexpr std::uintptr_t kVregAndChipResetBase = 0x40064000u;
inline VregAndChipReset<mmio::Rp2040AtomicOps>& vregandchipreset() noexcept {
  return addr::mmio_at<VregAndChipReset<mmio::Rp2040AtomicOps>, kVregAndChipResetBase>();
}

using HwVregAndChipReset = VregAndChipReset<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwVregAndChipReset>);
static_assert(sizeof(HwVregAndChipReset) == 0x000c);
static_assert(offsetof(HwVregAndChipReset, vreg) == 0x0000);
static_assert(offsetof(HwVregAndChipReset, bod) == 0x0004);
static_assert(offsetof(HwVregAndChipReset, chip_reset) == 0x0008);

}  // namespace rp2040::regs::svd

#endif
