#include <gtest/gtest.h>

#include <array>
#include <cstdint>

#include "mmio/AtomicOps.hpp"
#include "mmio/Register.hpp"
#include "rp2040/hal/I2s.hpp"

namespace {

using SimOps = mmio::SimulatedRp2040AtomicOps;
using rp2040::hal::I2sDirection;
using Audio = rp2040::hal::I2s<0, 0, 20, 21, 2, 4, SimOps>;

struct Bus {
  rp2040::regs::svd::Pio<SimOps> pio{};
  rp2040::regs::svd::Dma<SimOps> dma{};
  rp2040::regs::svd::IoBank0<SimOps> io{};
  rp2040::regs::svd::PadsBank0<SimOps> pads{};
  rp2040::regs::svd::Sio<SimOps> sio{};
  Audio audio{pio, dma, io, pads, sio};

  // What the DMA does when the channels of `mask` finish.
  void finish(std::uint32_t mask) {
    mmio::simulate_hw_state(dma.ints0, mask);
    audio.handle_irq();
    mmio::simulate_hw_state(dma.ints0, 0u);
  }
};

rp2040::hal::I2sBuffers<8> g_buffers;

std::uint32_t low32(const void* p) { return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(p)); }

template <typename Reg>
std::uint32_t raw(const Reg& reg) {
  return *reinterpret_cast<const volatile std::uint32_t*>(&reg);
}

constexpr unsigned chain_to(std::uint32_t ctrl) { return (ctrl >> 11u) & 0xfu; }
constexpr unsigned ring_size(std::uint32_t ctrl) { return (ctrl >> 6u) & 0xfu; }
constexpr unsigned dreq(std::uint32_t ctrl) { return (ctrl >> 15u) & 0x3fu; }

}  // namespace

