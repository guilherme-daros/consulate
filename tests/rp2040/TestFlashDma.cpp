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
using hal::FlashError;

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
  EXPECT_EQ(FifoOps::order, (Order{"halt", "dma", "go"}));
  EXPECT_EQ(xip.stream_addr.read(), 0x10001234u);
  EXPECT_EQ(xip.stream_ctr.read(), 4u);

  EXPECT_EQ(dma.ch3_read_addr.read(), Stream::kFifo);
  EXPECT_EQ(dma.ch3_trans_count.read(), 4u);
  const auto ctrl = dma.ch3_ctrl_trig.read();
  EXPECT_EQ((ctrl >> 15u) & 0x3fu, 37u);  // DREQ_XIP_STREAM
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
    EXPECT_EQ(FifoOps::order, (Order{"halt", "abort", "dma", "go"}));
    EXPECT_EQ(FifoOps::waiting, 0u);

    mmio::simulate_hw_state(dma.ch3_ctrl_trig, kBusy);
    FifoOps::order.clear();
  }
  EXPECT_EQ(FifoOps::order, (Order{"halt", "abort"}));  // and so does the destructor
}

TEST_F(FlashStreamTest, WhatIsNotInFlashOrNotWholeWordsIsRefusedAndTouchesNothing) {
  auto stream = Stream{xip, dma};
  const auto refused = [](FlashError error) { return std::expected<void, FlashError>{std::unexpected{error}}; };
  EXPECT_EQ(stream.start(2u, block), refused(FlashError::UnalignedOffset));
  EXPECT_EQ(stream.start(0u, {}), refused(FlashError::OutOfBounds));
  EXPECT_EQ(stream.start(hal::kFlashSizeBytes, block), refused(FlashError::OutOfBounds));
  EXPECT_EQ(stream.start(hal::kFlashSizeBytes - 12u, block), refused(FlashError::OutOfBounds));
  EXPECT_EQ(stream.start(0xfffffffcu, block), refused(FlashError::OutOfBounds));
  EXPECT_TRUE(FifoOps::order.empty());
  EXPECT_TRUE(stream.start(hal::kFlashSizeBytes - 16u, block).has_value());
}

TEST(FlashDmaTest, ABulkReadIsNoLongerThanTheSsiCanCount) {
  using hal::flash_detail::check_read;
  static_assert(!check_read(0u, hal::kFlashBulkMaxWords, hal::kFlashBulkMaxWords).has_value());
  static_assert(check_read(0u, hal::kFlashBulkMaxWords + 1u, hal::kFlashBulkMaxWords) == FlashError::OutOfBounds);
  SUCCEED();
}
