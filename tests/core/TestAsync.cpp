#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "consulate/async/Async.hpp"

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

}  // namespace

TEST(CoreAsyncTest, ZeroHeapCoroutinesInterleaveAndReclaimStaticSlots) {
  EXPECT_EQ(TestTask::Pool::active_slots(), 0u);

  async::Signal sig;
  std::vector<int> log;
  async::Executor<4, 192> exec;

  ASSERT_TRUE(exec.spawn(producer_coro(sig, log, 3)));
  ASSERT_TRUE(exec.spawn(consumer_coro(sig, log, 3)));
  EXPECT_EQ(TestTask::Pool::active_slots(), 2u);

  unsigned idle_ticks = 0;
  exec.run_until_complete([&] { ++idle_ticks; });

  EXPECT_EQ(exec.active_tasks(), 0u);
  EXPECT_EQ(TestTask::Pool::active_slots(), 0u);
  EXPECT_GT(idle_ticks, 0u);

  const std::vector<int> expected{10, 11, 20, 21, 30, 31};
  EXPECT_EQ(log, expected);
}

TEST(CoreAsyncTest, PoolExhaustionFailsGracefullyWithoutHeapOrExceptions) {
  using TinyTask = async::StaticTask<192, 2>;
  auto sleeper = []() -> TinyTask { co_await async::yield(); };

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
