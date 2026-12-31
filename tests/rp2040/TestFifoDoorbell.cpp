#include <gtest/gtest.h>

#include <atomic>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

#include "consulate/async/Async.hpp"
#include "rp2040/hal/CoreLockout.hpp"
#include "rp2040/hal/CorePark.hpp"
#include "rp2040/hal/CoreRunner.hpp"
#include "rp2040/hal/FifoDoorbell.hpp"
#include "rp2040/regs/svd/Scb.hpp"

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

// --- CorePark ---

namespace {

using SimOps = mmio::MemoryOps;
using Park = rp2040::hal::CorePark<FakeFifo, SimOps>;
constexpr std::uint32_t kDeep = 1u << 2;  // SCB.SCR.SLEEPDEEP

struct ParkPair {
  Mailboxes boxes;
  int cleared = 0;
  rp2040::regs::svd::Scb<SimOps> scb0{};
  rp2040::regs::svd::Scb<SimOps> scb1{};
  Park core0{FakeFifo{&boxes, true, &cleared}, scb0};
  Park core1{FakeFifo{&boxes, false, &cleared}, scb1};
};

}  // namespace

TEST(Rp2040CoreParkTest, RequestReturnsOnlyForAnAckOfThisRequest) {
  ParkPair hw;
  unsigned spins = 0u;

  const bool parked = hw.core0.request([&] {
    ++spins;
    if (spins == 1u) {
      hw.boxes.to_core0.push_back(Park::word(Park::Kind::Ack, 999u));  // stale: another request's
    } else if (spins == 2u) {
      hw.boxes.to_core0.push_back(Park::word(Park::Kind::Ack, 1u));
    }
    return spins < 10u;
  });

  EXPECT_TRUE(parked);
  EXPECT_EQ(spins, 2u);
  EXPECT_EQ(hw.boxes.to_core1.front(), Park::word(Park::Kind::Request, 1u));
}

TEST(Rp2040CoreParkTest, TheParkedCoreSleepsDeepUntilResumedAndThenRestoresScr) {
  ParkPair hw;
  hw.boxes.to_core1.push_back(Park::word(Park::Kind::Request, 7u));
  unsigned waits = 0u;

  hw.core1.poll([&] {
    if (waits > 10u) {
      ADD_FAILURE() << "never resumed";
      hw.boxes.to_core1.push_back(Park::word(Park::Kind::Resume, 7u));
    }
    EXPECT_NE(hw.scb1.scr.read() & kDeep, 0u);
    EXPECT_EQ(hw.boxes.to_core0.size(), 1u);  // already acknowledged
    if (++waits == 3u) {
      hw.boxes.to_core1.push_back(Park::word(Park::Kind::Resume, 7u));
    }
  });

  EXPECT_EQ(waits, 3u);
  EXPECT_EQ(hw.boxes.to_core0.front(), Park::word(Park::Kind::Ack, 7u));
  EXPECT_EQ(hw.scb1.scr.read() & kDeep, 0u);
  EXPECT_FALSE(hw.core1.requested());
}

TEST(Rp2040CoreParkTest, AWithdrawnRequestDoesNotLeaveTheOtherCoreParkedForGood) {
  ParkPair hw;
  EXPECT_FALSE(hw.core0.request([] { return false; }));  // nobody answers in time

  unsigned waits = 0u;
  hw.core1.poll([&] { ++waits; });  // takes the request late, with the resume right behind it

  EXPECT_EQ(waits, 0u);
  EXPECT_FALSE(hw.core1.requested());
}

TEST(Rp2040CoreParkTest, OtherFifoWordsAreNotSwallowedByOnWord) {
  ParkPair hw;
  EXPECT_FALSE(hw.core1.on_word(0x12345678u));
  EXPECT_FALSE(hw.core1.on_word(0xdb000001u));  // a doorbell
  EXPECT_FALSE(hw.core1.requested());
  EXPECT_TRUE(hw.core1.on_word(Park::word(Park::Kind::Request, 1u)));
  EXPECT_TRUE(hw.core1.requested());
}

TEST(Rp2040CoreParkTest, RequestHandsOtherWordsToTheCallerInsteadOfDroppingThem) {
  ParkPair hw;
  hw.boxes.to_core0.push_back(0xdb000001u);  // a doorbell that arrived first
  hw.boxes.to_core0.push_back(Park::word(Park::Kind::Ack, 1u));
  std::vector<std::uint32_t> others;

  EXPECT_TRUE(hw.core0.request([] { return false; }, [&](std::uint32_t word) { others.push_back(word); }));

  EXPECT_EQ(others, (std::vector<std::uint32_t>{0xdb000001u}));
}

