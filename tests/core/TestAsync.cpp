#include <gtest/gtest.h>

#include <coroutine>
#include <cstdint>
#include <type_traits>
#include <vector>

#include "consulate/async/Async.hpp"
#include "support/ExpectTrap.hpp"

using namespace consulate;

namespace {

using TestTask = async::StaticTask<192, 4>;

TestTask producer_coro(async::Signal& sig, std::vector<int>& log, int count) {
  for (int i = 1; i <= count; ++i) {
    log.push_back(i * 10);
    sig.notify();
    co_await async::yield();
  }
}

TestTask consumer_coro(async::Signal& sig, std::vector<int>& log, int count) {
  for (int i = 1; i <= count; ++i) {
    while (!sig.consume()) {
      co_await async::yield();
    }
    log.push_back(i * 10 + 1);
  }
}

// --- Waker-driven tests use their own pools so they never interact with the legacy ones above. ---

enum class Pools { Main, Other };

using Rt = async::Runtime<4, 256, Pools::Main>;
using Task = Rt::Task;
using Exec = Rt::Executor;

// Parks the task without registering anywhere: only an explicit Waker can resume it.
struct Park {
  [[nodiscard]] bool await_ready() const noexcept { return false; }
  void await_suspend(std::coroutine_handle<void>) const noexcept {}
  void await_resume() const noexcept {}
};

Task wait_once(async::Signal& sig, int& resumed) {
  co_await sig;
  ++resumed;
}

Task wait_forever(async::Signal& sig, int& wakeups, int& runs) {
  while (true) {
    ++runs;
    co_await sig;
    ++wakeups;
  }
}

Task ordered_waiter(async::Signal& sig, std::vector<int>& log, int id) {
  co_await sig;
  log.push_back(id);
}

Task park_and_publish_waker(async::Waker& out, int& resumed) {
  out = co_await async::current_waker();
  co_await Park{};
  ++resumed;
}

Task wake_self_then_finish() {
  const auto self = co_await async::current_waker();
  self.wake();  // Queued while running...
  co_return;    // ...and finishes: the frame must not stay linked in the run queue.
}

Task yield_n_times(int times, int& runs) {
  for (int i = 0; i < times; ++i) {
    ++runs;
    co_await async::yield();
  }
}

}  // namespace

static_assert(std::is_same_v<async::StaticTask<192, 4>::Pool, async::StaticTask<192, 4, 0>::Pool>,
              "default PoolId must keep existing code on the same pool");
static_assert(!std::is_same_v<async::StaticTask<64, 2, 1>::Pool, async::StaticTask<64, 2, 2>::Pool>);
static_assert(!std::is_same_v<async::Runtime<4, 128, Pools::Main>::Pool, async::Runtime<4, 128, Pools::Other>::Pool>);
static_assert(std::is_same_v<Rt::Executor::Task, Rt::Task>);
static_assert(std::is_same_v<Rt::Pool, Rt::Task::Pool>);
static_assert(sizeof(async::Waker) == sizeof(void*));

namespace {
constinit async::Signal g_static_signal;  // Must stay constant-initializable: demos keep signals at namespace scope.
}

// ----- Legacy behaviour (yield + polling Signal) -----

TEST(CoreAsyncTest, ZeroHeapCoroutinesInterleaveAndReclaimStaticSlots) {
  EXPECT_EQ(TestTask::Pool::active_slots(), 0u);

  async::Signal sig;
  std::vector<int> log;
  async::Executor<4, 192> exec;

  ASSERT_TRUE(exec.spawn(producer_coro(sig, log, 3)));
  ASSERT_TRUE(exec.spawn(consumer_coro(sig, log, 3)));
  EXPECT_EQ(TestTask::Pool::active_slots(), 2u);

  unsigned idle_ticks = 0;
  exec.run_until_complete([&] {
    ++idle_ticks;
  });

  EXPECT_EQ(exec.active_tasks(), 0u);
  EXPECT_EQ(TestTask::Pool::active_slots(), 0u);
  EXPECT_EQ(idle_ticks, 0u) << "yield() keeps a task ready, so the executor never goes idle";

  const std::vector<int> expected{10, 11, 20, 21, 30, 31};
  EXPECT_EQ(log, expected);
}