TEST(Rp2040I2sTest, ClocksKeepMasterClockAnExactMultiple) {
  constexpr auto c16 = rp2040::hal::i2s_clocks(125'000'000u, 48'000u, 16u);
  static_assert(c16.has_value());
  static_assert(c16->mclk_q8 == 1302u);  // 125 MHz * 256 / (512 * 48 kHz)
  static_assert(c16->data_q8 == 4u * c16->mclk_q8);
  static_assert(c16->actual_rate == 48'003u);
  constexpr auto c24 = rp2040::hal::i2s_clocks(125'000'000u, 48'000u, 24u);
  static_assert(c24->data_q8 == 2u * c24->mclk_q8);
  static_assert(c24->actual_rate == 48'003u);
  static_assert(!rp2040::hal::i2s_clocks(125'000'000u, 48'000u, 20u).has_value());
  static_assert(!rp2040::hal::i2s_clocks(125'000'000u, 0u, 16u).has_value());
  static_assert(!rp2040::hal::i2s_clocks(125'000'000u, 1'000'000u, 16u).has_value());  // faster than clk_sys allows
}

TEST(Rp2040I2sTest, LongerSlotsOnlyChangeTheBitCounts) {
  constexpr auto code = rp2040::hal::i2s_detail::with_slot_bits(pio_programs::kI2sDuplexInstructions, 32u);
  auto changed = 0u;
  for (auto i = 0u; i < code.size(); ++i) {
    if (code[i] != pio_programs::kI2sDuplexInstructions[i]) {
      EXPECT_EQ(code[i] & 0x1fu, 30u);
      EXPECT_EQ(code[i] & ~0x1fu, pio_programs::kI2sDuplexInstructions[i] & ~0x1fu);
      ++changed;
    }
  }
  EXPECT_EQ(changed, 2u);
}

TEST(Rp2040I2sTest, DuplexStartChainsTwoRingedChannelsEachWay) {
  Bus bus;
  ASSERT_TRUE(bus.audio.init().has_value());
  EXPECT_EQ(raw(bus.pio.ctrl) & 1u, 0u);  // not running yet
  bus.audio.start(g_buffers);

  // Transmit on channels 4 and 5: memory to the TX FIFO, ringed on the 32-byte block.
  EXPECT_EQ(bus.dma.ch4_read_addr.read(), low32(g_buffers.tx[0].words.data()));
  EXPECT_EQ(bus.dma.ch5_read_addr.read(), low32(g_buffers.tx[1].words.data()));
  EXPECT_EQ(bus.dma.ch4_write_addr.read(), low32(&bus.pio.txf0));
  EXPECT_EQ(chain_to(bus.dma.ch4_al1_ctrl.read()), 5u);
  EXPECT_EQ(chain_to(bus.dma.ch5_al1_ctrl.read()), 4u);
  EXPECT_EQ(ring_size(bus.dma.ch4_al1_ctrl.read()), 5u);
  EXPECT_EQ(bus.dma.ch4_al1_ctrl.read() & (1u << 10u), 0u);  // ring on the read side
  EXPECT_EQ(dreq(bus.dma.ch4_al1_ctrl.read()), 0u);          // PIO0 TX0

  // Receive on channels 6 and 7.
  EXPECT_EQ(bus.dma.ch6_write_addr.read(), low32(g_buffers.rx[0].words.data()));
  EXPECT_EQ(bus.dma.ch7_write_addr.read(), low32(g_buffers.rx[1].words.data()));
  EXPECT_EQ(bus.dma.ch6_read_addr.read(), low32(&bus.pio.rxf0));
  EXPECT_EQ(chain_to(bus.dma.ch6_al1_ctrl.read()), 7u);
  EXPECT_NE(bus.dma.ch6_al1_ctrl.read() & (1u << 10u), 0u);  // ring on the write side
  EXPECT_EQ(dreq(bus.dma.ch6_al1_ctrl.read()), 4u);          // PIO0 RX0

  EXPECT_EQ(bus.dma.inte0.read(), 0xc0u);  // only the receive channels report
  EXPECT_EQ(raw(bus.pio.ctrl) & 1u, 1u);

  bus.audio.stop();
  EXPECT_EQ(raw(bus.pio.ctrl) & 1u, 0u);
  EXPECT_EQ(bus.dma.inte0.read(), 0u);
  EXPECT_EQ(bus.dma.ch6_al1_ctrl.read() & 1u, 0u);
}

TEST(Rp2040I2sTest, StartClearsLeftoverDmaRequests) {
  Bus bus;
  ASSERT_TRUE(bus.audio.init().has_value());
  mmio::simulate_hw_state(bus.dma.ch4_dbg_ctdreq, 0x3fu);
  mmio::simulate_hw_state(bus.dma.ch5_dbg_ctdreq, 0x3fu);
  mmio::simulate_hw_state(bus.dma.ch6_dbg_ctdreq, 0x3fu);
  mmio::simulate_hw_state(bus.dma.ch7_dbg_ctdreq, 0x3fu);
  mmio::simulate_hw_state(bus.dma.ch3_dbg_ctdreq, 0x3fu);
  bus.audio.start(g_buffers);
  // The simulation stores what was written; on the chip any write zeroes the counter.
  EXPECT_EQ(raw(bus.dma.ch4_dbg_ctdreq), 1u);
  EXPECT_EQ(raw(bus.dma.ch5_dbg_ctdreq), 1u);
  EXPECT_EQ(raw(bus.dma.ch6_dbg_ctdreq), 1u);
  EXPECT_EQ(raw(bus.dma.ch7_dbg_ctdreq), 1u);
  EXPECT_EQ(raw(bus.dma.ch3_dbg_ctdreq), 0x3fu);  // not one of this stream's channels
}

TEST(Rp2040I2sTest, OneDirectionUsesItsOwnChannelsAndProgram) {
  Bus bus;
  ASSERT_TRUE(bus.audio.init({.direction = I2sDirection::Transmit}).has_value());
  bus.audio.start(g_buffers);
  EXPECT_EQ(raw(bus.pio.instr_mem0), pio_programs::kI2sTxInstructions[0]);
  EXPECT_EQ(bus.dma.inte0.read(), 0x30u);
  EXPECT_EQ(bus.dma.ch6_al1_ctrl.read(), 0u);

  bus.finish(1u << 4u);
  const auto half = bus.audio.take();
  ASSERT_TRUE(half.has_value());
  EXPECT_TRUE(half->in.empty());
  EXPECT_EQ(half->out.data(), g_buffers.tx[0].words.data());
}

TEST(Rp2040I2sTest, FinishedHalvesAreHandedOutOnceAndLateOnesCounted) {
  Bus bus;
  ASSERT_TRUE(bus.audio.init().has_value());
  bus.audio.start(g_buffers);
  EXPECT_FALSE(bus.audio.take().has_value());

  bus.finish(1u << 6u);
  auto half = bus.audio.take();
  ASSERT_TRUE(half.has_value());
  EXPECT_EQ(half->in.data(), g_buffers.rx[0].words.data());
  EXPECT_EQ(half->out.data(), g_buffers.tx[0].words.data());
  EXPECT_FALSE(bus.audio.take().has_value());
  bus.audio.release();

  bus.finish(1u << 7u);
  half = bus.audio.take();
  ASSERT_TRUE(half.has_value());
  EXPECT_EQ(half->in.data(), g_buffers.rx[1].words.data());
  EXPECT_EQ(bus.audio.missed_blocks(), 0u);

  bus.finish(1u << 6u);  // the last one is still held
  EXPECT_EQ(bus.audio.missed_blocks(), 1u);
  bus.audio.release();
  bus.finish(1u << 7u);  // the one before was never taken
  EXPECT_EQ(bus.audio.missed_blocks(), 2u);
}

TEST(Rp2040I2sTest, MasterClockRunsOnItsOwnStateMachine) {
  Bus bus;
  auto mclk = rp2040::hal::I2sMasterClock<0, 1, 22, SimOps>{bus.pio, bus.io, bus.pads, bus.sio};
  ASSERT_TRUE(mclk.start().has_value());
  EXPECT_EQ(raw(bus.pio.instr_mem16), 0xe001u);
  EXPECT_EQ(raw(bus.pio.sm1_clkdiv), (5u << 16u) | (22u << 8u));  // 1302 / 256
  EXPECT_EQ(raw(bus.pio.ctrl) & 2u, 2u);
}
