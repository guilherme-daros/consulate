#ifndef CONSULATE_RP2040_REGS_SVD_SCB_HPP
#define CONSULATE_RP2040_REGS_SVD_SCB_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: Scb (part of PPB)

namespace rp2040::regs::svd {

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Scb {
  struct Cpuid : mmio::Register<Cpuid, mmio::access::RO, AtomicOps> {
    using Revision = mmio::Field<Cpuid, 0, 4>;
    using Partno = mmio::Field<Cpuid, 4, 12>;
    using Architecture = mmio::Field<Cpuid, 16, 4>;
    using Variant = mmio::Field<Cpuid, 20, 4>;
    using Implementer = mmio::Field<Cpuid, 24, 8>;
  };
  struct Icsr : mmio::Register<Icsr, mmio::access::Fifo, AtomicOps> {
    using Vectactive = mmio::Field<Icsr, 0, 9>;
    using Vectpending = mmio::Field<Icsr, 12, 9>;
    using Isrpending = mmio::FlagField<Icsr, 22>;
    using Isrpreempt = mmio::FlagField<Icsr, 23>;
    using Pendstclr = mmio::FlagField<Icsr, 25>;
    using Pendstset = mmio::FlagField<Icsr, 26>;
    using Pendsvclr = mmio::FlagField<Icsr, 27>;
    using Pendsvset = mmio::FlagField<Icsr, 28>;
    using Nmipendset = mmio::FlagField<Icsr, 31>;
  };
  struct Vtor : mmio::Register<Vtor, mmio::access::Fifo, AtomicOps> {
    using Tbloff = mmio::Field<Vtor, 8, 24>;
  };
  struct Aircr : mmio::Register<Aircr, mmio::access::Fifo, AtomicOps> {
    using Vectclractive = mmio::FlagField<Aircr, 1>;
    using Sysresetreq = mmio::FlagField<Aircr, 2>;
    using Endianess = mmio::FlagField<Aircr, 15>;
    using Vectkey = mmio::Field<Aircr, 16, 16>;
  };
  struct Scr : mmio::Register<Scr, mmio::access::Fifo, AtomicOps> {
    using Sleeponexit = mmio::FlagField<Scr, 1>;
    using Sleepdeep = mmio::FlagField<Scr, 2>;
    using Sevonpend = mmio::FlagField<Scr, 4>;
  };

  Cpuid cpuid;  // 0x0000
  Icsr icsr;  // 0x0004
  Vtor vtor;  // 0x0008
  Aircr aircr;  // 0x000c
  Scr scr;  // 0x0010
};

inline constexpr std::uintptr_t kScbBase = 0xe000ed00u;
inline Scb<mmio::Rp2040AtomicOps>& scb() noexcept {
  return addr::mmio_at<Scb<mmio::Rp2040AtomicOps>, kScbBase>();
}

using HwScb = Scb<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwScb>);
static_assert(sizeof(HwScb) == 0x0014);
static_assert(offsetof(HwScb, cpuid) == 0x0000);
static_assert(offsetof(HwScb, icsr) == 0x0004);
static_assert(offsetof(HwScb, vtor) == 0x0008);
static_assert(offsetof(HwScb, aircr) == 0x000c);
static_assert(offsetof(HwScb, scr) == 0x0010);

}  // namespace rp2040::regs::svd

#endif
