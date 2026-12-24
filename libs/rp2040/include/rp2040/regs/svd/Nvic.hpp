#ifndef CONSULATE_RP2040_REGS_SVD_NVIC_HPP
#define CONSULATE_RP2040_REGS_SVD_NVIC_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"
#include "rp2040/regs/types/Nvic.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: Nvic (part of PPB)

namespace rp2040::regs::svd {

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Nvic : rp2040::regs::NvicMaskOps<Nvic<AtomicOps>, AtomicOps> {
  struct Iser : mmio::Register<Iser, mmio::access::Fifo, AtomicOps> {
    using Setena = mmio::Field<Iser, 0, 32>;
  };
  struct Icer : mmio::Register<Icer, mmio::access::Fifo, AtomicOps> {
    using Clrena = mmio::Field<Icer, 0, 32>;
  };
  struct Ispr : mmio::Register<Ispr, mmio::access::Fifo, AtomicOps> {
    using Setpend = mmio::Field<Ispr, 0, 32>;
  };
  struct Icpr : mmio::Register<Icpr, mmio::access::Fifo, AtomicOps> {
    using Clrpend = mmio::Field<Icpr, 0, 32>;
  };
  struct Ipr : mmio::Register<Ipr, mmio::access::Fifo, AtomicOps> {};

  Iser iser;  // 0x0000
  std::uint32_t _pad0[31];
  Icer icer;  // 0x0080
  std::uint32_t _pad1[31];
  Ispr ispr;  // 0x0100
  std::uint32_t _pad2[31];
  Icpr icpr;  // 0x0180
  std::uint32_t _pad3[95];
  Ipr ipr[8];  // 0x0300
};

inline constexpr std::uintptr_t kNvicBase = 0xe000e100u;
inline Nvic<mmio::Rp2040AtomicOps>& nvic() noexcept {
  return addr::mmio_at<Nvic<mmio::Rp2040AtomicOps>, kNvicBase>();
}

using HwNvic = Nvic<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwNvic>);
static_assert(sizeof(HwNvic) == 0x0320);
static_assert(offsetof(HwNvic, iser) == 0x0000);
static_assert(offsetof(HwNvic, icer) == 0x0080);
static_assert(offsetof(HwNvic, ispr) == 0x0100);
static_assert(offsetof(HwNvic, icpr) == 0x0180);
static_assert(offsetof(HwNvic, ipr) == 0x0300);

}  // namespace rp2040::regs::svd

#endif
