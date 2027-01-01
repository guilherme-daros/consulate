#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <thread>
#include <utility>

#include "FakeFifos.hpp"
#include "rp2040/hal/CoreLockout.hpp"
#include "rp2040/hal/CorePark.hpp"
#include "rp2040/hal/FifoDoorbell.hpp"

namespace {

using Lockout = rp2040::hal::CoreLockout<FakeFifo>;
using ThreadLockout = rp2040::hal::CoreLockout<ThreadFifo>;

// Core 1: counts, and reads its mailbox in between.
struct HeldThread {
  HeldThread(ThreadLockout& lockout, SharedBoxes& boxes)
      : thread{[this, &lockout, fifo = ThreadFifo{&boxes, 1u}] {
          while (!stop.load()) {
            ++work;
            while (const auto word = fifo.try_pop()) {
              (void)lockout.on_word(*word);
            }
            std::this_thread::yield();
          }
        }} {}
  ~HeldThread() {
    stop.store(true);
    thread.join();
  }

  std::atomic<bool> stop{false};
  std::atomic<unsigned> work{0u};
  std::thread thread;
};

bool wait_for_ever() {
  std::this_thread::yield();
  return true;
}

}  // namespace

TEST(Rp2040CoreLockoutTest, ACoreThatDoesNotAnswerIsNotHeldAndALateWordDoesNothing) {
  auto boxes = Mailboxes{};
  auto cleared = 0;
  auto lockout = Lockout{FakeFifo{&boxes, true, &cleared}};
  auto asked = 0;
  EXPECT_FALSE(lockout.hold([&] {
    return ++asked < 5;
  }));
  EXPECT_EQ(asked, 5);
  ASSERT_EQ(boxes.to_core1.size(), 1u);                  // one word, however long it waits
  EXPECT_TRUE(lockout.on_word(boxes.to_core1.front()));  // returns, or this test would hang
}

TEST(Rp2040CoreLockoutTest, AFullMailboxIsTriedAgain) {
  auto boxes = Mailboxes{.to_core0 = {}, .to_core1 = {1u, 2u}, .depth = 2u};
  auto cleared = 0;
  auto lockout = Lockout{FakeFifo{&boxes, true, &cleared}};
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
  auto lockout = Lockout{FakeFifo{&boxes, false, &cleared}};
  EXPECT_FALSE(lockout.on_word(0u));
  EXPECT_FALSE(lockout.on_word(Lockout::kWord | 1u));
  EXPECT_FALSE(lockout.on_word(rp2040::hal::FifoDoorbell<FakeFifo>::kTag << 24u));
  using Park = rp2040::hal::CorePark<FakeFifo>;
  EXPECT_FALSE(lockout.on_word(Park::word(Park::Kind::Request, 1u)));
}

TEST(Rp2040CoreLockoutTest, ARealThreadStandsStillWhileItIsHeld) {
  auto boxes = SharedBoxes{};
  auto lockout = ThreadLockout{ThreadFifo{&boxes, 0u}};
  auto core1 = HeldThread{lockout, boxes};
  for (auto round = 0; round < 200; ++round) {
    auto held = lockout.hold(wait_for_ever);
    EXPECT_TRUE(held);
    const auto moved_to = std::move(held);  // the hold goes along, and ends once
    EXPECT_FALSE(held);
    const auto at = core1.work.load();
    std::this_thread::yield();
    EXPECT_EQ(core1.work.load(), at);
  }
  const auto after = core1.work.load();
  while (core1.work.load() == after) {
    std::this_thread::yield();  // it goes on
  }
}

TEST(Rp2040CoreLockoutTest, ASecondHoldIsRefusedAndTheFirstGoesOn) {
  auto boxes = SharedBoxes{};
  auto lockout = ThreadLockout{ThreadFifo{&boxes, 0u}};
  auto core1 = HeldThread{lockout, boxes};
  auto held = lockout.hold(wait_for_ever);
  const auto at = core1.work.load();
  EXPECT_FALSE(lockout.hold(wait_for_ever));  // at once: it would wait for ever
  std::this_thread::sleep_for(std::chrono::milliseconds{5});
  EXPECT_EQ(core1.work.load(), at);
  held.release();
  EXPECT_TRUE(lockout.hold(wait_for_ever));
}

// Late words of holds that were given up arrive in later ones.
TEST(Rp2040CoreLockoutTest, HoldsThatAreGivenUpDoNotDisturbTheNextOnes) {
  auto boxes = SharedBoxes{};
  auto lockout = ThreadLockout{ThreadFifo{&boxes, 0u}};
  auto core1 = HeldThread{lockout, boxes};
  auto held = 0;
  auto given_up = 0;
  for (auto round = 0; round < 100'000 && (round < 2000 || held == 0 || given_up == 0); ++round) {
    auto patience = round % 4;
    if (const auto hold = lockout.hold([&] {
          std::this_thread::yield();
          return patience-- > 0;
        })) {
      ++held;
      const auto at = core1.work.load();
      std::this_thread::yield();
      ASSERT_EQ(core1.work.load(), at);
    } else {
      ++given_up;
    }
  }
  EXPECT_GT(held, 0);
  EXPECT_GT(given_up, 0);
  EXPECT_TRUE(lockout.hold(wait_for_ever));
}
