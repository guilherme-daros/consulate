#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <vector>

#include "consulate/async/Async.hpp"
#include "consulate/async/Channel.hpp"
#include "consulate/async/Signals.hpp"

using namespace consulate;

namespace {

enum class Pools { Channels };

using Rt = async::Runtime<4, 256, Pools::Channels>;
using Task = Rt::Task;
using Exec = Rt::Executor;

struct Reading {
  std::int16_t millivolts;
  std::uint8_t channel;
};

using Chan2 = async::Channel<int, 2>;

// ----- ValueSignal -----

Task take_value(async::ValueSignal<int>& sig, std::vector<int>& got) { got.push_back(co_await sig); }

Task take_value_tagged(async::ValueSignal<int>& sig, std::vector<int>& got, int tag) {
  got.push_back(tag * 100 + co_await sig);
}

// ----- EventFlags -----

Task wait_flags(async::EventFlags<std::uint32_t>& flags, std::uint32_t mask, std::vector<std::uint32_t>& got) {
  got.push_back(co_await flags.wait(mask));
}

// ----- Channel -----

Task receive_n(Chan2& ch, int n, std::vector<int>& got) {
  for (int i = 0; i < n; ++i) {
    got.push_back(co_await ch.receive());
  }
}

Task receive_tagged(Chan2& ch, std::vector<int>& got, int tag) { got.push_back(tag * 100 + co_await ch.receive()); }

Task send_n(Chan2& ch, int first, int n, int& sent) {
  for (int i = 0; i < n; ++i) {
    co_await ch.send(first + i);
    ++sent;
  }
}

Task send_one(Chan2& ch, int value, std::vector<int>& completed) {
  co_await ch.send(value);
  completed.push_back(value);
}

}  // namespace

static_assert(!std::is_copy_constructible_v<Chan2>);
constinit async::Channel<Reading, 4> g_static_channel;
constinit async::ValueSignal<int> g_static_value;
constinit async::EventFlags<std::uint32_t> g_static_flags;

// ===== ValueSignal =====

TEST(CoreValueSignalTest, LatestValueWinsWhileNobodyWaits) {
  async::ValueSignal<int> sig;
  EXPECT_FALSE(sig.try_take().has_value());

  sig.signal(1);
  sig.signal(2);
  sig.signal(3);
  EXPECT_EQ(sig.peek(), std::optional<int>{3});
  EXPECT_EQ(sig.try_take(), std::optional<int>{3});
  EXPECT_FALSE(sig.try_take().has_value());

  sig.signal(9);
  sig.reset();
  EXPECT_FALSE(sig.try_take().has_value());
}

TEST(CoreValueSignalTest, AwaitDeliversTheSignalledValueAndLatchesNothing) {
  async::ValueSignal<int> sig;
  std::vector<int> got;
  Exec exec;

  ASSERT_TRUE(exec.spawn(take_value(sig, got)));
  EXPECT_EQ(exec.poll_once(), 1u);
  EXPECT_TRUE(got.empty());
  EXPECT_EQ(exec.ready_tasks(), 0u);

  sig.signal(42);
  EXPECT_FALSE(sig.peek().has_value()) << "the waiter owns the value";
  EXPECT_EQ(exec.poll_once(), 1u);
  EXPECT_EQ(got, (std::vector<int>{42}));
  EXPECT_EQ(exec.active_tasks(), 0u);
}

TEST(CoreValueSignalTest, AwaitingALatchedValueDoesNotSuspend) {
  async::ValueSignal<int> sig;
  std::vector<int> got;
  Exec exec;

  sig.signal(7);
  ASSERT_TRUE(exec.spawn(take_value(sig, got)));
  EXPECT_EQ(exec.poll_once(), 1u);
  EXPECT_EQ(got, (std::vector<int>{7}));
  EXPECT_FALSE(sig.peek().has_value());
}

TEST(CoreValueSignalTest, EachSignalGoesToOneWaiterInArrivalOrder) {
  async::ValueSignal<int> sig;
  std::vector<int> got;
  Exec exec;

  ASSERT_TRUE(exec.spawn(take_value_tagged(sig, got, 1)));
  ASSERT_TRUE(exec.spawn(take_value_tagged(sig, got, 2)));
  (void)exec.poll_once();

  sig.signal(10);
  sig.signal(20);
  (void)exec.poll_once();
  EXPECT_EQ(got, (std::vector<int>{110, 220}));
}

TEST(CoreValueSignalTest, StructValuesAreCopiedWhole) {
  async::ValueSignal<Reading> sig;
  sig.signal(Reading{-1200, 3});
  const auto got = sig.try_take();
  ASSERT_TRUE(got.has_value());
  EXPECT_EQ(got->millivolts, -1200);
  EXPECT_EQ(got->channel, 3);
}

