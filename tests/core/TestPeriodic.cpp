#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <vector>

#include "consulate/time/Periodic.hpp"

using namespace consulate;
using namespace std::chrono_literals;

static_assert(time::Periodic{1000u, 0u}.next_deadline_us() == 1000u);
static_assert(time::Periodic{2ms, 500u}.next_deadline_us() == 2500u);

TEST(PeriodicTest, FirstDeadlineIsStartPlusPeriod) {
  auto tick = time::Periodic{1000u, 5000u};
  EXPECT_EQ(tick.period_us(), 1000u);
  EXPECT_EQ(tick.next_deadline_us(), 6000u);
  EXPECT_FALSE(tick.due(5000u));
  EXPECT_FALSE(tick.due(5999u));
  EXPECT_TRUE(tick.due(6000u));
}

TEST(PeriodicTest, FiresOncePerPeriodAtAFixedRate) {
  auto tick = time::Periodic{100u, 0u};
  auto fired_at = std::vector<std::uint64_t>{};
  for (auto now = std::uint64_t{0}; now <= 1000u; now += 10u) {
    if (tick.due(now)) {
      fired_at.push_back(now);
    }
  }
  EXPECT_EQ(fired_at, (std::vector<std::uint64_t>{100, 200, 300, 400, 500, 600, 700, 800, 900, 1000}));
}

TEST(PeriodicTest, LateServicingDoesNotAccumulateDrift) {
  auto tick = time::Periodic{100u, 0u};

  // Serviced 30 us late: the next deadline still advances from the previous deadline (200), not from "now" (130).
  EXPECT_TRUE(tick.due(130u));
  EXPECT_EQ(tick.next_deadline_us(), 200u);
  EXPECT_FALSE(tick.due(199u));
  EXPECT_TRUE(tick.due(200u));
  EXPECT_EQ(tick.next_deadline_us(), 300u);
}

TEST(PeriodicTest, FiresAtMostOncePerCall) {
  auto tick = time::Periodic{100u, 0u};
  EXPECT_TRUE(tick.due(100u));
  EXPECT_FALSE(tick.due(100u));
  EXPECT_FALSE(tick.due(150u));
}

TEST(PeriodicTest, LongStallResynchronizesInsteadOfBursting) {
  auto tick = time::Periodic{100u, 0u};

  // The loop was blocked for 10 periods: exactly one catch-up fire, then a fresh period from "now".
  EXPECT_TRUE(tick.due(1050u));
  EXPECT_EQ(tick.next_deadline_us(), 1150u);
  EXPECT_FALSE(tick.due(1051u));
  EXPECT_FALSE(tick.due(1149u));
  EXPECT_TRUE(tick.due(1150u));
}

TEST(PeriodicTest, ZeroPeriodIsDueOnEveryCall) {
  auto tick = time::Periodic{0u, 0u};
  EXPECT_TRUE(tick.due(0u));
  EXPECT_TRUE(tick.due(0u));
  EXPECT_TRUE(tick.due(7u));
}

TEST(PeriodicTest, RestartMovesTheDeadlineToNowPlusPeriod) {
  auto tick = time::Periodic{100u, 0u};
  tick.restart(500u);
  EXPECT_EQ(tick.next_deadline_us(), 600u);
  EXPECT_FALSE(tick.due(599u));
  EXPECT_TRUE(tick.due(600u));
}

TEST(PeriodicTest, SetPeriodKeepsCurrentDeadlineAndAppliesFromTheNext) {
  auto tick = time::Periodic{100u, 0u};
  tick.set_period(40u);
  EXPECT_EQ(tick.next_deadline_us(), 100u);  // unchanged
  EXPECT_TRUE(tick.due(100u));
  EXPECT_EQ(tick.next_deadline_us(), 140u);  // new period from here on
  EXPECT_TRUE(tick.due(140u));
}

TEST(PeriodicTest, ChronoConstructorAndSetPeriodConvertToMicroseconds) {
  auto tick = time::Periodic{250ms, 1'000u};
  EXPECT_EQ(tick.period_us(), 250'000u);
  EXPECT_EQ(tick.next_deadline_us(), 251'000u);

  tick.set_period(2s);
  EXPECT_EQ(tick.period_us(), 2'000'000u);

  tick.set_period(-5ms);  // negative durations clamp to 0 rather than wrapping
  EXPECT_EQ(tick.period_us(), 0u);
}

TEST(PeriodicTest, WorksPastThe32BitMicrosecondWrap) {
  constexpr auto kBase = std::uint64_t{0xffff'ff00u};  // just below 2^32 us (~71 minutes)
  auto tick = time::Periodic{1000u, kBase};
  EXPECT_FALSE(tick.due(kBase + 999u));
  EXPECT_TRUE(tick.due(kBase + 1000u));
  EXPECT_GT(tick.next_deadline_us(), std::uint64_t{0xffff'ffffu});
  EXPECT_TRUE(tick.due(kBase + 2000u));
}

TEST(PeriodicTest, DefaultConstructedIsDueImmediatelyAndEveryCall) {
  auto tick = time::Periodic{};
  EXPECT_TRUE(tick.due(0u));
  EXPECT_TRUE(tick.due(1u));
}
