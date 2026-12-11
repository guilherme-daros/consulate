#include <gtest/gtest.h>

#include <cstdint>
#include <deque>
#include <optional>
#include <vector>

#include "consulate/async/Async.hpp"
#include "rp2040/hal/FifoDoorbell.hpp"

namespace {

// Two cores' mailboxes: what core A pushes, core B pops, and vice versa.
struct Mailboxes {
  std::deque<std::uint32_t> to_core0;
  std::deque<std::uint32_t> to_core1;
  std::size_t depth = 8;
};

struct FakeFifo {
  Mailboxes* boxes;
  bool is_core0;
  int* cleared;

  [[nodiscard]] bool try_push(std::uint32_t word) const {
    auto& q = is_core0 ? boxes->to_core1 : boxes->to_core0;
    if (q.size() >= boxes->depth) {
      return false;
    }
    q.push_back(word);
    return true;
  }
  void push_blocking(std::uint32_t word) const { ASSERT_TRUE(try_push(word)); }
  [[nodiscard]] std::optional<std::uint32_t> try_pop() const {
    auto& q = is_core0 ? boxes->to_core0 : boxes->to_core1;
    if (q.empty()) {
      return std::nullopt;
    }
    const auto word = q.front();
    q.pop_front();
    return word;
  }
  void clear_status() const { ++*cleared; }
};

using Bell = rp2040::hal::FifoDoorbell<FakeFifo>;

enum class Pools { Core0, Core1 };
using Rt1 = consulate::async::Runtime<4, 256, Pools::Core1>;

constexpr std::uint32_t kJob = Bell::bell(0);
constexpr std::uint32_t kStop = Bell::bell(1);

struct TwoCores {
  Mailboxes boxes;
  int cleared0 = 0;
  int cleared1 = 0;
  Bell core0{FakeFifo{&boxes, true, &cleared0}};
  Bell core1{FakeFifo{&boxes, false, &cleared1}};
};

Rt1::Task worker(Bell& bell, std::vector<std::uint32_t>& got) {
  while (true) {
    got.push_back(co_await bell.wait(kJob | kStop));
  }
}

}  // namespace

TEST(Rp2040FifoDoorbellTest, RingOnOneCoreWakesTheWaiterOnTheOther) {
  TwoCores hw;
  Rt1::Executor exec;
  std::vector<std::uint32_t> got;

  ASSERT_TRUE(exec.spawn(worker(hw.core1, got)));
  (void)exec.poll_once();
  EXPECT_EQ(exec.ready_tasks(), 0u);

  ASSERT_TRUE(hw.core0.try_ring(kJob));
  EXPECT_EQ(exec.ready_tasks(), 0u) << "the word sits in core 1's mailbox until its interrupt runs";

  hw.core1.on_irq();
  EXPECT_EQ(exec.ready_tasks(), 1u);
  (void)exec.poll_once();
  EXPECT_EQ(got, (std::vector<std::uint32_t>{kJob}));
  EXPECT_EQ(hw.cleared1, 1);
  EXPECT_EQ(hw.cleared0, 0) << "core 0's own mailbox was never touched";
}

TEST(Rp2040FifoDoorbellTest, BellsArrivingTogetherOrBeforeTheAwaitAreNotLost) {
  TwoCores hw;
  ASSERT_TRUE(hw.core0.try_ring(kJob));
  ASSERT_TRUE(hw.core0.try_ring(kStop));
  hw.core1.on_irq();
  EXPECT_EQ(hw.core1.pending(), kJob | kStop);

  Rt1::Executor exec;
  std::vector<std::uint32_t> got;
  ASSERT_TRUE(exec.spawn(worker(hw.core1, got)));
  (void)exec.poll_once();
  EXPECT_EQ(got, (std::vector<std::uint32_t>{kJob | kStop}));
}

TEST(Rp2040FifoDoorbellTest, OnlyRequestedBellsAreConsumed) {
  TwoCores hw;
  ASSERT_TRUE(hw.core0.try_ring(kJob | Bell::bell(5)));
  hw.core1.on_irq();
  EXPECT_EQ(hw.core1.try_take(kJob), kJob);
  EXPECT_EQ(hw.core1.try_take(kJob), 0u);
  EXPECT_EQ(hw.core1.pending(), Bell::bell(5));
}

TEST(Rp2040FifoDoorbellTest, ForeignWordsGoToTheFallbackHandlerAndDoNotWake) {
  TwoCores hw;
  hw.boxes.to_core1.push_back((0x01u << 24u) | 1234u);  // someone else's tagged word
  ASSERT_TRUE(hw.core0.try_ring(kJob));

  std::vector<std::uint32_t> foreign;
  hw.core1.on_irq([&](std::uint32_t word) { foreign.push_back(word); });
  EXPECT_EQ(foreign, (std::vector<std::uint32_t>{(0x01u << 24u) | 1234u}));
  EXPECT_EQ(hw.core1.pending(), kJob);
  EXPECT_TRUE(hw.boxes.to_core1.empty());
}

TEST(Rp2040FifoDoorbellTest, TryRingReportsAFullMailbox) {
  TwoCores hw;
  hw.boxes.depth = 2;
  EXPECT_TRUE(hw.core0.try_ring(kJob));
  EXPECT_TRUE(hw.core0.try_ring(kJob));
  EXPECT_FALSE(hw.core0.try_ring(kJob));
  hw.core1.on_irq();
  EXPECT_TRUE(hw.core0.try_ring(kStop));
}

TEST(Rp2040FifoDoorbellTest, BellsOutsideTheLow24BitsAreMasked) {
  TwoCores hw;
  ASSERT_TRUE(hw.core0.try_ring(0xff00'0001u));
  hw.core1.on_irq();
  EXPECT_EQ(hw.core1.pending(), 1u) << "the tag byte of the word must stay intact";
}

TEST(Rp2040FifoDoorbellTest, BothCoresCanWaitAndRingEachOther) {
  TwoCores hw;
  enum class Pool0 { Core0 };
  using Rt0 = consulate::async::Runtime<2, 256, Pool0::Core0>;
  Rt0::Executor exec0;
  Rt1::Executor exec1;
  std::vector<std::uint32_t> from1;
  std::vector<std::uint32_t> from0;

  const auto ping = [](Bell& bell, std::vector<std::uint32_t>& out) -> Rt0::Task {
    out.push_back(co_await bell.wait(kStop));
  };
  ASSERT_TRUE(exec0.spawn(ping(hw.core0, from1)));
  ASSERT_TRUE(exec1.spawn(worker(hw.core1, from0)));
  (void)exec0.poll_once();
  (void)exec1.poll_once();

  hw.core0.ring(kJob);
  hw.core1.on_irq();
  (void)exec1.poll_once();
  EXPECT_EQ(from0, (std::vector<std::uint32_t>{kJob}));

  hw.core1.ring(kStop);
  hw.core0.on_irq();
  (void)exec0.poll_once();
  EXPECT_EQ(from1, (std::vector<std::uint32_t>{kStop}));
}