TEST(CoreAsyncTest, PoolExhaustionFailsGracefullyWithoutHeapOrExceptions) {
  using TinyTask = async::StaticTask<192, 2>;
  auto sleeper = []() -> TinyTask {
    co_await async::yield();
  };

  auto t1 = sleeper();
  auto t2 = sleeper();
  auto t3 = sleeper();  // Exceeds MaxSlots = 2

  EXPECT_TRUE(t1.valid());
  EXPECT_TRUE(t2.valid());
  EXPECT_FALSE(t3.valid());
  EXPECT_EQ(TinyTask::Pool::active_slots(), 2u);

  t1.destroy();
  EXPECT_EQ(TinyTask::Pool::active_slots(), 1u);

  auto t4 = sleeper();
  EXPECT_TRUE(t4.valid());
  EXPECT_EQ(TinyTask::Pool::active_slots(), 2u);
}

// ----- Pool identity -----

TEST(CoreAsyncTest, PoolsWithDifferentIdsDoNotShareSlots) {
  using A = async::StaticTask<192, 2, Pools::Main>;
  using B = async::StaticTask<192, 2, Pools::Other>;
  auto make_a = []() -> A {
    co_await async::yield();
  };
  auto make_b = []() -> B {
    co_await async::yield();
  };

  auto a1 = make_a();
  auto a2 = make_a();
  EXPECT_EQ(A::Pool::active_slots(), 2u);
  EXPECT_EQ(B::Pool::active_slots(), 0u);

  auto b1 = make_b();  // Would be invalid if the two pools were shared.
  EXPECT_TRUE(b1.valid());
  EXPECT_EQ(A::Pool::active_slots(), 2u);
  EXPECT_EQ(B::Pool::active_slots(), 1u);
}

// ----- Waker-driven executor -----

TEST(CoreAsyncTest, AwaitingASignalSuspendsUntilNotified) {
  async::Signal sig;
  int resumed = 0;
  Exec exec;

  ASSERT_TRUE(exec.spawn(wait_once(sig, resumed)));
  EXPECT_EQ(exec.ready_tasks(), 1u) << "spawn() marks the task ready";
  EXPECT_EQ(exec.poll_once(), 1u);
  EXPECT_EQ(resumed, 0);
  EXPECT_EQ(exec.ready_tasks(), 0u) << "a task waiting on a signal is not ready";

  sig.notify();
  EXPECT_EQ(exec.ready_tasks(), 1u);
  EXPECT_EQ(exec.poll_once(), 1u);
  EXPECT_EQ(resumed, 1);
  EXPECT_EQ(exec.active_tasks(), 0u);
  EXPECT_EQ(Rt::Pool::active_slots(), 0u);
}

TEST(CoreAsyncTest, AwaitingAnAlreadyNotifiedSignalDoesNotSuspend) {
  async::Signal sig;
  int resumed = 0;
  Exec exec;

  sig.notify();
  ASSERT_TRUE(exec.spawn(wait_once(sig, resumed)));
  EXPECT_EQ(exec.poll_once(), 1u);
  EXPECT_EQ(resumed, 1);
  EXPECT_FALSE(sig.is_signaled());
  EXPECT_EQ(exec.active_tasks(), 0u);
}

TEST(CoreAsyncTest, SleepingTasksAreNeverPolled) {
  async::Signal sig;
  int wakeups = 0;
  int runs = 0;
  Exec exec;

  ASSERT_TRUE(exec.spawn(wait_forever(sig, wakeups, runs)));
  EXPECT_EQ(exec.poll_once(), 1u);
  EXPECT_EQ(runs, 1);

  for (int i = 0; i < 5; ++i) {
    EXPECT_EQ(exec.poll_once(), 0u);
  }
  EXPECT_EQ(runs, 1) << "nothing woke the task, so it must not have been resumed";

  sig.notify();
  EXPECT_EQ(exec.poll_once(), 1u);
  EXPECT_EQ(wakeups, 1);
  EXPECT_EQ(runs, 2);
}