TEST(CoreValueSignalTest, DestroyingAWaitingTaskUnlinksItSoTheNextValueLatches) {
  async::ValueSignal<int> sig;
  std::vector<int> got;
  {
    Exec exec;
    ASSERT_TRUE(exec.spawn(take_value(sig, got)));
    (void)exec.poll_once();
  }
  sig.signal(5);
  EXPECT_EQ(sig.peek(), std::optional<int>{5});
  EXPECT_TRUE(got.empty());
  EXPECT_EQ(Rt::Pool::active_slots(), 0u);
}

// ===== EventFlags =====

TEST(CoreEventFlagsTest, BitsAccumulateUntilClaimed) {
  async::EventFlags flags;
  flags.set(0b0001u);
  flags.set(0b0100u);
  EXPECT_EQ(flags.pending(), 0b0101u);
  EXPECT_EQ(flags.try_wait(0b0110u), 0b0100u);
  EXPECT_EQ(flags.pending(), 0b0001u);
  EXPECT_EQ(flags.try_wait(0b0110u), 0u);

  flags.clear(0b0001u);
  EXPECT_EQ(flags.pending(), 0u);
}

TEST(CoreEventFlagsTest, WaitResumesOnlyForBitsInItsMaskAndLeavesTheRestPending) {
  async::EventFlags flags;
  std::vector<std::uint32_t> got;
  Exec exec;

  ASSERT_TRUE(exec.spawn(wait_flags(flags, 0b0001u, got)));
  (void)exec.poll_once();

  flags.set(0b0010u);  // Not ours.
  EXPECT_EQ(exec.ready_tasks(), 0u);
  EXPECT_EQ(flags.pending(), 0b0010u);

  flags.set(0b0001u);
  EXPECT_EQ(exec.ready_tasks(), 1u);
  (void)exec.poll_once();
  EXPECT_EQ(got, (std::vector<std::uint32_t>{0b0001u}));
  EXPECT_EQ(flags.pending(), 0b0010u);
}

TEST(CoreEventFlagsTest, WaitReturnsEveryMatchingBitSetAtOnce) {
  async::EventFlags flags;
  std::vector<std::uint32_t> got;
  Exec exec;

  ASSERT_TRUE(exec.spawn(wait_flags(flags, 0b0111u, got)));
  (void)exec.poll_once();
  flags.set(0b1011u);
  (void)exec.poll_once();
  EXPECT_EQ(got, (std::vector<std::uint32_t>{0b0011u}));
  EXPECT_EQ(flags.pending(), 0b1000u);
}

TEST(CoreEventFlagsTest, WaitersWithDisjointMasksEachGetTheirOwnBits) {
  async::EventFlags flags;
  std::vector<std::uint32_t> got_a;
  std::vector<std::uint32_t> got_b;
  Exec exec;

  ASSERT_TRUE(exec.spawn(wait_flags(flags, 0b0011u, got_a)));
  ASSERT_TRUE(exec.spawn(wait_flags(flags, 0b1100u, got_b)));
  (void)exec.poll_once();

  flags.set(0b1010u);
  EXPECT_EQ(exec.ready_tasks(), 2u);
  (void)exec.poll_once();
  EXPECT_EQ(got_a, (std::vector<std::uint32_t>{0b0010u}));
  EXPECT_EQ(got_b, (std::vector<std::uint32_t>{0b1000u}));
  EXPECT_EQ(flags.pending(), 0u);
}

TEST(CoreEventFlagsTest, AnOverlappingBitIsDeliveredToTheEarliestWaiterOnly) {
  async::EventFlags flags;
  std::vector<std::uint32_t> got_first;
  std::vector<std::uint32_t> got_second;
  Exec exec;

  ASSERT_TRUE(exec.spawn(wait_flags(flags, 0b1u, got_first)));
  ASSERT_TRUE(exec.spawn(wait_flags(flags, 0b1u, got_second)));
  (void)exec.poll_once();

  flags.set(0b1u);
  (void)exec.poll_once();
  EXPECT_EQ(got_first, (std::vector<std::uint32_t>{1u}));
  EXPECT_TRUE(got_second.empty());

  flags.set(0b1u);
  (void)exec.poll_once();
  EXPECT_EQ(got_second, (std::vector<std::uint32_t>{1u}));
}

TEST(CoreEventFlagsTest, PendingBitsAreClaimedWithoutSuspendingAndAnEmptyMaskReturnsAtOnce) {
  async::EventFlags flags;
  std::vector<std::uint32_t> got;
  Exec exec;

  flags.set(0b100u);
  ASSERT_TRUE(exec.spawn(wait_flags(flags, 0b100u, got)));
  ASSERT_TRUE(exec.spawn(wait_flags(flags, 0u, got)));
  EXPECT_EQ(exec.poll_once(), 2u);
  EXPECT_EQ(got, (std::vector<std::uint32_t>{0b100u, 0u}));
  EXPECT_EQ(exec.active_tasks(), 0u);
}

