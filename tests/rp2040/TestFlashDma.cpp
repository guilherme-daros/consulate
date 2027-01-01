#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <expected>
#include <span>
#include <vector>

#include "mmio/Ops.hpp"
#include "mmio/Register.hpp"
#include "rp2040/hal/FlashDma.hpp"

namespace {

namespace hal = rp2040::hal;
using hal::FlashReadError;

// The stream's FIFO holds words until it is read, and the order of the writes that matter is kept.
struct FifoOps : mmio::MemoryOps {
  using Xip = rp2040::regs::svd::XipCtrl<FifoOps>;
  using Dma = rp2040::regs::svd::Dma<FifoOps>;
  static inline Xip* xip = nullptr;
  static inline Dma* dma = nullptr;
  static inline unsigned waiting = 0u;
  static inline std::vector<const char*> order{};

  template <typename T>
  static T raw_read(const volatile T* addr) noexcept {
    const auto* at = static_cast<const volatile void*>(addr);
    if (at == &xip->stat) {
      return waiting == 0u ? T{2u} : T{0u};  // FIFO_EMPTY
    }
    if (at == &xip->stream_fifo && waiting > 0u) {
      --waiting;
      order.push_back("drain");
    }
    return *addr;
  }
  template <typename T>
  static void raw_write(volatile T* addr, T value) noexcept {
    const auto* at = static_cast<volatile void*>(addr);
    if (at == &xip->stream_ctr) {
      order.push_back(value == 0u ? "halt" : "go");
    } else if (at == &dma->chan_abort) {
      order.push_back("abort");
      mmio::simulate_hw_state(dma->ch3_ctrl_trig, 0u);
      return;  // reads as 0 again: the abort is done
    } else if (at == &dma->ch3_dbg_ctdreq) {
      order.push_back("requests");
    } else if (at == &dma->ch3_ctrl_trig) {
      order.push_back("dma");
    }
    *addr = value;
  }
};

using Stream = hal::FlashStream<3, FifoOps>;
using Order = std::vector<const char*>;
constexpr auto kBusy = std::uint32_t{1u} << 24u;

class FlashStreamTest : public testing::Test {
 protected:
  void SetUp() override {
    FifoOps::xip = &xip;
    FifoOps::dma = &dma;
    FifoOps::waiting = 0u;
    FifoOps::order.clear();
  }

  FifoOps::Xip xip{};
  FifoOps::Dma dma{};
  std::array<std::uint32_t, 4> block{};
};

}  // namespace

TEST_F(FlashStreamTest, StartsTheDmaAndThenTheStream) {
  auto stream = Stream{xip, dma};
  ASSERT_TRUE(stream.start(0x1234u, block).has_value());
  EXPECT_EQ(FifoOps::order, (Order{"halt", "requests", "dma", "go"}));
  EXPECT_EQ(xip.stream_addr.read(), 0x10001234u);
  EXPECT_EQ(xip.stream_ctr.read(), 4u);

  EXPECT_EQ(dma.ch3_read_addr.read(), Stream::kFifo);
  EXPECT_EQ(dma.ch3_write_addr.read(), static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(block.data())));
  EXPECT_EQ(dma.ch3_trans_count.read(), 4u);
  const auto ctrl = dma.ch3_ctrl_trig.read();
  EXPECT_EQ((ctrl >> 15u) & 0x3fu, 37u);  // DREQ_XIP_STREAM
  EXPECT_EQ((ctrl >> 2u) & 3u, 2u);       // whole words
  EXPECT_EQ((ctrl >> 4u) & 3u, 2u);       // the write address moves, the FIFO's does not
}

TEST_F(FlashStreamTest, StoppingHaltsItFirstAndEmptiesTheFifo) {
  {
    auto stream = Stream{xip, dma};
    ASSERT_TRUE(stream.start(0u, block).has_value());
    mmio::simulate_hw_state(dma.ch3_ctrl_trig, kBusy);
    EXPECT_TRUE(stream.busy());
    FifoOps::waiting = 2u;
    FifoOps::order.clear();
    // A second start ends the first.
    ASSERT_TRUE(stream.start(8u, block).has_value());
    EXPECT_EQ(FifoOps::order, (Order{"halt", "abort", "drain", "drain", "halt", "requests", "dma", "go"}));
    EXPECT_EQ(FifoOps::waiting, 0u);

    mmio::simulate_hw_state(dma.ch3_ctrl_trig, kBusy);
    FifoOps::order.clear();
  }
  EXPECT_EQ(FifoOps::order, (Order{"halt", "abort"}));  // and so does the destructor
}

