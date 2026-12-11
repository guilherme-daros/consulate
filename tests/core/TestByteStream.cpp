#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "consulate/async/Async.hpp"
#include "consulate/async/ByteStream.hpp"

using namespace consulate;

namespace {

// Fake CDC: a bounded TX FIFO the "host" drains on demand, and an RX queue the "host" fills.
struct FakeLink {
  std::deque<std::uint8_t> rx;
  std::vector<std::uint8_t> tx_fifo;
  std::vector<std::uint8_t> wire;
  std::size_t tx_capacity = 4;
  bool is_connected = true;
  int flushes = 0;

  [[nodiscard]] std::optional<std::uint8_t> read_byte() noexcept {
    if (rx.empty()) {
      return std::nullopt;
    }
    const auto value = rx.front();
    rx.pop_front();
    return value;
  }

  [[nodiscard]] std::size_t write(std::span<const std::byte> data) noexcept {
    const auto taken = std::min(data.size(), tx_capacity - tx_fifo.size());
    for (std::size_t i = 0; i < taken; ++i) {
      tx_fifo.push_back(static_cast<std::uint8_t>(data[i]));
    }
    return taken;
  }

  void flush() noexcept { ++flushes; }
  [[nodiscard]] bool connected() const noexcept { return is_connected; }

  // The host consumed the packet: what was queued is now on the wire and the FIFO has room again.
  void host_drains() {
    wire.insert(wire.end(), tx_fifo.begin(), tx_fifo.end());
    tx_fifo.clear();
  }

  [[nodiscard]] std::string wire_text() const { return {wire.begin(), wire.end()}; }
};

static_assert(async::ByteStreamBackend<FakeLink>);

enum class Pools { Stream };

using Rt = async::Runtime<4, 256, Pools::Stream>;
using Task = Rt::Task;
using Exec = Rt::Executor;
using Stream = async::ByteStream<FakeLink>;

Task read_into(Stream& s, std::vector<int>& got, int tag) { got.push_back(tag * 1000 + co_await s.read_byte()); }

Task write_text(Stream& s, std::string_view text, std::vector<int>& done, int tag) {
  co_await s.write(text);
  done.push_back(tag);
}

Task wait_connection(Stream& s, std::vector<bool>& states) { states.push_back(co_await s.connection_changed()); }

Task service_loop(Stream& s, int& pumps) {
  while (true) {
    co_await s.events();
    ++pumps;
  }
}

Task echo(Stream& s) {
  while (true) {
    const auto byte = static_cast<std::byte>(co_await s.read_byte());
    co_await s.write(std::span{&byte, 1});
  }
}

}  // namespace

TEST(CoreByteStreamTest, ABufferedByteIsReadWithoutSuspending) {
  FakeLink link;
  Stream stream{link};
  Exec exec;
  std::vector<int> got;

  link.rx.push_back(7);
  ASSERT_TRUE(exec.spawn(read_into(stream, got, 0)));
  EXPECT_EQ(exec.poll_once(), 1u);
  EXPECT_EQ(got, (std::vector<int>{7}));
  EXPECT_EQ(exec.active_tasks(), 0u);
}

TEST(CoreByteStreamTest, ReadSuspendsUntilTheDriverReportsData) {
  FakeLink link;
  Stream stream{link};
  Exec exec;
  std::vector<int> got;

  ASSERT_TRUE(exec.spawn(read_into(stream, got, 0)));
  (void)exec.poll_once();
  EXPECT_EQ(exec.ready_tasks(), 0u);

  link.rx.push_back(42);
  EXPECT_EQ(exec.ready_tasks(), 0u) << "data alone does not wake anyone; the driver callback does";
  stream.on_readable();
  EXPECT_EQ(exec.ready_tasks(), 1u);
  (void)exec.poll_once();
  EXPECT_EQ(got, (std::vector<int>{42}));
}

TEST(CoreByteStreamTest, WaitingReadersAreServedInArrivalOrderFromOneCallback) {
  FakeLink link;
  Stream stream{link};
  Exec exec;
  std::vector<int> got;

  ASSERT_TRUE(exec.spawn(read_into(stream, got, 1)));
  ASSERT_TRUE(exec.spawn(read_into(stream, got, 2)));
  (void)exec.poll_once();

  link.rx = {10, 20, 30};
  stream.on_readable();
  (void)exec.poll_once();
  EXPECT_EQ(got, (std::vector<int>{1010, 2020}));
  EXPECT_EQ(link.rx.size(), 1u) << "the third byte stays in the driver FIFO";
}