TEST(CoreAsyncTest, OnlyTheNotifiedTaskIsPolled) {
  async::Signal a;
  async::Signal b;
  int resumed_a = 0;
  int resumed_b = 0;
  Exec exec;

  ASSERT_TRUE(exec.spawn(wait_once(a, resumed_a)));
  ASSERT_TRUE(exec.spawn(wait_once(b, resumed_b)));
  EXPECT_EQ(exec.poll_once(), 2u);

  b.notify();
  EXPECT_EQ(exec.poll_once(), 1u);
  EXPECT_EQ(resumed_a, 0);
  EXPECT_EQ(resumed_b, 1);
}

TEST(CoreAsyncTest, NotifyHandsTheEventToTheWaiterWithoutLatching) {
  async::Signal sig;
  int resumed = 0;
  Exec exec;

  ASSERT_TRUE(exec.spawn(wait_once(sig, resumed)));
  (void)exec.poll_once();
  sig.notify();
  EXPECT_FALSE(sig.is_signaled()) << "the waiter owns the event; nothing may stay latched";
  EXPECT_FALSE(sig.consume());
}

TEST(CoreAsyncTest, NotifyWithoutAWaiterLatchesASingleEvent) {
  async::Signal sig;
  sig.notify();
  sig.notify();
  EXPECT_TRUE(sig.is_signaled());
  EXPECT_TRUE(sig.consume());
  EXPECT_FALSE(sig.consume());

  sig.notify();
  sig.reset();
  EXPECT_FALSE(sig.consume());
}

TEST(CoreAsyncTest, EachNotifyWakesOneWaiterInArrivalOrder) {
  async::Signal sig;
  std::vector<int> log;
  Exec exec;

  ASSERT_TRUE(exec.spawn(ordered_waiter(sig, log, 1)));
  ASSERT_TRUE(exec.spawn(ordered_waiter(sig, log, 2)));
  ASSERT_TRUE(exec.spawn(ordered_waiter(sig, log, 3)));
  EXPECT_EQ(exec.poll_once(), 3u);

  sig.notify();
  (void)exec.poll_once();
  EXPECT_EQ(log, (std::vector<int>{1}));

  sig.notify();
  sig.notify();
  (void)exec.poll_once();
  EXPECT_EQ(log, (std::vector<int>{1, 2, 3}));
}

TEST(CoreAsyncTest, NotifyingTwiceBeforeThePassQueuesTheTaskOnceAndLatchesTheSecondEvent) {
  async::Signal sig;
  int wakeups = 0;
  int runs = 0;
  Exec exec;

  ASSERT_TRUE(exec.spawn(wait_forever(sig, wakeups, runs)));
  (void)exec.poll_once();

  sig.notify();  // Wakes the only waiter.
  sig.notify();  // No waiter left: latched for the task's *next* wait.
  EXPECT_EQ(exec.ready_tasks(), 1u) << "the task is queued once, not twice";
  EXPECT_EQ(exec.poll_once(), 1u);
  EXPECT_EQ(wakeups, 2) << "the loop re-awaited and consumed the latched event without suspending";
  EXPECT_EQ(runs, 3);
  EXPECT_FALSE(sig.is_signaled());
  EXPECT_EQ(exec.poll_once(), 0u);
}

TEST(CoreAsyncTest, IdleHookRunsOnlyWhenNothingIsReadyAndANotifyFromItIsNotLost) {
  async::Signal sig;
  int resumed = 0;
  Exec exec;
  int idle_calls = 0;

  ASSERT_TRUE(exec.spawn(wait_once(sig, resumed)));
  exec.run_until_complete([&] {
    ++idle_calls;
    EXPECT_EQ(exec.ready_tasks(), 0u) << "sleeping with work pending would lose the wakeup";
    sig.notify();  // Stands in for the interrupt that ends the WFI.
  });

  EXPECT_EQ(idle_calls, 1);
  EXPECT_EQ(resumed, 1);
  EXPECT_EQ(exec.active_tasks(), 0u);
}

