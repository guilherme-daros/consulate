#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>
#include <vector>

#include "consulate/async/Async.hpp"
#include "consulate/async/TimerQueue.hpp"

using namespace consulate;
using namespace std::chrono_literals;

namespace {

// Fake clock + single alarm. Time only moves when a test moves it.
struct FakeAlarm {
  std::uint64_t now = 0;
  std::optional<std::uint64_t> armed;
  int arms = 0;
  int disarms = 0;

  [[nodiscard]] std::uint64_t now_us() const noexcept { return now; }
  void arm(std::uint64_t target_us) noexcept {
    armed = target_us;
    ++arms;
  }
  void disarm() noexcept {
    armed.reset();
    ++disarms;
  }
};

static_assert(async::AlarmHw<FakeAlarm>);

enum class Pools { Timer };

using Rt = async::Runtime<4, 256, Pools::Timer>;
using Task = Rt::Task;
using Exec = Rt::Executor;
using Queue = async::TimerQueue<FakeAlarm>;

// Moves time to `target`, taking the alarm interrupt (and letting woken tasks run) at every armed deadline passed on
// the way - like hardware would.
void advance_to(FakeAlarm& hw, Queue& queue, Exec& exec, std::uint64_t target) {
  while (hw.armed && *hw.armed <= target) {
    hw.now = std::max(hw.now, *hw.armed);
    queue.on_alarm();
    (void)exec.poll_once();
  }
  hw.now = std::max(hw.now, target);
}

Task sleep_then_flag(Queue& q, std::chrono::microseconds d, bool& done) {
  co_await q.sleep_for(d);
  done = true;
}

Task sleep_until_then_flag(Queue& q, std::uint64_t deadline, bool& done) {
  co_await q.sleep_until(deadline);
  done = true;
}

Task sleep_then_log(Queue& q, std::chrono::microseconds d, std::vector<int>& log, int id) {
  co_await q.sleep_for(d);
  log.push_back(id);
}

Task sleep_until_then_log(Queue& q, std::uint64_t deadline, std::vector<int>& log, int id) {
  co_await q.sleep_until(deadline);
  log.push_back(id);
}

Task fixed_rate_ticker(Queue& q, std::uint64_t period, int ticks, std::vector<std::uint64_t>& woke_at) {
  auto next = q.now_us();
  for (int i = 0; i < ticks; ++i) {
    next += period;
    co_await q.sleep_until(next);
    woke_at.push_back(q.now_us());
  }
}

Task relative_ticker(Queue& q, std::chrono::microseconds period, int ticks, std::vector<std::uint64_t>& woke_at) {
  for (int i = 0; i < ticks; ++i) {
    co_await q.sleep_for(period);
    woke_at.push_back(q.now_us());
  }
}

Task count_runs_between_sleeps(Queue& q, int& runs) {
  for (int i = 0; i < 3; ++i) {
    ++runs;
    co_await q.sleep_for(10ms);
  }
}

}  // namespace

TEST(CoreTimerQueueTest, SleepForResumesAtTheDeadlineAndNotBefore) {
  FakeAlarm hw;
  Queue queue{hw};
  Exec exec;
  bool done = false;

  ASSERT_TRUE(exec.spawn(sleep_then_flag(queue, 1ms, done)));
  EXPECT_EQ(exec.poll_once(), 1u);
  EXPECT_FALSE(done);
  EXPECT_EQ(hw.armed, std::optional<std::uint64_t>{1000u});
  EXPECT_EQ(queue.sleepers(), 1u);

  advance_to(hw, queue, exec, 999u);
  EXPECT_FALSE(done);
  EXPECT_EQ(exec.ready_tasks(), 0u);

  advance_to(hw, queue, exec, 1000u);
  EXPECT_TRUE(done);
  EXPECT_EQ(exec.active_tasks(), 0u);
  EXPECT_EQ(queue.sleepers(), 0u);
}

TEST(CoreTimerQueueTest, SleepForConvertsChronoUnits) {
  FakeAlarm hw;
  hw.now = 100u;
  Queue queue{hw};
  Exec exec;
  bool done = false;

  ASSERT_TRUE(exec.spawn(sleep_then_flag(queue, std::chrono::duration_cast<std::chrono::microseconds>(2s), done)));
  (void)exec.poll_once();
  EXPECT_EQ(hw.armed, std::optional<std::uint64_t>{2'000'100u});
}

