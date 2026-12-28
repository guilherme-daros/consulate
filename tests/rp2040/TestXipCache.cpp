#include <gtest/gtest.h>

#include "mmio/Ops.hpp"
#include "mmio/Register.hpp"
#include "rp2040/hal/XipCache.hpp"

namespace {

namespace hal = rp2040::hal;
using SimXip = rp2040::regs::svd::XipCtrl<mmio::MemoryOps>;

}  // namespace

TEST(Rp2040XipCacheTest, CountsAreHitsAndTheRestOfTheAccesses) {
  auto regs = SimXip{};
  const auto cache = hal::XipCache{regs};
  mmio::simulate_hw_state(regs.ctr_hit, 750u);
  mmio::simulate_hw_state(regs.ctr_acc, 1000u);

  const auto counts = cache.counts();

  EXPECT_EQ(counts.hits, 750u);
  EXPECT_EQ(counts.accesses, 1000u);
  EXPECT_EQ(counts.misses(), 250u);
  EXPECT_EQ(counts.hit_permille(), 750u);
}

TEST(Rp2040XipCacheTest, HitRateAtTheLimits) {
  static_assert(hal::XipCounts{}.hit_permille() == 1000u);
  static_assert(hal::XipCounts{.hits = 0u, .accesses = 5u}.hit_permille() == 0u);
  static_assert(hal::XipCounts{.hits = 0xffffffffu, .accesses = 0xffffffffu}.hit_permille() == 1000u);
  SUCCEED();
}

TEST(Rp2040XipCacheTest, FlushAndResetWriteTheirRegisters) {
  auto regs = SimXip{};
  const auto cache = hal::XipCache{regs};
  mmio::simulate_hw_state(regs.stat, 1u);  // FLUSH_READY

  cache.flush();
  EXPECT_EQ(regs.flush.read(), 1u);
  EXPECT_EQ(regs.ctr_acc.read(), 0u);
  EXPECT_EQ(regs.ctr_hit.read(), 0u);

  cache.reset_counters();
  EXPECT_NE(regs.ctr_acc.read(), 0u);  // any write clears the real one
  EXPECT_NE(regs.ctr_hit.read(), 0u);
}