TEST(CoreAsyncTest, YieldRequeuesBehindReadyTasksAndKeepsTheExecutorAwake) {
  int runs = 0;
  Exec exec;
  unsigned idle_calls = 0;

  ASSERT_TRUE(exec.spawn(yield_n_times(3, runs)));
  exec.run_until_complete([&] {
    ++idle_calls;
  });

  EXPECT_EQ(runs, 3);
  EXPECT_EQ(idle_calls, 0u);
}

TEST(CoreAsyncTest, AYieldingTaskCannotStarveATaskWokenMeanwhile) {
  async::Signal sig;
  int resumed = 0;
  int runs = 0;
  Exec exec;

  ASSERT_TRUE(exec.spawn(wait_once(sig, resumed)));
  ASSERT_TRUE(exec.spawn(yield_n_times(100, runs)));
  (void)exec.poll_once();

  sig.notify();
  EXPECT_EQ(exec.poll_once(), 2u) << "one pass runs the woken waiter and the yielder once each";
  EXPECT_EQ(resumed, 1);
  EXPECT_EQ(runs, 2);
}

TEST(CoreAsyncTest, WakerResumesAParkedTaskAndIsIdempotentWhileQueued) {
  async::Waker waker;
  int resumed = 0;
  Exec exec;

  ASSERT_TRUE(exec.spawn(park_and_publish_waker(waker, resumed)));
  EXPECT_EQ(exec.poll_once(), 1u);
  ASSERT_TRUE(static_cast<bool>(waker));
  EXPECT_EQ(exec.poll_once(), 0u);

  waker.wake();
  waker.wake();
  EXPECT_EQ(exec.ready_tasks(), 1u);
  EXPECT_EQ(exec.poll_once(), 1u);
  EXPECT_EQ(resumed, 1);
}

TEST(CoreAsyncTest, ATaskThatWakesItselfAndFinishesLeavesNothingQueued) {
  Exec exec;

  ASSERT_TRUE(exec.spawn(wake_self_then_finish()));
  EXPECT_EQ(exec.poll_once(), 1u);
  EXPECT_EQ(exec.active_tasks(), 0u);
  EXPECT_EQ(exec.ready_tasks(), 0u);
  EXPECT_EQ(exec.poll_once(), 0u);
}

TEST(CoreAsyncTest, DestroyingATaskWhileItWaitsUnlinksItFromTheSignal) {
  async::Signal sig;
  int resumed = 0;
  {
    Exec exec;
    ASSERT_TRUE(exec.spawn(wait_once(sig, resumed)));
    (void)exec.poll_once();
  }  // Executor (and the suspended task) destroyed while it was registered as a waiter.

  EXPECT_EQ(Rt::Pool::active_slots(), 0u);
  sig.notify();  // Must not touch the dead task...
  EXPECT_TRUE(sig.is_signaled()) << "...and with no waiter left, the event is latched instead";
  EXPECT_EQ(resumed, 0);
}

TEST(CoreAsyncTest, DestroyingAQueuedTaskUnlinksItFromTheRunQueue) {
  async::Signal sig;
  int resumed = 0;
  async::RunQueue queue;

  {
    auto task = wait_once(sig, resumed);
    ASSERT_TRUE(task.valid());
    task.header()->attach(queue);
    task.header()->wake();
    EXPECT_EQ(queue.size(), 1u);
  }  // ~StaticTask destroys the frame while it is still queued.

  EXPECT_EQ(queue.size(), 0u);
  EXPECT_EQ(queue.pop(), nullptr);
  EXPECT_EQ(Rt::Pool::active_slots(), 0u);
}

TEST(CoreAsyncTest, RunQueueIsFifoAndRemoveWorksFromAnyPosition) {
  async::RunQueue queue;
  async::TaskHeader a;
  async::TaskHeader b;
  async::TaskHeader c;
  for (auto* h : {&a, &b, &c}) {
    h->attach(queue);
    h->wake();
  }
  EXPECT_EQ(queue.size(), 3u);

  queue.remove(&b);
  EXPECT_EQ(queue.size(), 2u);
  EXPECT_EQ(queue.pop(), &a);
  EXPECT_EQ(queue.pop(), &c);
  EXPECT_EQ(queue.pop(), nullptr);

  a.wake();  // A popped header can be queued again.
  EXPECT_EQ(queue.size(), 1u);
  queue.remove(&a);
  EXPECT_EQ(queue.size(), 0u);
}

