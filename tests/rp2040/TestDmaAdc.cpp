#include <gtest/gtest.h>

#include <cstdint>

#include "mmio/AtomicOps.hpp"
#include "mmio/ExpectTrap.hpp"
#include "mmio/Register.hpp"
#include "rp2040/hal/Adc.hpp"
#include "rp2040/hal/Dma.hpp"

namespace {

using SimOps = mmio::SimulatedRp2040AtomicOps;
using SimDma = rp2040::regs::svd::Dma<SimOps>;
using SimAdc = rp2040::regs::svd::Adc<SimOps>;

std::uint32_t low32(const void* p) { return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(p)); }

// CTRL fields, RP2040 datasheet 2.5.7.
constexpr std::uint32_t ring_size(std::uint32_t ctrl) { return (ctrl >> 6u) & 0xfu; }
constexpr bool ring_on_write(std::uint32_t ctrl) { return (ctrl & (1u << 10u)) != 0u; }
constexpr bool sniffed(std::uint32_t ctrl) { return (ctrl & (1u << 23u)) != 0u; }

}  // namespace

TEST(Rp2040DmaTest, RingAndSniffBitsReachCtrl) {
  SimDma regs{};
  auto dma = rp2040::hal::DmaChannel<2, SimOps>{regs};
  auto cfg = rp2040::hal::DmaChannel<2, SimOps>::default_config();
  dma.configure(cfg);
  EXPECT_EQ(ring_size(regs.ch2_al1_ctrl.read()), 0u);
  EXPECT_FALSE(sniffed(regs.ch2_al1_ctrl.read()));

  cfg.ring_bits = 5u;
  cfg.ring_write = true;
  cfg.sniff = true;
  dma.configure(cfg);
  EXPECT_EQ(ring_size(regs.ch2_al1_ctrl.read()), 5u);
  EXPECT_TRUE(ring_on_write(regs.ch2_al1_ctrl.read()));
  EXPECT_TRUE(sniffed(regs.ch2_al1_ctrl.read()));

  const auto enabled = regs.ch2_al1_ctrl.read();
  dma.disable();
  EXPECT_EQ(regs.ch2_al1_ctrl.read(), enabled & ~1u);  // only EN goes
}

TEST(Rp2040DmaTest, EachIrqLineHasItsOwnEnableAndStatus) {
  SimDma regs{};
  auto dma = rp2040::hal::DmaChannel<5, SimOps>{regs};

  dma.set_irq_enabled<0>(true);
  dma.set_irq_enabled<1>(true);
  dma.set_irq_enabled<0>(false);
  EXPECT_EQ(regs.inte0.read(), 0u);
  EXPECT_EQ(regs.inte1.read(), 1u << 5u);

  mmio::simulate_hw_state(regs.ints1, 1u << 5u);
  EXPECT_FALSE(dma.irq_pending<0>());
  EXPECT_TRUE(dma.irq_pending<1>());

  mmio::simulate_hw_state(regs.ints0, 0xffffu);
  dma.clear_irq<0>();  // write-1-to-clear: only this channel's bit is written
  EXPECT_EQ(regs.ints0.read(), 1u << 5u);
}

TEST(Rp2040DmaTest, ReadAddrTriggerRegisterIsTheLastWordOfTheChannel) {
  SimDma regs{};
  const auto dma = rp2040::hal::DmaChannel<1, SimOps>{regs};
  EXPECT_EQ(dma.read_addr_trigger_reg(), reinterpret_cast<std::uintptr_t>(&regs.ch1_al3_read_addr_trig));
}