// The chip has one stream for all channels.
TEST_F(FlashStreamTest, AnotherStreamCannotStartOrStopTheOneThatRuns) {
  auto running = Stream{xip, dma};
  ASSERT_TRUE(running.start(0u, block).has_value());
  mmio::simulate_hw_state(dma.ch3_ctrl_trig, dma.ch3_ctrl_trig.read() | kBusy);
  FifoOps::order.clear();
  {
    auto other = hal::FlashStream<5, FifoOps>{xip, dma};
    EXPECT_EQ(other.start(8u, block), std::unexpected(FlashReadError::Busy));
    other.stop();
  }
  EXPECT_TRUE(FifoOps::order.empty());
  EXPECT_EQ(xip.stream_ctr.read(), 4u);
  EXPECT_EQ(dma.ch5_ctrl_trig.read(), 0u);
}

// The stream has read everything from flash, and its DMA has not taken all of it.
TEST_F(FlashStreamTest, TheLastWordsOfAStreamAreNotTakenFromIt) {
  auto running = Stream{xip, dma};
  ASSERT_TRUE(running.start(0u, block).has_value());
  mmio::simulate_hw_state(dma.ch3_ctrl_trig, dma.ch3_ctrl_trig.read() | kBusy);
  mmio::simulate_hw_state(xip.stream_ctr, 0u);
  FifoOps::waiting = 1u;
  auto other = hal::FlashStream<5, FifoOps>{xip, dma};
  EXPECT_EQ(other.start(8u, block), std::unexpected(FlashReadError::Busy));
  EXPECT_EQ(FifoOps::waiting, 1u);
  mmio::simulate_hw_state(dma.ch3_ctrl_trig, dma.ch3_ctrl_trig.read() & ~kBusy);
  FifoOps::waiting = 0u;
  EXPECT_TRUE(other.start(8u, block).has_value());
}

// A stream may run on any of the twelve channels, and only their control registers say so.
TEST_F(FlashStreamTest, LooksAtTheControlRegisterOfEveryChannel) {
  const auto streaming = kBusy | (static_cast<std::uint32_t>(hal::DmaDreq::XipStream) << 15u);
  auto stream = Stream{xip, dma};
  mmio::simulate_hw_state(dma.ch11_ctrl_trig, streaming);
  EXPECT_EQ(stream.start(0u, block), std::unexpected(FlashReadError::Busy));
  mmio::simulate_hw_state(dma.ch11_ctrl_trig, 0u);
  mmio::simulate_hw_state(dma.ch1_read_addr, streaming);
  mmio::simulate_hw_state(dma.ch1_al1_ctrl, 0u);
  EXPECT_TRUE(stream.start(0u, block).has_value());
}

TEST_F(FlashStreamTest, WhatAnEarlierProgramLeftIsDropped) {
  FifoOps::waiting = 2u;
  mmio::simulate_hw_state(xip.stream_ctr, 7u);
  mmio::simulate_hw_state(dma.ch5_ctrl_trig, kBusy);  // a channel that has nothing to do with the stream
  auto stream = Stream{xip, dma};
  ASSERT_TRUE(stream.start(0u, block).has_value());
  EXPECT_EQ(FifoOps::order, (Order{"halt", "drain", "drain", "requests", "dma", "go"}));
}

TEST_F(FlashStreamTest, WhatIsNotInFlashOrNotWholeWordsIsRefusedAndTouchesNothing) {
  auto stream = Stream{xip, dma};
  const auto refused = [](FlashReadError error) {
    return std::expected<void, FlashReadError>{std::unexpected{error}};
  };
  EXPECT_EQ(stream.start(2u, block), refused(FlashReadError::UnalignedOffset));
  EXPECT_EQ(stream.start(0u, {}), refused(FlashReadError::Empty));
  EXPECT_EQ(stream.start(hal::kFlashSizeBytes, block), refused(FlashReadError::OutOfBounds));
  EXPECT_EQ(stream.start(hal::kFlashSizeBytes - 12u, block), refused(FlashReadError::OutOfBounds));
  EXPECT_EQ(stream.start(0xfffffffcu, block), refused(FlashReadError::OutOfBounds));
  EXPECT_TRUE(FifoOps::order.empty());
  EXPECT_TRUE(stream.start(hal::kFlashSizeBytes - 16u, block).has_value());
}

TEST(FlashDmaTest, ABulkReadIsNoLongerThanTheSsiCanCount) {
  using hal::flash_detail::check_read;
  constexpr auto kMost = hal::kFlashBulkMaxWords;
  static_assert(kMost == 65536u);  // CTRLR1 has 16 bits, for one less
  static_assert(!check_read(0u, kMost, kMost).has_value());
  static_assert(check_read(0u, kMost + 1u, kMost) == FlashReadError::TooLong);
  SUCCEED();
}
