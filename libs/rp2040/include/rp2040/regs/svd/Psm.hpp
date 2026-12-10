#ifndef CONSULATE_RP2040_REGS_SVD_PSM_HPP
#define CONSULATE_RP2040_REGS_SVD_PSM_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: PSM

namespace rp2040::regs::svd {

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Psm {
  struct FrceOn : mmio::Register<FrceOn, mmio::access::RW, AtomicOps> {
    using Rosc = mmio::FlagField<FrceOn, 0>;
    using Xosc = mmio::FlagField<FrceOn, 1>;
    using Clocks = mmio::FlagField<FrceOn, 2>;
    using Resets = mmio::FlagField<FrceOn, 3>;
    using Busfabric = mmio::FlagField<FrceOn, 4>;
    using Rom = mmio::FlagField<FrceOn, 5>;
    using Sram0 = mmio::FlagField<FrceOn, 6>;
    using Sram1 = mmio::FlagField<FrceOn, 7>;
    using Sram2 = mmio::FlagField<FrceOn, 8>;
    using Sram3 = mmio::FlagField<FrceOn, 9>;
    using Sram4 = mmio::FlagField<FrceOn, 10>;
    using Sram5 = mmio::FlagField<FrceOn, 11>;
    using Xip = mmio::FlagField<FrceOn, 12>;
    using VregAndChipReset = mmio::FlagField<FrceOn, 13>;
    using Sio = mmio::FlagField<FrceOn, 14>;
    using Proc0 = mmio::FlagField<FrceOn, 15>;
    using Proc1 = mmio::FlagField<FrceOn, 16>;
  };
  struct FrceOff : mmio::Register<FrceOff, mmio::access::RW, AtomicOps> {
    using Rosc = mmio::FlagField<FrceOff, 0>;
    using Xosc = mmio::FlagField<FrceOff, 1>;
    using Clocks = mmio::FlagField<FrceOff, 2>;
    using Resets = mmio::FlagField<FrceOff, 3>;
    using Busfabric = mmio::FlagField<FrceOff, 4>;
    using Rom = mmio::FlagField<FrceOff, 5>;
    using Sram0 = mmio::FlagField<FrceOff, 6>;
    using Sram1 = mmio::FlagField<FrceOff, 7>;
    using Sram2 = mmio::FlagField<FrceOff, 8>;
    using Sram3 = mmio::FlagField<FrceOff, 9>;
    using Sram4 = mmio::FlagField<FrceOff, 10>;
    using Sram5 = mmio::FlagField<FrceOff, 11>;
    using Xip = mmio::FlagField<FrceOff, 12>;
    using VregAndChipReset = mmio::FlagField<FrceOff, 13>;
    using Sio = mmio::FlagField<FrceOff, 14>;
    using Proc0 = mmio::FlagField<FrceOff, 15>;
    using Proc1 = mmio::FlagField<FrceOff, 16>;
  };
  struct Wdsel : mmio::Register<Wdsel, mmio::access::RW, AtomicOps> {
    using Rosc = mmio::FlagField<Wdsel, 0>;
    using Xosc = mmio::FlagField<Wdsel, 1>;
    using Clocks = mmio::FlagField<Wdsel, 2>;
    using Resets = mmio::FlagField<Wdsel, 3>;
    using Busfabric = mmio::FlagField<Wdsel, 4>;
    using Rom = mmio::FlagField<Wdsel, 5>;
    using Sram0 = mmio::FlagField<Wdsel, 6>;
    using Sram1 = mmio::FlagField<Wdsel, 7>;
    using Sram2 = mmio::FlagField<Wdsel, 8>;
    using Sram3 = mmio::FlagField<Wdsel, 9>;
    using Sram4 = mmio::FlagField<Wdsel, 10>;
    using Sram5 = mmio::FlagField<Wdsel, 11>;
    using Xip = mmio::FlagField<Wdsel, 12>;
    using VregAndChipReset = mmio::FlagField<Wdsel, 13>;
    using Sio = mmio::FlagField<Wdsel, 14>;
    using Proc0 = mmio::FlagField<Wdsel, 15>;
    using Proc1 = mmio::FlagField<Wdsel, 16>;
  };
  struct Done : mmio::Register<Done, mmio::access::RO, AtomicOps> {
    using Rosc = mmio::FlagField<Done, 0>;
    using Xosc = mmio::FlagField<Done, 1>;
    using Clocks = mmio::FlagField<Done, 2>;
    using Resets = mmio::FlagField<Done, 3>;
    using Busfabric = mmio::FlagField<Done, 4>;
    using Rom = mmio::FlagField<Done, 5>;
    using Sram0 = mmio::FlagField<Done, 6>;
    using Sram1 = mmio::FlagField<Done, 7>;
    using Sram2 = mmio::FlagField<Done, 8>;
    using Sram3 = mmio::FlagField<Done, 9>;
    using Sram4 = mmio::FlagField<Done, 10>;
    using Sram5 = mmio::FlagField<Done, 11>;
    using Xip = mmio::FlagField<Done, 12>;
    using VregAndChipReset = mmio::FlagField<Done, 13>;
    using Sio = mmio::FlagField<Done, 14>;
    using Proc0 = mmio::FlagField<Done, 15>;
    using Proc1 = mmio::FlagField<Done, 16>;
  };

  FrceOn frce_on;  // 0x0000
  FrceOff frce_off;  // 0x0004
  Wdsel wdsel;  // 0x0008
  Done done;  // 0x000c
};

inline constexpr std::uintptr_t kPsmBase = 0x40010000u;
inline Psm<mmio::Rp2040AtomicOps>& psm() noexcept {
  return addr::mmio_at<Psm<mmio::Rp2040AtomicOps>, kPsmBase>();
}

using HwPsm = Psm<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwPsm>);
static_assert(sizeof(HwPsm) == 0x0010);
static_assert(offsetof(HwPsm, frce_on) == 0x0000);
static_assert(offsetof(HwPsm, frce_off) == 0x0004);
static_assert(offsetof(HwPsm, wdsel) == 0x0008);
static_assert(offsetof(HwPsm, done) == 0x000c);

}  // namespace rp2040::regs::svd

#endif
