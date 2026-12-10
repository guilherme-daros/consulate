#ifndef CONSULATE_RP2040_REGS_SVD_TIMER_HPP
#define CONSULATE_RP2040_REGS_SVD_TIMER_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: TIMER (Controls time and alarms time is a 64 bit value indicating the time in usec since power-on timeh is the top 32 bits of time & timel is the bottom 32 bits to change time write to timelw before timehw to read time read from timelr before timehr An alarm is set by setting alarm_enable and writing to the corresponding alarm register When an alarm is pending, the corresponding alarm_running signal will be high An alarm can be cancelled before it has finished by clearing the alarm_enable When an alarm fires, the corresponding alarm_irq is set and alarm_running is cleared To clear the interrupt write a 1 to the corresponding alarm_irq)

namespace rp2040::regs::svd {

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Timer {
  struct Timehw : mmio::Register<Timehw, mmio::access::WO, AtomicOps> {
    using TimehwField = mmio::Field<Timehw, 0, 32>;
  };
  struct Timelw : mmio::Register<Timelw, mmio::access::WO, AtomicOps> {
    using TimelwField = mmio::Field<Timelw, 0, 32>;
  };
  struct Timehr : mmio::Register<Timehr, mmio::access::RO, AtomicOps> {
    using TimehrField = mmio::Field<Timehr, 0, 32>;
  };
  struct Timelr : mmio::Register<Timelr, mmio::access::RO, AtomicOps> {
    using TimelrField = mmio::Field<Timelr, 0, 32>;
  };
  struct Alarm0 : mmio::Register<Alarm0, mmio::access::RW, AtomicOps> {
    using Alarm0Field = mmio::Field<Alarm0, 0, 32>;
  };
  struct Alarm1 : mmio::Register<Alarm1, mmio::access::RW, AtomicOps> {
    using Alarm1Field = mmio::Field<Alarm1, 0, 32>;
  };
  struct Alarm2 : mmio::Register<Alarm2, mmio::access::RW, AtomicOps> {
    using Alarm2Field = mmio::Field<Alarm2, 0, 32>;
  };
  struct Alarm3 : mmio::Register<Alarm3, mmio::access::RW, AtomicOps> {
    using Alarm3Field = mmio::Field<Alarm3, 0, 32>;
  };
  struct Armed : mmio::Register<Armed, mmio::access::RW1C, AtomicOps> {
    using ArmedField = mmio::Field<Armed, 0, 4>;
  };
  struct Timerawh : mmio::Register<Timerawh, mmio::access::RO, AtomicOps> {
    using TimerawhField = mmio::Field<Timerawh, 0, 32>;
  };
  struct Timerawl : mmio::Register<Timerawl, mmio::access::RO, AtomicOps> {
    using TimerawlField = mmio::Field<Timerawl, 0, 32>;
  };
  struct Dbgpause : mmio::Register<Dbgpause, mmio::access::RW, AtomicOps> {
    using Dbg0 = mmio::FlagField<Dbgpause, 1>;
    using Dbg1 = mmio::FlagField<Dbgpause, 2>;
  };
  struct Pause : mmio::Register<Pause, mmio::access::RW, AtomicOps> {
    using PauseField = mmio::FlagField<Pause, 0>;
  };
  struct Intr : mmio::Register<Intr, mmio::access::RW1C, AtomicOps> {
    using Alarm0 = mmio::FlagField<Intr, 0>;
    using Alarm1 = mmio::FlagField<Intr, 1>;
    using Alarm2 = mmio::FlagField<Intr, 2>;
    using Alarm3 = mmio::FlagField<Intr, 3>;
  };
  struct Inte : mmio::Register<Inte, mmio::access::RW, AtomicOps> {
    using Alarm0 = mmio::FlagField<Inte, 0>;
    using Alarm1 = mmio::FlagField<Inte, 1>;
    using Alarm2 = mmio::FlagField<Inte, 2>;
    using Alarm3 = mmio::FlagField<Inte, 3>;
  };
  struct Intf : mmio::Register<Intf, mmio::access::RW, AtomicOps> {
    using Alarm0 = mmio::FlagField<Intf, 0>;
    using Alarm1 = mmio::FlagField<Intf, 1>;
    using Alarm2 = mmio::FlagField<Intf, 2>;
    using Alarm3 = mmio::FlagField<Intf, 3>;
  };
  struct Ints : mmio::Register<Ints, mmio::access::RO, AtomicOps> {
    using Alarm0 = mmio::FlagField<Ints, 0>;
    using Alarm1 = mmio::FlagField<Ints, 1>;
    using Alarm2 = mmio::FlagField<Ints, 2>;
    using Alarm3 = mmio::FlagField<Ints, 3>;
  };

  Timehw timehw;  // 0x0000
  Timelw timelw;  // 0x0004
  Timehr timehr;  // 0x0008
  Timelr timelr;  // 0x000c
  Alarm0 alarm0;  // 0x0010
  Alarm1 alarm1;  // 0x0014
  Alarm2 alarm2;  // 0x0018
  Alarm3 alarm3;  // 0x001c
  Armed armed;  // 0x0020
  Timerawh timerawh;  // 0x0024
  Timerawl timerawl;  // 0x0028
  Dbgpause dbgpause;  // 0x002c
  Pause pause;  // 0x0030
  Intr intr;  // 0x0034
  Inte inte;  // 0x0038
  Intf intf;  // 0x003c
  Ints ints;  // 0x0040
};

inline constexpr std::uintptr_t kTimerBase = 0x40054000u;
inline Timer<mmio::Rp2040AtomicOps>& timer() noexcept {
  return addr::mmio_at<Timer<mmio::Rp2040AtomicOps>, kTimerBase>();
}

using HwTimer = Timer<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwTimer>);
static_assert(sizeof(HwTimer) == 0x0044);
static_assert(offsetof(HwTimer, timehw) == 0x0000);
static_assert(offsetof(HwTimer, timelw) == 0x0004);
static_assert(offsetof(HwTimer, timehr) == 0x0008);
static_assert(offsetof(HwTimer, timelr) == 0x000c);
static_assert(offsetof(HwTimer, alarm0) == 0x0010);
static_assert(offsetof(HwTimer, alarm1) == 0x0014);
static_assert(offsetof(HwTimer, alarm2) == 0x0018);
static_assert(offsetof(HwTimer, alarm3) == 0x001c);
static_assert(offsetof(HwTimer, armed) == 0x0020);
static_assert(offsetof(HwTimer, timerawh) == 0x0024);
static_assert(offsetof(HwTimer, timerawl) == 0x0028);
static_assert(offsetof(HwTimer, dbgpause) == 0x002c);
static_assert(offsetof(HwTimer, pause) == 0x0030);
static_assert(offsetof(HwTimer, intr) == 0x0034);
static_assert(offsetof(HwTimer, inte) == 0x0038);
static_assert(offsetof(HwTimer, intf) == 0x003c);
static_assert(offsetof(HwTimer, ints) == 0x0040);

}  // namespace rp2040::regs::svd

#endif
