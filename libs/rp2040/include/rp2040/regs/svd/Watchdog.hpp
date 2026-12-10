#ifndef CONSULATE_RP2040_REGS_SVD_WATCHDOG_HPP
#define CONSULATE_RP2040_REGS_SVD_WATCHDOG_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: WATCHDOG

namespace rp2040::regs::svd {

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Watchdog {
  struct Ctrl : mmio::Register<Ctrl, mmio::access::RW, AtomicOps> {
    using Time = mmio::Field<Ctrl, 0, 24>;
    using PauseJtag = mmio::FlagField<Ctrl, 24>;
    using PauseDbg0 = mmio::FlagField<Ctrl, 25>;
    using PauseDbg1 = mmio::FlagField<Ctrl, 26>;
    using Enable = mmio::FlagField<Ctrl, 30>;
    using Trigger = mmio::FlagField<Ctrl, 31>;
  };
  struct Load : mmio::Register<Load, mmio::access::WO, AtomicOps> {
    using LoadField = mmio::Field<Load, 0, 24>;
  };
  struct Reason : mmio::Register<Reason, mmio::access::RO, AtomicOps> {
    using Timer = mmio::FlagField<Reason, 0>;
    using Force = mmio::FlagField<Reason, 1>;
  };
  struct Scratch0 : mmio::Register<Scratch0, mmio::access::RW, AtomicOps> {
    using Scratch0Field = mmio::Field<Scratch0, 0, 32>;
  };
  struct Scratch1 : mmio::Register<Scratch1, mmio::access::RW, AtomicOps> {
    using Scratch1Field = mmio::Field<Scratch1, 0, 32>;
  };
  struct Scratch2 : mmio::Register<Scratch2, mmio::access::RW, AtomicOps> {
    using Scratch2Field = mmio::Field<Scratch2, 0, 32>;
  };
  struct Scratch3 : mmio::Register<Scratch3, mmio::access::RW, AtomicOps> {
    using Scratch3Field = mmio::Field<Scratch3, 0, 32>;
  };
  struct Scratch4 : mmio::Register<Scratch4, mmio::access::RW, AtomicOps> {
    using Scratch4Field = mmio::Field<Scratch4, 0, 32>;
  };
  struct Scratch5 : mmio::Register<Scratch5, mmio::access::RW, AtomicOps> {
    using Scratch5Field = mmio::Field<Scratch5, 0, 32>;
  };
  struct Scratch6 : mmio::Register<Scratch6, mmio::access::RW, AtomicOps> {
    using Scratch6Field = mmio::Field<Scratch6, 0, 32>;
  };
  struct Scratch7 : mmio::Register<Scratch7, mmio::access::RW, AtomicOps> {
    using Scratch7Field = mmio::Field<Scratch7, 0, 32>;
  };
  struct Tick : mmio::Register<Tick, mmio::access::RW, AtomicOps> {
    using Cycles = mmio::Field<Tick, 0, 9>;
    using Enable = mmio::FlagField<Tick, 9>;
    using Running = mmio::FlagField<Tick, 10>;
    using Count = mmio::Field<Tick, 11, 9>;
  };

  Ctrl ctrl;  // 0x0000
  Load load;  // 0x0004
  Reason reason;  // 0x0008
  Scratch0 scratch0;  // 0x000c
  Scratch1 scratch1;  // 0x0010
  Scratch2 scratch2;  // 0x0014
  Scratch3 scratch3;  // 0x0018
  Scratch4 scratch4;  // 0x001c
  Scratch5 scratch5;  // 0x0020
  Scratch6 scratch6;  // 0x0024
  Scratch7 scratch7;  // 0x0028
  Tick tick;  // 0x002c
};

inline constexpr std::uintptr_t kWatchdogBase = 0x40058000u;
inline Watchdog<mmio::Rp2040AtomicOps>& watchdog() noexcept {
  return addr::mmio_at<Watchdog<mmio::Rp2040AtomicOps>, kWatchdogBase>();
}

using HwWatchdog = Watchdog<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwWatchdog>);
static_assert(sizeof(HwWatchdog) == 0x0030);
static_assert(offsetof(HwWatchdog, ctrl) == 0x0000);
static_assert(offsetof(HwWatchdog, load) == 0x0004);
static_assert(offsetof(HwWatchdog, reason) == 0x0008);
static_assert(offsetof(HwWatchdog, scratch0) == 0x000c);
static_assert(offsetof(HwWatchdog, scratch1) == 0x0010);
static_assert(offsetof(HwWatchdog, scratch2) == 0x0014);
static_assert(offsetof(HwWatchdog, scratch3) == 0x0018);
static_assert(offsetof(HwWatchdog, scratch4) == 0x001c);
static_assert(offsetof(HwWatchdog, scratch5) == 0x0020);
static_assert(offsetof(HwWatchdog, scratch6) == 0x0024);
static_assert(offsetof(HwWatchdog, scratch7) == 0x0028);
static_assert(offsetof(HwWatchdog, tick) == 0x002c);

}  // namespace rp2040::regs::svd

#endif
