#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>

#include "consulate/async/TimerQueue.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Register.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/TimerAlarm.hpp"

namespace {

using namespace std::chrono_literals;
using SimOps = mmio::SimulatedRp2040AtomicOps;
using SimTimerRegs = rp2040::regs::svd::Timer<SimOps>;
using SimTimer = rp2040::hal::Timer<SimOps>;

void set_sim_time(SimTimerRegs& regs, std::uint64_t us) {
  mmio::simulate_hw_state(regs.timerawh, static_cast<std::uint32_t>(us >> 32u));
  mmio::simulate_hw_state(regs.timerawl, static_cast<std::uint32_t>(us));
}

template <typename RegT>
concept CanRawRead = requires(const RegT& r) { r.read(); };

template <typename RegT>
concept CanRawWrite = requires(RegT& r) { r.write_raw(0u); };

template <typename RegT, typename FieldT>
concept CanClearFlags = requires(RegT& r) { r.template clear_flags<FieldT>(); };

}  // namespace

TEST(Rp2040TimerTest, Rw1cAccessPolicyMatchesTimerIntrAndArmed) {
  static_assert(CanRawRead<SimTimerRegs::Intr>);
  static_assert(!CanRawWrite<SimTimerRegs::Intr>);
  static_assert(CanClearFlags<SimTimerRegs::Intr, SimTimerRegs::Intr::Alarm0>);

  static_assert(CanRawRead<SimTimerRegs::Armed>);
  static_assert(!CanRawWrite<SimTimerRegs::Armed>);
  static_assert(CanClearFlags<SimTimerRegs::Armed, mmio::FlagField<SimTimerRegs::Armed, 2>>);

  SUCCEED();
}

TEST(Rp2040TimerTest, Reads64BitTimestampAndChronoDuration) {
  SimTimerRegs regs{};
  SimTimer timer(regs);

  constexpr std::uint64_t kTimestamp = (std::uint64_t{0x00000005u} << 32u) | 0x12345678u;
  set_sim_time(regs, kTimestamp);

  EXPECT_EQ(timer.now_us_32(), 0x12345678u);
  EXPECT_EQ(timer.now_us(), kTimestamp);
  EXPECT_EQ(timer.now(), std::chrono::microseconds{kTimestamp});
  EXPECT_TRUE(timer.has_elapsed(kTimestamp));
  EXPECT_FALSE(timer.has_elapsed(kTimestamp + 1u));
}

TEST(Rp2040TimerTest, BusyWaitShortDurationHandles32BitWraparound) {
  SimTimerRegs regs{};
  SimTimer timer(regs);

  std::uint64_t current_us = 0x00000000fffffe00ull;
  set_sim_time(regs, current_us);

  unsigned steps = 0;
  timer.busy_wait(500us, [&] {
    current_us += 100u;
    set_sim_time(regs, current_us);
    ++steps;
  });

  EXPECT_EQ(steps, 5u);
  EXPECT_EQ(timer.now_us(), 0x00000000fffffe00ull + 500u);
}