TEST(CoreEventFlagsTest, DestroyingAWaitingTaskUnlinksIt) {
  async::EventFlags flags;
  std::vector<std::uint32_t> got;
  {
    Exec exec;
    ASSERT_TRUE(exec.spawn(wait_flags(flags, 1u, got)));
    (void)exec.poll_once();
  }
  flags.set(1u);
  EXPECT_EQ(flags.pending(), 1u) << "no waiter left to claim it";
  EXPECT_TRUE(got.empty());
}

TEST(CoreEventFlagsTest, NarrowBitTypesWork) {
  async::EventFlags<std::uint8_t> flags;
  flags.set(0x80u);
  flags.set(0x01u);
  EXPECT_EQ(flags.try_wait(0x81u), 0x81u);
  EXPECT_EQ(flags.pending(), 0u);
}

// ===== Channel =====

TEST(CoreChannelTest, BufferedItemsComeOutInOrderUpToCapacity) {
  Chan2 ch;
  EXPECT_TRUE(ch.empty());
  EXPECT_EQ(Chan2::capacity(), 2u);

  EXPECT_TRUE(ch.try_send(1));
  EXPECT_TRUE(ch.try_send(2));
  EXPECT_TRUE(ch.full());
  EXPECT_FALSE(ch.try_send(3));
  EXPECT_EQ(ch.size(), 2u);

  EXPECT_EQ(ch.try_receive(), std::optional<int>{1});
  EXPECT_TRUE(ch.try_send(3));  // Wraps around the ring.
  EXPECT_EQ(ch.try_receive(), std::optional<int>{2});
  EXPECT_EQ(ch.try_receive(), std::optional<int>{3});
  EXPECT_FALSE(ch.try_receive().has_value());
}

TEST(CoreChannelTest, ReceiveOnAnEmptyChannelSuspendsAndSendHandsOverDirectly) {
  Chan2 ch;
  std::vector<int> got;
  Exec exec;

  ASSERT_TRUE(exec.spawn(receive_n(ch, 1, got)));
  (void)exec.poll_once();
  EXPECT_EQ(exec.ready_tasks(), 0u);

  EXPECT_TRUE(ch.try_send(5));  // Stands in for an ISR.
  EXPECT_EQ(ch.size(), 0u) << "handed to the waiting receiver, never buffered";
  EXPECT_EQ(exec.ready_tasks(), 1u);
  (void)exec.poll_once();
  EXPECT_EQ(got, (std::vector<int>{5}));
}

TEST(CoreChannelTest, AHandedOverItemCannotBeStolenBeforeTheReceiverRuns) {
  Chan2 ch;
  std::vector<int> got;
  Exec exec;

  ASSERT_TRUE(exec.spawn(receive_n(ch, 1, got)));
  (void)exec.poll_once();

  EXPECT_TRUE(ch.try_send(5));
  EXPECT_FALSE(ch.try_receive().has_value()) << "someone else polling must not take the receiver's item";
  (void)exec.poll_once();
  EXPECT_EQ(got, (std::vector<int>{5}));
}

TEST(CoreChannelTest, SendOnAFullChannelSuspendsUntilAReceiverMakesRoom) {
  Chan2 ch;
  std::vector<int> completed;
  Exec exec;

  ASSERT_TRUE(ch.try_send(1));
  ASSERT_TRUE(ch.try_send(2));
  ASSERT_TRUE(exec.spawn(send_one(ch, 3, completed)));
  (void)exec.poll_once();
  EXPECT_TRUE(completed.empty());
  EXPECT_EQ(exec.ready_tasks(), 0u);

  EXPECT_EQ(ch.try_receive(), std::optional<int>{1});
  EXPECT_EQ(ch.size(), 2u) << "the blocked sender's value moved into the freed slot";
  EXPECT_EQ(exec.ready_tasks(), 1u);
  (void)exec.poll_once();
  EXPECT_EQ(completed, (std::vector<int>{3}));

  EXPECT_EQ(ch.try_receive(), std::optional<int>{2});
  EXPECT_EQ(ch.try_receive(), std::optional<int>{3});
}

TEST(CoreChannelTest, BlockedSendersCompleteInArrivalOrder) {
  Chan2 ch;
  std::vector<int> completed;
  Exec exec;

  ASSERT_TRUE(ch.try_send(1));
  ASSERT_TRUE(ch.try_send(2));
  ASSERT_TRUE(exec.spawn(send_one(ch, 10, completed)));
  ASSERT_TRUE(exec.spawn(send_one(ch, 20, completed)));
  (void)exec.poll_once();

  std::vector<int> received;
  while (true) {
    const auto item = ch.try_receive();
    if (!item) {
      break;
    }
    received.push_back(*item);
    (void)exec.poll_once();
  }
  EXPECT_EQ(received, (std::vector<int>{1, 2, 10, 20}));
  EXPECT_EQ(completed, (std::vector<int>{10, 20}));
}

