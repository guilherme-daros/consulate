#ifndef CONSULATE_RP2040_REGS_TIMER_HPP
#define CONSULATE_RP2040_REGS_TIMER_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// RP2040 64-bit 1 us hardware Timer register block matching pico-sdk:
//   - src/rp2040/hardware_regs/include/hardware/regs/timer.h
//   - src/rp2040/hardware_structs/include/hardware/structs/timer.h

namespace rp2040::regs {

inline constexpr unsigned kNumTimerAlarms = 4u;

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Timer {
  // 0x00 / 0x04: Write-only 64-bit time load registers (write TIMELW then TIMEHW)
  struct TimeHw : mmio::Register<TimeHw, mmio::access::WO, AtomicOps> {};
  struct TimeLw : mmio::Register<TimeLw, mmio::access::WO, AtomicOps> {};

  // 0x08 / 0x0c: Latched read-only time registers (reading TIMELR latches TIMEHR)
  struct TimeHr : mmio::Register<TimeHr, mmio::access::RO, AtomicOps> {};
  struct TimeLr : mmio::Register<TimeLr, mmio::access::RO, AtomicOps> {};

  // 0x10..0x1c: Alarm target registers (writing arms the alarm)
  struct Alarm : mmio::Register<Alarm, mmio::access::RW, AtomicOps> {};

  // 0x20: Armed status (read) / write-1-to-disarm (RW1C)
  struct Armed : mmio::Register<Armed, mmio::access::RW1C, AtomicOps> {
    using Alarm0 = mmio::FlagField<Armed, 0>;
    using Alarm1 = mmio::FlagField<Armed, 1>;
    using Alarm2 = mmio::FlagField<Armed, 2>;
    using Alarm3 = mmio::FlagField<Armed, 3>;
  };

  // 0x24 / 0x28: Unlatched raw time registers (no side effects; multicore/ISR safe)
  struct TimeRawH : mmio::Register<TimeRawH, mmio::access::RO, AtomicOps> {};
  struct TimeRawL : mmio::Register<TimeRawL, mmio::access::RO, AtomicOps> {};

  // 0x2c: Pause timer while cores are halted in debug
  struct DbgPause : mmio::Register<DbgPause, mmio::access::RW, AtomicOps> {
    using Dbg0 = mmio::FlagField<DbgPause, 1>;  // [1] DBG0
    using Dbg1 = mmio::FlagField<DbgPause, 2>;  // [2] DBG1
  };

  // 0x30: Software timer pause
  struct Pause : mmio::Register<Pause, mmio::access::RW, AtomicOps> {
    using Enable = mmio::FlagField<Pause, 0>;  // [0] PAUSE
  };

  // 0x34: Raw interrupts (readable + write-1-to-clear)
  struct Intr : mmio::Register<Intr, mmio::access::RW1C, AtomicOps> {
    using Alarm0 = mmio::FlagField<Intr, 0>;
    using Alarm1 = mmio::FlagField<Intr, 1>;
    using Alarm2 = mmio::FlagField<Intr, 2>;
    using Alarm3 = mmio::FlagField<Intr, 3>;
  };

  // 0x38: Interrupt enable
  struct Inte : mmio::Register<Inte, mmio::access::RW, AtomicOps> {
    using Alarm0 = mmio::FlagField<Inte, 0>;
    using Alarm1 = mmio::FlagField<Inte, 1>;
    using Alarm2 = mmio::FlagField<Inte, 2>;
    using Alarm3 = mmio::FlagField<Inte, 3>;
  };

  // 0x3c: Interrupt force
  struct Intf : mmio::Register<Intf, mmio::access::RW, AtomicOps> {
    using Alarm0 = mmio::FlagField<Intf, 0>;
    using Alarm1 = mmio::FlagField<Intf, 1>;
    using Alarm2 = mmio::FlagField<Intf, 2>;
    using Alarm3 = mmio::FlagField<Intf, 3>;
  };

  // 0x40: Masked interrupt status (read-only)
  struct Ints : mmio::Register<Ints, mmio::access::RO, AtomicOps> {
    using Alarm0 = mmio::FlagField<Ints, 0>;
    using Alarm1 = mmio::FlagField<Ints, 1>;
    using Alarm2 = mmio::FlagField<Ints, 2>;
    using Alarm3 = mmio::FlagField<Ints, 3>;
  };

  TimeHw timehw;                 // 0x00
  TimeLw timelw;                 // 0x04
  TimeHr timehr;                 // 0x08
  TimeLr timelr;                 // 0x0c
  Alarm alarm[kNumTimerAlarms];  // 0x10..0x1c
  Armed armed;                   // 0x20
  TimeRawH timerawh;             // 0x24
  TimeRawL timerawl;             // 0x28
  DbgPause dbgpause;             // 0x2c
  Pause pause;                   // 0x30
  Intr intr;                     // 0x34
  Inte inte;                     // 0x38
  Intf intf;                     // 0x3c
  Ints ints;                     // 0x40
};

inline Timer<mmio::Rp2040AtomicOps>& timer() noexcept {
  return addr::mmio_at<Timer<mmio::Rp2040AtomicOps>, addr::kTimer>();
}

using HwTimer = Timer<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwTimer>);
static_assert(sizeof(HwTimer) == 0x0044);
static_assert(offsetof(HwTimer, timehw) == 0x0000);
static_assert(offsetof(HwTimer, timelw) == 0x0004);
static_assert(offsetof(HwTimer, timehr) == 0x0008);
static_assert(offsetof(HwTimer, timelr) == 0x000c);
static_assert(offsetof(HwTimer, alarm) == 0x0010);
static_assert(offsetof(HwTimer, armed) == 0x0020);
static_assert(offsetof(HwTimer, timerawh) == 0x0024);
static_assert(offsetof(HwTimer, timerawl) == 0x0028);
static_assert(offsetof(HwTimer, dbgpause) == 0x002c);
static_assert(offsetof(HwTimer, pause) == 0x0030);
static_assert(offsetof(HwTimer, intr) == 0x0034);
static_assert(offsetof(HwTimer, inte) == 0x0038);
static_assert(offsetof(HwTimer, intf) == 0x003c);
static_assert(offsetof(HwTimer, ints) == 0x0040);

}  // namespace rp2040::regs

#endif
