#include <gtest/gtest.h>

#include <cstdint>
#include <thread>

#include "consulate/sync/RingBuffer.hpp"

using namespace consulate;

namespace {

struct TestEvent {
  unsigned pin = 0;
  std::uint32_t mask = 0;
};

}  // namespace

TEST(CoreRingBufferTest, FifoPushPopPeekAndFullCapacity) {
  sync::RingBuffer<int, 4> rb;

  static_assert(sync::RingBuffer<int, 4>::capacity() == 4u);
  EXPECT_TRUE(rb.empty());
  EXPECT_FALSE(rb.full());
  EXPECT_EQ(rb.size(), 0u);
  EXPECT_EQ(rb.peek(), std::nullopt);
  EXPECT_EQ(rb.try_pop(), std::nullopt);

  EXPECT_TRUE(rb.try_push(10));
  EXPECT_TRUE(rb.try_push(20));
  EXPECT_TRUE(rb.try_push(30));
  EXPECT_TRUE(rb.try_push(40));
  EXPECT_TRUE(rb.full());
  EXPECT_EQ(rb.size(), 4u);

  // Full buffer must reject further pushes without overwriting existing data.
  EXPECT_FALSE(rb.try_push(50));
  EXPECT_EQ(rb.peek(), 10);

  EXPECT_EQ(rb.try_pop(), 10);
  EXPECT_EQ(rb.try_pop(), 20);
  EXPECT_EQ(rb.size(), 2u);
  EXPECT_FALSE(rb.full());

  EXPECT_TRUE(rb.try_push(50));
  EXPECT_TRUE(rb.try_push(60));
  EXPECT_TRUE(rb.full());

  EXPECT_EQ(rb.try_pop(), 30);
  EXPECT_EQ(rb.try_pop(), 40);
  EXPECT_EQ(rb.try_pop(), 50);
  EXPECT_EQ(rb.try_pop(), 60);
  EXPECT_TRUE(rb.empty());
  EXPECT_EQ(rb.try_pop(), std::nullopt);
}

TEST(CoreRingBufferTest, WraparoundStructEventsAndClear) {
  sync::RingBuffer<TestEvent, 4> rb;

  for (unsigned cycle = 0; cycle < 10u; ++cycle) {
    for (unsigned i = 0; i < 3u; ++i) {
      ASSERT_TRUE(rb.try_push({.pin = cycle * 3u + i, .mask = 1u << i}));
    }
    for (unsigned i = 0; i < 3u; ++i) {
      const auto ev = rb.try_pop();
      ASSERT_TRUE(ev.has_value());
      EXPECT_EQ(ev->pin, cycle * 3u + i);
      EXPECT_EQ(ev->mask, 1u << i);
    }
  }
  EXPECT_TRUE(rb.empty());

  ASSERT_TRUE(rb.try_push({.pin = 14u, .mask = 0x4u}));
  ASSERT_TRUE(rb.try_push({.pin = 15u, .mask = 0x8u}));
  rb.clear();
  EXPECT_TRUE(rb.empty());
  EXPECT_EQ(rb.size(), 0u);
  EXPECT_EQ(rb.try_pop(), std::nullopt);
}

TEST(CoreRingBufferTest, ConcurrentSingleProducerSingleConsumerOrdering) {
  constexpr std::uint32_t kTotalItems = 50'000u;
  sync::RingBuffer<std::uint32_t, 64> rb;

  std::thread producer([&] {
    for (std::uint32_t i = 0; i < kTotalItems; ++i) {
      while (!rb.try_push(i)) {
        std::this_thread::yield();
      }
    }
  });

  for (std::uint32_t expected = 0; expected < kTotalItems; ++expected) {
    std::uint32_t actual = 0;
    while (!rb.try_pop(actual)) {
      std::this_thread::yield();
    }
    ASSERT_EQ(actual, expected);
  }

  producer.join();
  EXPECT_TRUE(rb.empty());
}