TEST(Rp2040CoreParkTest, ARingCaughtDuringARequestStillReachesTheDoorbell) {
  ParkPair hw;
  Bell bell{FakeFifo{&hw.boxes, true, &hw.cleared}};
  hw.boxes.to_core0.push_back(Bell::kTag << 24u | kJob);
  hw.boxes.to_core0.push_back(Park::word(Park::Kind::Ack, 1u));

  EXPECT_TRUE(hw.core0.request([] { return false; }, [&](std::uint32_t word) { EXPECT_TRUE(bell.on_word(word)); }));

  EXPECT_EQ(bell.pending(), kJob);
  EXPECT_FALSE(bell.on_word(0x12345678u));
}

TEST(Rp2040CoreParkTest, AWithdrawalThatDoesNotFitIsSentLaterWithoutBlocking) {
  ParkPair hw;
  hw.boxes.depth = 1;  // the request takes the only slot

  EXPECT_FALSE(hw.core0.request([] { return false; }));  // FakeFifo::push_blocking on a full box would fail the test

  EXPECT_FALSE(hw.core0.flush_withdrawal());
  hw.boxes.to_core1.clear();
  EXPECT_TRUE(hw.core0.flush_withdrawal());
  EXPECT_EQ(hw.boxes.to_core1.front(), Park::word(Park::Kind::Resume, 1u));
}

// The interrupt-fed mode, with a real FifoDoorbell draining the parked core's mailbox.
TEST(Rp2040CoreParkTest, WithADoorbellOnlyTheInterruptReadsTheFifo) {
  ParkPair hw;
  Bell bell{FakeFifo{&hw.boxes, false, &hw.cleared}};
  const auto irq = [&] { bell.on_irq([&](std::uint32_t word) { (void)hw.core1.on_word(word); }); };
  hw.boxes.to_core1.push_back(Park::word(Park::Kind::Request, 1u));
  irq();
  hw.boxes.to_core1.push_back(Bell::kTag << 24u | 1u);  // rings before the interrupt for it has run
  unsigned waits = 0u;

  hw.core1.park_if_requested([&] {
    if (++waits > 10u) {
      ADD_FAILURE() << "never resumed";
      (void)hw.core1.on_word(Park::word(Park::Kind::Resume, 1u));
    }
    if (waits == 1u) {
      EXPECT_EQ(hw.boxes.to_core1.size(), 1u) << "parking must not pop the doorbell";
      hw.boxes.to_core1.push_back(Park::word(Park::Kind::Resume, 1u));
      irq();
    }
  });

  EXPECT_EQ(waits, 1u);
  EXPECT_EQ(bell.pending(), 1u);
}

namespace {

// A mailbox pair two host threads can really share.
struct SharedBoxes {
  std::mutex mutex;
  std::deque<std::uint32_t> to[2];
};

struct ThreadFifo {
  SharedBoxes* boxes;
  unsigned core;
  bool try_push(std::uint32_t word) const {
    const std::lock_guard lock{boxes->mutex};
    boxes->to[1u - core].push_back(word);
    return true;
  }
  void push_blocking(std::uint32_t word) const { (void)try_push(word); }
  std::optional<std::uint32_t> try_pop() const {
    const std::lock_guard lock{boxes->mutex};
    if (boxes->to[core].empty()) {
      return std::nullopt;
    }
    const auto word = boxes->to[core].front();
    boxes->to[core].pop_front();
    return word;
  }
};

}  // namespace

TEST(Rp2040CoreParkTest, TwoRealThreadsParkAndResumeRepeatedly) {
  using ThreadPark = rp2040::hal::CorePark<ThreadFifo, SimOps>;
  SharedBoxes boxes;
  rp2040::regs::svd::Scb<SimOps> scb0{};
  rp2040::regs::svd::Scb<SimOps> scb1{};
  std::atomic<bool> stop{false};
  std::atomic<unsigned> work{0u};

  std::thread core1{[&] {
    ThreadPark park{ThreadFifo{&boxes, 1u}, scb1};
    while (!stop.load()) {
      ++work;
      park.poll([] { std::this_thread::yield(); });
    }
  }};

  ThreadPark park{ThreadFifo{&boxes, 0u}, scb0};
  for (auto round = 0; round < 200; ++round) {
    ASSERT_TRUE(park.request([] {
      std::this_thread::yield();
      return true;
    }));
    const auto parked_at = work.load();
    std::this_thread::yield();
    EXPECT_EQ(work.load(), parked_at) << "the parked core must not run";
    park.resume();
  }
  stop.store(true);
  core1.join();
  EXPECT_GT(work.load(), 0u);
}

// --- CoreLockout ---

