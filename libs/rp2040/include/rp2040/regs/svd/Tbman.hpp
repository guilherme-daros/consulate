#ifndef CONSULATE_RP2040_REGS_SVD_TBMAN_HPP
#define CONSULATE_RP2040_REGS_SVD_TBMAN_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: TBMAN (Testbench manager. Allows the programmer to know what platform their software is running on.)

namespace rp2040::regs::svd {

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Tbman {
  struct Platform : mmio::Register<Platform, mmio::access::RO, AtomicOps> {
    using Asic = mmio::FlagField<Platform, 0>;
    using Fpga = mmio::FlagField<Platform, 1>;
  };

  Platform platform;  // 0x0000
};

inline constexpr std::uintptr_t kTbmanBase = 0x4006c000u;
inline Tbman<mmio::Rp2040AtomicOps>& tbman() noexcept {
  return addr::mmio_at<Tbman<mmio::Rp2040AtomicOps>, kTbmanBase>();
}

using HwTbman = Tbman<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwTbman>);
static_assert(sizeof(HwTbman) == 0x0004);
static_assert(offsetof(HwTbman, platform) == 0x0000);

}  // namespace rp2040::regs::svd

#endif