TEST(CoreTimerQueueTest, ADeadlineThatHasAlreadyPassedNeitherSuspendsNorArms) {
  FakeAlarm hw;
  hw.now = 5000u;
  Queue queue{hw};
  Exec exec;
  bool past = false;
  bool now_exactly = false;
  bool zero = false;
  bool negative = false;

  ASSERT_TRUE(exec.spawn(sleep_until_then_flag(queue, 4000u, past)));
  ASSERT_TRUE(exec.spawn(sleep_until_then_flag(queue, 5000u, now_exactly)));
  ASSERT_TRUE(exec.spawn(sleep_then_flag(queue, 0us, zero)));
  ASSERT_TRUE(exec.spawn(sleep_then_flag(queue, -5ms, negative)));
  EXPECT_EQ(exec.poll_once(), 4u);

  EXPECT_TRUE(past);
  EXPECT_TRUE(now_exactly);
  EXPECT_TRUE(zero);
  EXPECT_TRUE(negative);
  EXPECT_EQ(hw.arms, 0);
  EXPECT_EQ(exec.active_tasks(), 0u);
}

TEST(CoreTimerQueueTest, SleepersWakeInDeadlineOrderAndTheAlarmFollowsTheEarliest) {
  FakeAlarm hw;
  Queue queue{hw};
  Exec exec;
  std::vector<int> log;

  ASSERT_TRUE(exec.spawn(sleep_then_log(queue, 3ms, log, 1)));
  ASSERT_TRUE(exec.spawn(sleep_then_log(queue, 1ms, log, 2)));
  ASSERT_TRUE(exec.spawn(sleep_then_log(queue, 2ms, log, 3)));
  EXPECT_EQ(exec.poll_once(), 3u);
  EXPECT_EQ(queue.sleepers(), 3u);
  EXPECT_EQ(hw.armed, std::optional<std::uint64_t>{1000u}) << "a later, earlier-deadline sleeper must re-arm";

  advance_to(hw, queue, exec, 1000u);
  EXPECT_EQ(log, (std::vector<int>{2}));
  EXPECT_EQ(hw.armed, std::optional<std::uint64_t>{2000u});

  advance_to(hw, queue, exec, 3000u);
  EXPECT_EQ(log, (std::vector<int>{2, 3, 1}));
  EXPECT_FALSE(hw.armed.has_value()) << "the alarm is disarmed once nobody sleeps";
  EXPECT_EQ(queue.sleepers(), 0u);
}

TEST(CoreTimerQueueTest, EqualDeadlinesWakeInArrivalOrder) {
  FakeAlarm hw;
  Queue queue{hw};
  Exec exec;
  std::vector<int> log;

  for (int id = 1; id <= 3; ++id) {
    ASSERT_TRUE(exec.spawn(sleep_until_then_log(queue, 500u, log, id)));
  }
  (void)exec.poll_once();
  advance_to(hw, queue, exec, 500u);
  EXPECT_EQ(log, (std::vector<int>{1, 2, 3}));
}

TEST(CoreTimerQueueTest, OneAlarmWakesEverySleeperWhoseDeadlineHasPassed) {
  FakeAlarm hw;
  Queue queue{hw};
  Exec exec;
  std::vector<int> log;

  ASSERT_TRUE(exec.spawn(sleep_until_then_log(queue, 100u, log, 1)));
  ASSERT_TRUE(exec.spawn(sleep_until_then_log(queue, 200u, log, 2)));
  ASSERT_TRUE(exec.spawn(sleep_until_then_log(queue, 900u, log, 3)));
  (void)exec.poll_once();

  // The interrupt was serviced late: time is already past two deadlines when on_alarm() runs.
  hw.now = 250u;
  queue.on_alarm();
  (void)exec.poll_once();
  EXPECT_EQ(log, (std::vector<int>{1, 2}));
  EXPECT_EQ(hw.armed, std::optional<std::uint64_t>{900u});
}

TEST(CoreTimerQueueTest, AnEarlyAlarmRearmsWithoutWakingAnyone) {
  FakeAlarm hw;
  Queue queue{hw};
  Exec exec;
  bool done = false;

  ASSERT_TRUE(exec.spawn(sleep_then_flag(queue, 1ms, done)));
  (void)exec.poll_once();

  hw.now = 500u;  // e.g. the hardware alarm was clamped to its maximum horizon
  queue.on_alarm();
  (void)exec.poll_once();
  EXPECT_FALSE(done);
  EXPECT_EQ(queue.sleepers(), 1u);
  EXPECT_EQ(hw.armed, std::optional<std::uint64_t>{1000u});
}

TEST(CoreTimerQueueTest, DestroyingTheOnlySleeperDisarmsTheAlarm) {
  FakeAlarm hw;
  Queue queue{hw};
  bool done = false;
  {
    Exec exec;
    ASSERT_TRUE(exec.spawn(sleep_then_flag(queue, 1ms, done)));
    (void)exec.poll_once();
    EXPECT_EQ(queue.sleepers(), 1u);
  }

  EXPECT_EQ(queue.sleepers(), 0u);
  EXPECT_FALSE(hw.armed.has_value());
  queue.on_alarm();  // A stale interrupt must not touch the dead task.
  EXPECT_FALSE(done);
  EXPECT_EQ(Rt::Pool::active_slots(), 0u);
}