TEST(Rp2040TimerTest, BusyWaitLong64BitDuration) {
  SimTimerRegs regs{};
  SimTimer timer(regs);

  std::uint64_t current_us = 1'000u;
  set_sim_time(regs, current_us);

  constexpr std::uint64_t kLongDelayUs = 3'000'000'000ull;
  unsigned steps = 0;
  timer.busy_wait_us(kLongDelayUs, [&] {
    current_us += 1'000'000'000ull;
    set_sim_time(regs, current_us);
    ++steps;
  });

  EXPECT_EQ(steps, 3u);
  EXPECT_GE(timer.now_us(), 1'000u + kLongDelayUs);
}

TEST(Rp2040TimerTest, AlarmsIrqsAndPauseControls) {
  SimTimerRegs regs{};
  SimTimer timer(regs);

  set_sim_time(regs, 10'000u);
  timer.arm_alarm_in<2>(250us);
  EXPECT_EQ(regs.alarm[2].read(), 10'250u);

  mmio::simulate_hw_state(regs.armed, 1u << 2);
  EXPECT_TRUE(timer.is_alarm_armed<2>());
  EXPECT_FALSE(timer.is_alarm_armed<0>());

  timer.disarm_alarm<2>();
  EXPECT_EQ(regs.armed.read(), 1u << 2);

  timer.enable_alarm_irq<1>();
  EXPECT_EQ(regs.inte.read(), 1u << 1);
  timer.disable_alarm_irq<1>();
  EXPECT_EQ(regs.inte.read(), 0u);

  mmio::simulate_hw_state(regs.ints, 1u << 3);
  EXPECT_TRUE(timer.is_alarm_irq_pending<3>());
  timer.clear_alarm_irq<3>();
  EXPECT_EQ(regs.intr.read(), 1u << 3);

  timer.set_paused(true);
  EXPECT_TRUE(regs.pause.read<SimTimerRegs::Pause::Value>());
  timer.set_debug_pause(/*core0=*/true, /*core1=*/false);
  EXPECT_TRUE(regs.dbgpause.read<SimTimerRegs::Dbgpause::Dbg0>());
  EXPECT_FALSE(regs.dbgpause.read<SimTimerRegs::Dbgpause::Dbg1>());
}

// ----- TimerAlarm: hardware policy for consulate::async::TimerQueue -----

namespace {
using SimAlarm0 = rp2040::hal::TimerAlarm<0, SimOps>;
using SimAlarm2 = rp2040::hal::TimerAlarm<2, SimOps>;

static_assert(consulate::async::AlarmHw<SimAlarm0>);
static_assert(SimAlarm0::irq() == rp2040::hal::Irq::Timer0);
static_assert(SimAlarm2::irq() == rp2040::hal::Irq::Timer2);
}  // namespace

TEST(Rp2040TimerAlarmTest, ArmProgramsTheLowWordOfTheTargetWithoutForcingWhenItIsAhead) {
  SimTimerRegs regs{};
  SimTimer timer(regs);
  SimAlarm2 alarm(timer);

  set_sim_time(regs, 10'000u);
  alarm.arm(10'250u);
  EXPECT_EQ(regs.alarm[2].read(), 10'250u);
  EXPECT_EQ(regs.intf.read(), 0u);
  EXPECT_EQ(alarm.now_us(), 10'000u);
}

TEST(Rp2040TimerAlarmTest, ATargetBehindTheCounterForcesTheInterruptInsteadOfWaitingForTheWrap) {
  SimTimerRegs regs{};
  SimTimer timer(regs);
  SimAlarm0 alarm(timer);

  set_sim_time(regs, 10'000u);
  alarm.arm(9'000u);
  EXPECT_EQ(regs.intf.read(), 1u << 0);

  alarm.acknowledge();
  EXPECT_EQ(regs.intf.read(), 0u);
  EXPECT_EQ(regs.intr.read(), 1u << 0);

  alarm.arm(10'000u);  // exactly "now": the counter has moved on by the time it could match
  EXPECT_EQ(regs.intf.read(), 1u << 0);
}

TEST(Rp2040TimerAlarmTest, ADistantTargetIsClampedToTheSignedCompareHorizon) {
  SimTimerRegs regs{};
  SimTimer timer(regs);
  SimAlarm0 alarm(timer);

  set_sim_time(regs, 0x1'0000'0100u);
  alarm.arm(0x1'0000'0100u + 10'000'000'000ull);
  EXPECT_EQ(regs.alarm[0].read(), 0x100u + 0x7fff'ffffu);
  EXPECT_EQ(regs.intf.read(), 0u);
}

TEST(Rp2040TimerAlarmTest, TheTargetIsComputedAcrossTheLow32BitWrap) {
  SimTimerRegs regs{};
  SimTimer timer(regs);
  SimAlarm0 alarm(timer);

  constexpr auto kNow = std::uint64_t{0xffff'ff00u};
  set_sim_time(regs, kNow);
  alarm.arm(kNow + 1000u);  // crosses 2^32: the compare register holds the wrapped low word
  EXPECT_EQ(regs.alarm[0].read(), 744u);
  EXPECT_EQ(regs.intf.read(), 0u) << "the wrapped target is still ahead of the counter";
}

TEST(Rp2040TimerAlarmTest, DisarmReleasesAForcedInterrupt) {
  SimTimerRegs regs{};
  SimTimer timer(regs);
  SimAlarm0 alarm(timer);

  set_sim_time(regs, 10'000u);
  alarm.arm(1u);
  ASSERT_EQ(regs.intf.read(), 1u << 0);
  alarm.disarm();
  EXPECT_EQ(regs.intf.read(), 0u);
  EXPECT_EQ(regs.armed.read(), 1u << 0);
}

TEST(Rp2040TimerAlarmTest, EnableUnmasksOnlyItsOwnAlarm) {
  SimTimerRegs regs{};
  SimTimer timer(regs);
  SimAlarm2 alarm(timer);

  alarm.enable();
  EXPECT_EQ(regs.inte.read(), 1u << 2);
}