TEST(Rp2040CoreLockoutTest, ACoreThatDoesNotAnswerIsNotHeldAndALateWordDoesNothing) {
  auto boxes = Mailboxes{};
  auto cleared = 0;
  auto lockout = rp2040::hal::CoreLockout<FakeFifo>{FakeFifo{&boxes, true, &cleared}};
  auto asked = 0;
  EXPECT_FALSE(lockout.hold([&] { return ++asked < 5; }));
  EXPECT_EQ(asked, 5);
  ASSERT_EQ(boxes.to_core1.size(), 1u);                  // one word, however long it waits
  EXPECT_TRUE(lockout.on_word(boxes.to_core1.front()));  // returns, or this test would hang
}

TEST(Rp2040CoreLockoutTest, AFullMailboxIsTriedAgain) {
  auto boxes = Mailboxes{.to_core0 = {}, .to_core1 = {1u, 2u}, .depth = 2u};
  auto cleared = 0;
  auto lockout = rp2040::hal::CoreLockout<FakeFifo>{FakeFifo{&boxes, true, &cleared}};
  auto asked = 0;
  EXPECT_FALSE(lockout.hold([&] {
    if (++asked == 3) {
      boxes.to_core1.clear();
    }
    return asked < 6;
  }));
  EXPECT_EQ(boxes.to_core1.size(), 1u);
}

TEST(Rp2040CoreLockoutTest, OtherWordsAreLeftToTheCaller) {
  auto boxes = Mailboxes{};
  auto cleared = 0;
  auto lockout = rp2040::hal::CoreLockout<FakeFifo>{FakeFifo{&boxes, false, &cleared}};
  EXPECT_FALSE(lockout.on_word(0u));
  EXPECT_FALSE(lockout.on_word(Bell::kTag << 24u));
  EXPECT_FALSE(lockout.on_word(Park::word(Park::Kind::Request, 1u)));
}

TEST(Rp2040CoreLockoutTest, ARealThreadStandsStillWhileItIsHeld) {
  auto boxes = SharedBoxes{};
  auto lockout = rp2040::hal::CoreLockout<ThreadFifo>{ThreadFifo{&boxes, 0u}};
  auto stop = std::atomic<bool>{false};
  auto work = std::atomic<unsigned>{0u};
  auto core1 = std::thread{[&] {
    const auto fifo = ThreadFifo{&boxes, 1u};
    while (!stop.load()) {
      ++work;
      while (const auto word = fifo.try_pop()) {
        (void)lockout.on_word(*word);
      }
      std::this_thread::yield();
    }
  }};
  const auto wait = [] {
    std::this_thread::yield();
    return true;
  };
  for (auto round = 0; round < 200; ++round) {
    auto held = lockout.hold(wait);
    EXPECT_TRUE(held);
    const auto moved_to = std::move(held);  // the hold goes along, and ends once
    EXPECT_FALSE(held);
    const auto at = work.load();
    std::this_thread::yield();
    EXPECT_EQ(work.load(), at);
  }
  const auto after = work.load();
  while (work.load() == after) {
    std::this_thread::yield();  // it goes on
  }
  stop.store(true);
  core1.join();
}

// --- CoreRunner ---

using Runner = rp2040::hal::CoreRunner<int(int), 2>;

TEST(Rp2040CoreRunnerTest, ResultsComeBackInOrderAndCountUntilTheyAreTaken) {
  auto runner = Runner{};
  EXPECT_FALSE(runner.run_one());
  EXPECT_FALSE(runner.try_take().has_value());
  EXPECT_FALSE(runner.take([] { FAIL() << "nothing to wait for"; }).has_value());
  EXPECT_FALSE(runner.try_submit(nullptr, 1));

  ASSERT_TRUE(runner.try_submit([](int x) { return x + 1; }, 10));
  ASSERT_TRUE(runner.try_submit([](int x) { return x * 2; }, 10));
  EXPECT_FALSE(runner.try_submit([](int x) { return x; }, 0));
  EXPECT_TRUE(runner.run_one());
  // The queue of jobs has room now, but a third result would have none.
  EXPECT_FALSE(runner.try_submit([](int x) { return x; }, 0));
  EXPECT_EQ(runner.under_way(), 2u);

  EXPECT_EQ(runner.try_take(), 11);
  EXPECT_FALSE(runner.try_take().has_value());
  EXPECT_EQ(runner.take([&] { EXPECT_TRUE(runner.run_one()); }), 20);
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
    while (next < 2000 && runner.try_submit([](int x) { return x * 3; }, next)) {
      ++next;
    }
    ASSERT_EQ(runner.take([] { std::this_thread::yield(); }), taken * 3);
  }
  stop.store(true);
  core1.join();
}