TEST(CoreTimerQueueTest, DestroyingTheEarliestSleeperRearmsForTheNext) {
  FakeAlarm hw;
  Queue queue{hw};
  Exec late_exec;
  bool late_done = false;
  bool early_done = false;

  ASSERT_TRUE(late_exec.spawn(sleep_then_flag(queue, 5ms, late_done)));
  (void)late_exec.poll_once();
  {
    Exec early_exec;
    ASSERT_TRUE(early_exec.spawn(sleep_then_flag(queue, 1ms, early_done)));
    (void)early_exec.poll_once();
    EXPECT_EQ(hw.armed, std::optional<std::uint64_t>{1000u});
  }

  EXPECT_EQ(queue.sleepers(), 1u);
  EXPECT_EQ(hw.armed, std::optional<std::uint64_t>{5000u});
  advance_to(hw, queue, late_exec, 5000u);
  EXPECT_TRUE(late_done);
  EXPECT_FALSE(early_done);
}

TEST(CoreTimerQueueTest, DeadlinesBeyond32BitsWork) {
  constexpr auto kBase = std::uint64_t{0xffff'ff00u};  // 256 us before the low 32 bits of the clock wrap
  FakeAlarm hw;
  hw.now = kBase;
  Queue queue{hw};
  Exec exec;
  bool done = false;

  ASSERT_TRUE(exec.spawn(sleep_then_flag(queue, 1ms, done)));
  (void)exec.poll_once();
  EXPECT_EQ(hw.armed, std::optional<std::uint64_t>{kBase + 1000u});
  EXPECT_GT(*hw.armed, std::uint64_t{0xffff'ffffu});

  advance_to(hw, queue, exec, kBase + 999u);
  EXPECT_FALSE(done);
  advance_to(hw, queue, exec, kBase + 1000u);
  EXPECT_TRUE(done);
}

TEST(CoreTimerQueueTest, SleepUntilKeepsAFixedRateWhileSleepForDriftsByTheWakeLatency) {
  {
    FakeAlarm hw;
    Queue queue{hw};
    Exec exec;
    std::vector<std::uint64_t> woke_at;
    ASSERT_TRUE(exec.spawn(fixed_rate_ticker(queue, 1000u, 3, woke_at)));
    (void)exec.poll_once();

    for (int tick = 1; tick <= 3; ++tick) {
      ASSERT_TRUE(hw.armed.has_value());
      EXPECT_EQ(*hw.armed, std::uint64_t{1000u} * static_cast<std::uint64_t>(tick)) << "deadline must not slip";
      hw.now = *hw.armed + 300u;  // every interrupt is serviced 300 us late
      queue.on_alarm();
      (void)exec.poll_once();
    }
    EXPECT_EQ(woke_at, (std::vector<std::uint64_t>{1300u, 2300u, 3300u}));
  }
  {
    FakeAlarm hw;
    Queue queue{hw};
    Exec exec;
    std::vector<std::uint64_t> woke_at;
    ASSERT_TRUE(exec.spawn(relative_ticker(queue, 1000us, 3, woke_at)));
    (void)exec.poll_once();

    for (int tick = 1; tick <= 3; ++tick) {
      ASSERT_TRUE(hw.armed.has_value());
      hw.now = *hw.armed + 300u;
      queue.on_alarm();
      (void)exec.poll_once();
    }
    EXPECT_EQ(woke_at, (std::vector<std::uint64_t>{1300u, 2600u, 3900u}));
  }
}

TEST(CoreTimerQueueTest, ExecutorSleepsBetweenWakeupsAndOnlyRunsTheTaskWhenItsTimerFires) {
  FakeAlarm hw;
  Queue queue{hw};
  Exec exec;
  int runs = 0;
  int idle_calls = 0;

  ASSERT_TRUE(exec.spawn(count_runs_between_sleeps(queue, runs)));
  exec.run_until_complete([&] {
    ++idle_calls;
    ASSERT_TRUE(hw.armed.has_value()) << "going idle with nothing armed would sleep forever";
    hw.now = *hw.armed;  // The WFI ends with the alarm interrupt.
    queue.on_alarm();
  });

  EXPECT_EQ(runs, 3);
  EXPECT_EQ(idle_calls, 3);
  EXPECT_EQ(hw.now, 30'000u);
  EXPECT_EQ(exec.active_tasks(), 0u);
}
