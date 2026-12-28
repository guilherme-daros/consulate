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

TEST(Rp2040XipCacheTest, OnlyFlashHasACacheLine) {
  using Cache = hal::XipCache<mmio::MemoryOps>;
  static_assert(Cache::cache_line(0x10001238u) == 0x10001238u);
  static_assert(Cache::cache_line(0x1000123fu) == 0x10001238u);
  static_assert(Cache::cache_line(0x10ffffffu) == 0x10fffff8u);
  static_assert(Cache::cache_line(0x13001234u) == 0x10001230u);  // read without the cache, but may be in it
  static_assert(Cache::cache_line(0x14000000u) == 0u);           // the cache's own registers
  static_assert(Cache::cache_line(0x20000000u) == 0u);
  static_assert(Cache::cache_line(0x00000000u) == 0u);
  SUCCEED();
}

namespace {

// A cache that needs three polls to flush, and that is read by something else between any two register reads.
struct BusyOps : mmio::MemoryOps {
  static inline rp2040::regs::svd::XipCtrl<BusyOps>* regs = nullptr;
  static inline unsigned stat_reads = 0u;

  template <typename T>
  static T raw_read(const volatile T* addr) noexcept {
    const auto value = [&]() -> T {
      if (static_cast<const volatile void*>(addr) == &regs->stat) {
        return ++stat_reads >= 3u ? 1u : 0u;
      }
      return *addr;
    }();
    mmio::simulate_hw_state(regs->ctr_hit, hits += 1u);
    mmio::simulate_hw_state(regs->ctr_acc, hits);
    return value;
  }

  static inline auto hits = std::uint32_t{0u};
};

}  // namespace

TEST(Rp2040XipCacheTest, FlushWaitsUntilItIsDone) {
  auto regs = rp2040::regs::svd::XipCtrl<BusyOps>{};
  BusyOps::regs = &regs;
  BusyOps::stat_reads = 0u;

  hal::XipCache<BusyOps>{regs}.flush();

  EXPECT_EQ(BusyOps::stat_reads, 3u);
}

TEST(Rp2040XipCacheTest, OtherReadsNeverMakeMoreHitsThanAccesses) {
  auto regs = rp2040::regs::svd::XipCtrl<BusyOps>{};
  BusyOps::regs = &regs;

  const auto counts = hal::XipCache<BusyOps>{regs}.counts();

  EXPECT_LE(counts.hits, counts.accesses);
}
