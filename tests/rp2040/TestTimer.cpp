#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>

#include "mmio/AtomicOps.hpp"
#include "mmio/Register.hpp"
#include "rp2040/hal/Timer.hpp"

namespace {

using namespace std::chrono_literals;
using SimOps = mmio::SimulatedRp2040AtomicOps;
using SimTimerRegs = rp2040::regs::Timer<SimOps>;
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
  static_assert(CanClearFlags<SimTimerRegs::Armed, SimTimerRegs::Armed::Alarm2>);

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
  EXPECT_TRUE(regs.pause.read<SimTimerRegs::Pause::Enable>());
  timer.set_debug_pause(/*core0=*/true, /*core1=*/false);
  EXPECT_TRUE(regs.dbgpause.read<SimTimerRegs::DbgPause::Dbg0>());
  EXPECT_FALSE(regs.dbgpause.read<SimTimerRegs::DbgPause::Dbg1>());
}