TEST(CoreByteStreamTest, AByteHandedToAWaitingReaderCannotBeStolen) {
  FakeLink link;
  Stream stream{link};
  Exec exec;
  std::vector<int> got;

  ASSERT_TRUE(exec.spawn(read_into(stream, got, 0)));
  (void)exec.poll_once();

  link.rx.push_back(5);
  stream.on_readable();
  EXPECT_FALSE(link.read_byte().has_value()) << "already delivered to the waiting reader";
  (void)exec.poll_once();
  EXPECT_EQ(got, (std::vector<int>{5}));
}

TEST(CoreByteStreamTest, ALateReaderDoesNotJumpAheadOfAnEarlierWaitingOne) {
  FakeLink link;
  Stream stream{link};
  Exec exec;
  std::vector<int> got;

  ASSERT_TRUE(exec.spawn(read_into(stream, got, 1)));
  (void)exec.poll_once();

  link.rx.push_back(9);  // Arrived, but the driver has not called back yet.
  ASSERT_TRUE(exec.spawn(read_into(stream, got, 2)));
  (void)exec.poll_once();
  EXPECT_TRUE(got.empty()) << "the new reader must queue behind the waiting one";

  stream.on_readable();
  (void)exec.poll_once();
  EXPECT_EQ(got, (std::vector<int>{1009}));
}

TEST(CoreByteStreamTest, WriteThatFitsCompletesAtOnceAndFlushes) {
  FakeLink link;
  Stream stream{link};
  Exec exec;
  std::vector<int> done;

  ASSERT_TRUE(exec.spawn(write_text(stream, "abc", done, 1)));
  EXPECT_EQ(exec.poll_once(), 1u);
  EXPECT_EQ(done, (std::vector<int>{1}));
  EXPECT_GE(link.flushes, 1);
  link.host_drains();
  EXPECT_EQ(link.wire_text(), "abc");
}

TEST(CoreByteStreamTest, ALargeWriteWaitsForTheFifoToDrainAndFinishesInOrder) {
  FakeLink link;  // capacity 4
  Stream stream{link};
  Exec exec;
  std::vector<int> done;

  ASSERT_TRUE(exec.spawn(write_text(stream, "0123456789", done, 1)));
  (void)exec.poll_once();
  EXPECT_TRUE(done.empty());
  EXPECT_EQ(exec.ready_tasks(), 0u);

  link.host_drains();
  stream.on_writable();  // Refills with "4567".
  EXPECT_TRUE(done.empty());
  EXPECT_EQ(exec.ready_tasks(), 0u);

  link.host_drains();
  stream.on_writable();  // Last two bytes: now it is done.
  EXPECT_EQ(exec.ready_tasks(), 1u);
  (void)exec.poll_once();
  EXPECT_EQ(done, (std::vector<int>{1}));

  link.host_drains();
  EXPECT_EQ(link.wire_text(), "0123456789");
}

TEST(CoreByteStreamTest, TwoWritersNeverInterleave) {
  FakeLink link;
  Stream stream{link};
  Exec exec;
  std::vector<int> done;

  ASSERT_TRUE(exec.spawn(write_text(stream, "AAAAAA", done, 1)));
  ASSERT_TRUE(exec.spawn(write_text(stream, "BBBBBB", done, 2)));
  (void)exec.poll_once();

  for (int i = 0; i < 6 && done.size() < 2; ++i) {
    link.host_drains();
    stream.on_writable();
    (void)exec.poll_once();
  }
  link.host_drains();
  EXPECT_EQ(done, (std::vector<int>{1, 2}));
  EXPECT_EQ(link.wire_text(), "AAAAAABBBBBB");
}

