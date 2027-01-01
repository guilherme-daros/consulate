#include <gtest/gtest.h>

#include <atomic>
#include <thread>

#include "rp2040/hal/CoreRunner.hpp"

namespace {

using Runner = rp2040::hal::CoreRunner<int(int), 2>;

}  // namespace

TEST(Rp2040CoreRunnerTest, ResultsComeBackInOrderAndCountUntilTheyAreTaken) {
  auto runner = Runner{};
  EXPECT_FALSE(runner.run_one());
  EXPECT_FALSE(runner.try_take().has_value());
  EXPECT_FALSE(runner
                   .take([] {
                     FAIL() << "nothing to wait for";
                   })
                   .has_value());
  EXPECT_FALSE(runner.try_submit(nullptr, 1));

  ASSERT_TRUE(runner.try_submit(
      [](int x) {
        return x + 1;
      },
      10));
  ASSERT_TRUE(runner.try_submit(
      [](int x) {
        return x * 2;
      },
      10));
  EXPECT_FALSE(runner.try_submit(
      [](int x) {
        return x;
      },
      0));
  EXPECT_TRUE(runner.run_one());
  // The queue of jobs has room now, but a third result would have none.
  EXPECT_FALSE(runner.try_submit(
      [](int x) {
        return x;
      },
      0));
  EXPECT_EQ(runner.under_way(), 2u);

  EXPECT_EQ(runner.try_take(), 11);
  EXPECT_FALSE(runner.try_take().has_value());
  EXPECT_EQ(runner.take([&] {
    EXPECT_TRUE(runner.run_one());
  }),
            20);
  EXPECT_EQ(runner.under_way(), 0u);
  EXPECT_FALSE(runner.run_one());
}

TEST(Rp2040CoreRunnerTest, ARealThreadRunsEveryJobOnce) {
  auto runner = Runner{};
  auto stop = std::atomic<bool>{false};
  auto core1 = std::thread{[&] {
    while (!stop.load()) {
      if (!runner.run_one()) {
        std::this_thread::yield();
      }
    }
  }};
  auto next = 0;
  for (auto taken = 0; taken < 2000; ++taken) {
    while (next < 2000 && runner.try_submit(
                              [](int x) {
                                return x * 3;
                              },
                              next)) {
      ++next;
    }
    ASSERT_EQ(runner.take([] {
      std::this_thread::yield();
    }),
              taken * 3);
  }
  stop.store(true);
  core1.join();
}

TEST(Rp2040CoreRunnerTest, TakeWithoutAnArgumentReturnsTheResult) {
  auto runner = Runner{};
  EXPECT_FALSE(runner.take().has_value());
  ASSERT_TRUE(runner.try_submit(
      [](int x) {
        return x - 1;
      },
      10));
  ASSERT_TRUE(runner.run_one());
  EXPECT_EQ(runner.take(), 9);
}

TEST(Rp2040CoreRunnerTest, AResetForgetsJobsAndResults) {
  auto runner = Runner{};
  ASSERT_TRUE(runner.try_submit(
      [](int x) {
        return x;
      },
      1));
  ASSERT_TRUE(runner.try_submit(
      [](int x) {
        return x;
      },
      2));
  ASSERT_TRUE(runner.run_one());
  runner.reset();
  EXPECT_EQ(runner.under_way(), 0u);
  EXPECT_FALSE(runner.run_one());
  ASSERT_TRUE(runner.try_submit(
      [](int x) {
        return x;
      },
      3));
  ASSERT_TRUE(runner.run_one());
  EXPECT_EQ(runner.try_take(), 3);
}