TEST(CoreAsyncTest, WakingATaskThatWasNeverSpawnedIsIgnored) {
  async::TaskHeader header;
  header.wake();  // No run queue attached: must be a harmless no-op.
  SUCCEED();
}

TEST(CoreAsyncTest, SpawnRejectsAnInvalidTask) {
  Exec exec;
  EXPECT_FALSE(exec.spawn(Task{}));
}

TEST(CoreAsyncTest, StaticallyAllocatedSignalWorks) {
  EXPECT_FALSE(g_static_signal.consume());
  g_static_signal.notify();
  EXPECT_TRUE(g_static_signal.consume());
}

TEST(CoreAsyncTest, SpawnsChainAndTheResultReportsSuccess) {
  async::Signal sig;
  Exec exec;
  std::vector<int> log;

  const auto spawned =
      exec.spawn(ordered_waiter(sig, log, 1)).spawn(ordered_waiter(sig, log, 2)).spawn(ordered_waiter(sig, log, 3));
  EXPECT_TRUE(spawned);
  EXPECT_EQ(exec.active_tasks(), 3u);
  EXPECT_EQ(exec.ready_tasks(), 3u);
}

TEST(CoreAsyncTest, AChainStopsAtTheFirstFailureAndDestroysTheRestUnstarted) {
  async::Signal sig;
  Exec exec;
  std::vector<int> log;
  const auto slots_before = Rt::Pool::active_slots();

  const auto spawned = exec.spawn(ordered_waiter(sig, log, 1)).spawn(Task{}).spawn(ordered_waiter(sig, log, 3));
  EXPECT_FALSE(spawned);
  EXPECT_EQ(exec.active_tasks(), 1u) << "the spawn before the failure keeps running; the one after was skipped";
  EXPECT_EQ(Rt::Pool::active_slots(), slots_before + 1u) << "the skipped task's frame must be released, not leaked";

  (void)exec.poll_once();
  sig.notify();
  (void)exec.poll_once();
  EXPECT_EQ(log, (std::vector<int>{1}));
}

TEST(CoreAsyncTest, AChainAlsoFailsWhenTheExecutorIsFull) {
  async::Signal sig;
  Exec exec;
  std::vector<int> log;
  auto spawned = exec.spawn(ordered_waiter(sig, log, 1));
  for (auto i = 2; i <= 16 && spawned; ++i) {
    spawned = spawned.spawn(ordered_waiter(sig, log, i));
  }
  EXPECT_FALSE(spawned);
  EXPECT_EQ(exec.active_tasks(), 4u) << "Runtime<4, ...> holds four tasks";
}

TEST(CoreAsyncTest, IrqLockMasksThroughThePortAndRestoresWhatItFound) {
  ASSERT_EQ(port::Cpu::depth, 0);
  {
    const auto outer = async::IrqLock{};
    EXPECT_EQ(port::Cpu::depth, 1);
    {
      const auto inner = async::IrqLock{};
      EXPECT_EQ(port::Cpu::depth, 2);
    }
    EXPECT_EQ(port::Cpu::depth, 1) << "leaving the inner lock must not unmask interrupts";
  }
  EXPECT_EQ(port::Cpu::depth, 0);
}

TEST(CoreAsyncTest, TheIdleHookRunsWithInterruptsMasked) {
  async::Signal sig;
  Exec exec;
  std::vector<int> log;
  ASSERT_TRUE(exec.spawn(ordered_waiter(sig, log, 1)));
  auto depth_when_idle = -1;
  exec.run_until_complete([&] {
    depth_when_idle = port::Cpu::depth;
    sig.notify();
  });
  EXPECT_EQ(depth_when_idle, 1);
  EXPECT_EQ(log, (std::vector<int>{1}));
}

TEST(CoreAsyncDeathTest, AnExceptionLeavingATaskHalts) {
  const auto throws = []() -> Task {
    throw 1;
    co_return;
  };
  EXPECT_EXIT(
      {
        Exec exec;
        (void)exec.spawn(throws());
        (void)exec.poll_once();
      },
      trapped, "port::Cpu::halt");
}