TEST(Rp2040DmaTest, SnifferPresetsProgramControlAndSeed) {
  SimDma regs{};
  auto sniffer = rp2040::hal::DmaSniffer<SimOps>{regs};

  sniffer.enable_crc32(3u);
  // EN | DMACH=3 | CALC=CRC32R | OUT_REV | OUT_INV
  EXPECT_EQ(regs.sniff_ctrl.read(), 1u | (3u << 1u) | (1u << 5u) | (1u << 10u) | (1u << 11u));
  EXPECT_EQ(regs.sniff_data.read(), 0xffffffffu);

  sniffer.enable_crc16_ccitt(0u);
  EXPECT_EQ(regs.sniff_ctrl.read(), 1u | (2u << 5u));
  EXPECT_EQ(regs.sniff_data.read(), 0xffffu);

  sniffer.enable_sum(11u);
  EXPECT_EQ(regs.sniff_ctrl.read(), 1u | (11u << 1u) | (0xfu << 5u));
  EXPECT_EQ(sniffer.result(), 0u);

  sniffer.disable();
  EXPECT_EQ(regs.sniff_ctrl.read(), 0u);
}

TEST(Rp2040DmaDeathTest, SettingsTooLargeForTheirFieldTrap) {
  using Dma = rp2040::hal::DmaChannel<2, SimOps>;
  SimDma regs{};
  auto dma = Dma{regs};
  auto chain = Dma::default_config();
  chain.chain_to = 16u;
  EXPECT_TRAP(dma.configure(chain));
  auto ring = Dma::default_config();
  ring.ring_bits = 16u;
  EXPECT_TRAP(dma.configure(ring));
  auto sniffer = rp2040::hal::DmaSniffer<SimOps>{regs};
  EXPECT_TRAP(sniffer.enable_crc32(16u));
}

TEST(Rp2040AdcDeathTest, SettingsTooLargeForTheirFieldTrap) {
  SimAdc regs{};
  auto adc = rp2040::hal::Adc<SimOps>{regs};
  EXPECT_TRAP(adc.enable_fifo({.threshold = 16u}));
  EXPECT_TRAP(adc.set_round_robin(0x20u));
}

TEST(Rp2040AdcTest, SampleRateDividers) {
  using rp2040::hal::adc_divider_for_rate;
  // Period is 1 + INT + FRAC/256 cycles of 48 MHz.
  static_assert(adc_divider_for_rate(1'000u).integer == 47'999u);
  static_assert(adc_divider_for_rate(1'000u).frac == 0u);
  static_assert(adc_divider_for_rate(10'000u).integer == 4'799u);
  static_assert(adc_divider_for_rate(48'000u).integer == 999u);
  static_assert(adc_divider_for_rate(44'100u).integer == 1'087u);  // 1088.435 cycles
  static_assert(adc_divider_for_rate(44'100u).frac == 111u);
  static_assert(adc_divider_for_rate(500'000u).integer == 0u);
  static_assert(adc_divider_for_rate(1u).integer == 0xffffu);  // slower than the divider reaches
  static_assert(adc_divider_for_rate(0u).integer == 0xffffu);
}

TEST(Rp2040AdcTest, FifoFreeRunningAndRoundRobin) {
  SimAdc regs{};
  auto adc = rp2040::hal::Adc<SimOps>{regs};

  adc.enable_fifo({.shift_8bit = true, .threshold = 4u});
  // EN | SHIFT | DREQ_EN | UNDER | OVER (written to clear) | THRESH=4
  EXPECT_EQ(regs.fcs.read(), 1u | 2u | 8u | (1u << 10u) | (1u << 11u) | (4u << 24u));
  adc.disable_fifo();
  EXPECT_EQ(regs.fcs.read(), 0u);

  mmio::simulate_hw_state(regs.fcs, (7u << 16u) | (1u << 11u));
  EXPECT_EQ(adc.fifo_level(), 7u);
  EXPECT_TRUE(adc.fifo_overflowed());

  adc.set_clkdiv({.integer = 999u, .frac = 3u});
  EXPECT_EQ(regs.div.read(), (999u << 8u) | 3u);

  adc.set_round_robin(0x11u);
  adc.run_free_running(true);
  EXPECT_EQ(regs.cs.read(), (0x11u << 16u) | (1u << 3u));
  adc.run_free_running(false);
  EXPECT_EQ(regs.cs.read(), 0x11u << 16u);

  EXPECT_EQ(static_cast<std::uint32_t>(adc.fifo_data_addr()), low32(&regs.fifo));
}