TEST(CoreByteStreamTest, WritingWhileNotConnectedDropsTheDataInsteadOfBlocking) {
  FakeLink link;
  link.is_connected = false;
  Stream stream{link};
  Exec exec;
  std::vector<int> done;

  ASSERT_TRUE(exec.spawn(write_text(stream, "hello", done, 1)));
  EXPECT_EQ(exec.poll_once(), 1u);
  EXPECT_EQ(done, (std::vector<int>{1}));
  EXPECT_TRUE(link.tx_fifo.empty());
}

TEST(CoreByteStreamTest, DisconnectReleasesAWriterThatWasWaitingForRoom) {
  FakeLink link;
  Stream stream{link};
  Exec exec;
  std::vector<int> done;

  ASSERT_TRUE(exec.spawn(write_text(stream, "0123456789", done, 1)));
  (void)exec.poll_once();
  ASSERT_TRUE(done.empty());

  link.is_connected = false;  // The terminal was closed.
  stream.on_connection_changed();
  (void)exec.poll_once();
  EXPECT_EQ(done, (std::vector<int>{1}));
  EXPECT_EQ(exec.active_tasks(), 0u);
}

TEST(CoreByteStreamTest, ConnectionChangedResumesWithTheCurrentStateAndLatchesWhenNobodyWaits) {
  FakeLink link;
  link.is_connected = false;
  Stream stream{link};
  Exec exec;
  std::vector<bool> states;

  ASSERT_TRUE(exec.spawn(wait_connection(stream, states)));
  (void)exec.poll_once();
  EXPECT_TRUE(states.empty());

  link.is_connected = true;
  stream.on_connection_changed();
  (void)exec.poll_once();
  EXPECT_EQ(states, (std::vector<bool>{true}));

  link.is_connected = false;
  stream.on_connection_changed();  // Nobody waiting: latched.
  ASSERT_TRUE(exec.spawn(wait_connection(stream, states)));
  (void)exec.poll_once();
  EXPECT_EQ(states, (std::vector<bool>{true, false}));
}

TEST(CoreByteStreamTest, OnEventWakesTheServiceLoopAndCoalescesBursts) {
  FakeLink link;
  Stream stream{link};
  Exec exec;
  int pumps = 0;

  ASSERT_TRUE(exec.spawn(service_loop(stream, pumps)));
  (void)exec.poll_once();
  EXPECT_EQ(pumps, 0);

  stream.on_event();  // Called from the USB ISR.
  (void)exec.poll_once();
  EXPECT_EQ(pumps, 1);
  EXPECT_EQ(exec.ready_tasks(), 0u);

  stream.on_event();
  stream.on_event();
  stream.on_event();
  (void)exec.poll_once();
  EXPECT_EQ(pumps, 3) << "one wake for the waiter, one latched event consumed by the next await";
}

TEST(CoreByteStreamTest, DestroyingWaitingTasksUnlinksThemFromTheStream) {
  FakeLink link;
  Stream stream{link};
  std::vector<int> got;
  std::vector<int> done;
  {
    Exec exec;
    ASSERT_TRUE(exec.spawn(read_into(stream, got, 0)));
    ASSERT_TRUE(exec.spawn(write_text(stream, "0123456789", done, 1)));
    (void)exec.poll_once();
  }

  link.rx.push_back(1);
  stream.on_readable();
  link.host_drains();
  stream.on_writable();
  EXPECT_EQ(link.rx.size(), 1u) << "no reader is left, so the byte stays buffered";
  EXPECT_TRUE(got.empty());
  EXPECT_TRUE(done.empty());
  EXPECT_EQ(Rt::Pool::active_slots(), 0u);
}

TEST(CoreByteStreamTest, AnEchoTaskRunsEntirelyOnDriverCallbacks) {
  FakeLink link;
  Stream stream{link};
  Exec exec;

  ASSERT_TRUE(exec.spawn(echo(stream)));
  (void)exec.poll_once();

  for (const char ch : std::string_view{"hi!"}) {
    link.rx.push_back(static_cast<std::uint8_t>(ch));
    stream.on_readable();
    while (exec.poll_once() > 0u) {
    }
    link.host_drains();
    stream.on_writable();
    while (exec.poll_once() > 0u) {
    }
  }
  EXPECT_EQ(link.wire_text(), "hi!");
  EXPECT_EQ(exec.ready_tasks(), 0u) << "the task is parked on read_byte(), not spinning";
}