TEST(CoreChannelTest, BlockedReceiversAreServedInArrivalOrder) {
  Chan2 ch;
  std::vector<int> got;
  Exec exec;

  ASSERT_TRUE(exec.spawn(receive_tagged(ch, got, 1)));
  ASSERT_TRUE(exec.spawn(receive_tagged(ch, got, 2)));
  (void)exec.poll_once();

  EXPECT_TRUE(ch.try_send(7));
  EXPECT_TRUE(ch.try_send(8));
  (void)exec.poll_once();
  EXPECT_EQ(got, (std::vector<int>{107, 208}));
}

TEST(CoreChannelTest, ReadyPathsDoNotSuspend) {
  Chan2 ch;
  std::vector<int> got;
  std::vector<int> completed;
  Exec exec;

  ASSERT_TRUE(ch.try_send(4));
  ASSERT_TRUE(exec.spawn(receive_n(ch, 1, got)));
  ASSERT_TRUE(exec.spawn(send_one(ch, 6, completed)));
  EXPECT_EQ(exec.poll_once(), 2u);
  EXPECT_EQ(got, (std::vector<int>{4}));
  EXPECT_EQ(completed, (std::vector<int>{6}));
  EXPECT_EQ(exec.active_tasks(), 0u);
  EXPECT_EQ(ch.try_receive(), std::optional<int>{6});
}

TEST(CoreChannelTest, ProducerAndConsumerPipelineKeepsOrderWithoutEverIdling) {
  Chan2 ch;
  std::vector<int> got;
  int sent = 0;
  Exec exec;
  int idle_calls = 0;

  ASSERT_TRUE(exec.spawn(send_n(ch, 1, 10, sent)));
  ASSERT_TRUE(exec.spawn(receive_n(ch, 10, got)));
  exec.run_until_complete([&] {
    ++idle_calls;
  });

  EXPECT_EQ(sent, 10);
  EXPECT_EQ(got, (std::vector<int>{1, 2, 3, 4, 5, 6, 7, 8, 9, 10}));
  EXPECT_EQ(idle_calls, 0) << "tasks that block on each other always leave one runnable";
  EXPECT_TRUE(ch.empty());
}

TEST(CoreChannelTest, AnIsrSendFromTheIdleHookWakesTheWaitingConsumer) {
  Chan2 ch;
  std::vector<int> got;
  Exec exec;
  int idle_calls = 0;

  ASSERT_TRUE(exec.spawn(receive_n(ch, 3, got)));
  exec.run_until_complete([&] {
    ++idle_calls;
    EXPECT_TRUE(ch.try_send(idle_calls * 11));  // The interrupt that ends the WFI.
  });

  EXPECT_EQ(idle_calls, 3);
  EXPECT_EQ(got, (std::vector<int>{11, 22, 33}));
}

TEST(CoreChannelTest, DestroyingAWaitingReceiverOrSenderUnlinksIt) {
  {
    Chan2 ch;
    std::vector<int> got;
    {
      Exec exec;
      ASSERT_TRUE(exec.spawn(receive_n(ch, 1, got)));
      (void)exec.poll_once();
    }
    EXPECT_TRUE(ch.try_send(1));
    EXPECT_EQ(ch.size(), 1u) << "no waiting receiver is left, so the item is buffered";
    EXPECT_TRUE(got.empty());
  }
  {
    Chan2 ch;
    std::vector<int> completed;
    ASSERT_TRUE(ch.try_send(1));
    ASSERT_TRUE(ch.try_send(2));
    {
      Exec exec;
      ASSERT_TRUE(exec.spawn(send_one(ch, 3, completed)));
      (void)exec.poll_once();
    }
    EXPECT_EQ(ch.try_receive(), std::optional<int>{1});
    EXPECT_EQ(ch.size(), 1u) << "the destroyed sender's value must not be moved into the buffer";
    EXPECT_TRUE(completed.empty());
  }
  EXPECT_EQ(Rt::Pool::active_slots(), 0u);
}

TEST(CoreChannelTest, StructItemsAndStaticStorageWork) {
  EXPECT_TRUE(g_static_channel.try_send(Reading{250, 1}));
  const auto got = g_static_channel.try_receive();
  ASSERT_TRUE(got.has_value());
  EXPECT_EQ(got->millivolts, 250);
  EXPECT_EQ(got->channel, 1);

  g_static_value.signal(1);
  EXPECT_EQ(g_static_value.try_take(), std::optional<int>{1});
  g_static_flags.set(2u);
  EXPECT_EQ(g_static_flags.try_wait(2u), 2u);
}
