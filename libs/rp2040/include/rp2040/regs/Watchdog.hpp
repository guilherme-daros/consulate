#ifndef CONSULATE_RP2040_REGS_WATCHDOG_HPP
#define CONSULATE_RP2040_REGS_WATCHDOG_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// RP2040 WATCHDOG register block (including the 1 MHz TICK generator driving TIMER)
// matching pico-sdk:
//   - src/rp2040/hardware_regs/include/hardware/regs/watchdog.h
//   - src/rp2040/hardware_structs/include/hardware/structs/watchdog.h

namespace rp2040::regs {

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
    using Value = mmio::Field<Load, 0, 24>;
  };

  struct Reason : mmio::Register<Reason, mmio::access::RO, AtomicOps> {
    using Timer = mmio::FlagField<Reason, 0>;
    using Force = mmio::FlagField<Reason, 1>;
  };

  struct Scratch : mmio::Register<Scratch, mmio::access::RW, AtomicOps> {};

  struct Tick : mmio::Register<Tick, mmio::access::RW, AtomicOps> {
    using Cycles = mmio::Field<Tick, 0, 9>;
    using Enable = mmio::FlagField<Tick, 9>;
    using Running = mmio::FlagField<Tick, 10>;
    using Count = mmio::Field<Tick, 11, 9>;
  };

  Ctrl ctrl;           // 0x00
  Load load;           // 0x04
  Reason reason;       // 0x08
  Scratch scratch[8];  // 0x0c..0x28
  Tick tick;           // 0x2c
};

inline Watchdog<mmio::Rp2040AtomicOps>& watchdog() noexcept {
  return addr::mmio_at<Watchdog<mmio::Rp2040AtomicOps>, addr::kWatchdog>();
}

using HwWatchdog = Watchdog<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwWatchdog>);
static_assert(sizeof(HwWatchdog) == 0x0030);
static_assert(offsetof(HwWatchdog, ctrl) == 0x0000);
static_assert(offsetof(HwWatchdog, load) == 0x0004);
static_assert(offsetof(HwWatchdog, reason) == 0x0008);
static_assert(offsetof(HwWatchdog, scratch) == 0x000c);
static_assert(offsetof(HwWatchdog, tick) == 0x002c);

}  // namespace rp2040::regs

#endif
