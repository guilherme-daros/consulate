#ifndef CONSULATE_RP2040_REGS_SVD_SYSCFG_HPP
#define CONSULATE_RP2040_REGS_SVD_SYSCFG_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: SYSCFG (Register block for various chip control signals)

namespace rp2040::regs::svd {

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Syscfg {
  struct Proc0NmiMask : mmio::Register<Proc0NmiMask, mmio::access::RW, AtomicOps> {
    using Proc0NmiMaskField = mmio::Field<Proc0NmiMask, 0, 32>;
  };
  struct Proc1NmiMask : mmio::Register<Proc1NmiMask, mmio::access::RW, AtomicOps> {
    using Proc1NmiMaskField = mmio::Field<Proc1NmiMask, 0, 32>;
  };
  struct ProcConfig : mmio::Register<ProcConfig, mmio::access::RW, AtomicOps> {
    using Proc0Halted = mmio::FlagField<ProcConfig, 0>;
    using Proc1Halted = mmio::FlagField<ProcConfig, 1>;
    using Proc0DapInstid = mmio::Field<ProcConfig, 24, 4>;
    using Proc1DapInstid = mmio::Field<ProcConfig, 28, 4>;
  };
  struct ProcInSyncBypass : mmio::Register<ProcInSyncBypass, mmio::access::RW, AtomicOps> {
    using ProcInSyncBypassField = mmio::Field<ProcInSyncBypass, 0, 30>;
  };
  struct ProcInSyncBypassHi : mmio::Register<ProcInSyncBypassHi, mmio::access::RW, AtomicOps> {
    using ProcInSyncBypassHiField = mmio::Field<ProcInSyncBypassHi, 0, 6>;
  };
  struct Dbgforce : mmio::Register<Dbgforce, mmio::access::RW, AtomicOps> {
    using Proc0Swdo = mmio::FlagField<Dbgforce, 0>;
    using Proc0Swdi = mmio::FlagField<Dbgforce, 1>;
    using Proc0Swclk = mmio::FlagField<Dbgforce, 2>;
    using Proc0Attach = mmio::FlagField<Dbgforce, 3>;
    using Proc1Swdo = mmio::FlagField<Dbgforce, 4>;
    using Proc1Swdi = mmio::FlagField<Dbgforce, 5>;
    using Proc1Swclk = mmio::FlagField<Dbgforce, 6>;
    using Proc1Attach = mmio::FlagField<Dbgforce, 7>;
  };
  struct Mempowerdown : mmio::Register<Mempowerdown, mmio::access::RW, AtomicOps> {
    using Sram0 = mmio::FlagField<Mempowerdown, 0>;
    using Sram1 = mmio::FlagField<Mempowerdown, 1>;
    using Sram2 = mmio::FlagField<Mempowerdown, 2>;
    using Sram3 = mmio::FlagField<Mempowerdown, 3>;
    using Sram4 = mmio::FlagField<Mempowerdown, 4>;
    using Sram5 = mmio::FlagField<Mempowerdown, 5>;
    using Usb = mmio::FlagField<Mempowerdown, 6>;
    using Rom = mmio::FlagField<Mempowerdown, 7>;
  };

  Proc0NmiMask proc0_nmi_mask;  // 0x0000
  Proc1NmiMask proc1_nmi_mask;  // 0x0004
  ProcConfig proc_config;  // 0x0008
  ProcInSyncBypass proc_in_sync_bypass;  // 0x000c
  ProcInSyncBypassHi proc_in_sync_bypass_hi;  // 0x0010
  Dbgforce dbgforce;  // 0x0014
  Mempowerdown mempowerdown;  // 0x0018
};

inline constexpr std::uintptr_t kSyscfgBase = 0x40004000u;
inline Syscfg<mmio::Rp2040AtomicOps>& syscfg() noexcept {
  return addr::mmio_at<Syscfg<mmio::Rp2040AtomicOps>, kSyscfgBase>();
}

using HwSyscfg = Syscfg<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwSyscfg>);
static_assert(sizeof(HwSyscfg) == 0x001c);
static_assert(offsetof(HwSyscfg, proc0_nmi_mask) == 0x0000);
static_assert(offsetof(HwSyscfg, proc1_nmi_mask) == 0x0004);
static_assert(offsetof(HwSyscfg, proc_config) == 0x0008);
static_assert(offsetof(HwSyscfg, proc_in_sync_bypass) == 0x000c);
static_assert(offsetof(HwSyscfg, proc_in_sync_bypass_hi) == 0x0010);
static_assert(offsetof(HwSyscfg, dbgforce) == 0x0014);
static_assert(offsetof(HwSyscfg, mempowerdown) == 0x0018);

}  // namespace rp2040::regs::svd

#endif
