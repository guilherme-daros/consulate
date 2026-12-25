#include <gtest/gtest.h>

#include <array>
#include <csignal>
#include <cstdint>

#include "mmio/AtomicOps.hpp"
#include "rp2040/hal/Pio.hpp"

namespace {

using SimOps = mmio::SimulatedRp2040AtomicOps;
using SimPio = rp2040::regs::svd::Pio<SimOps>;

template <typename Reg>
std::uint32_t raw(const Reg& reg) {
  return *reinterpret_cast<const volatile std::uint32_t*>(&reg);
}

}  // namespace

TEST(Rp2040PioTest, LoadingRelocatesJumpsOnly) {
  SimPio regs{};
  auto pio = rp2040::hal::PioBlock<0, SimOps>{regs};
  // jmp 0, set pins 1, jmp x-- 1
  constexpr auto kCode = std::array<std::uint16_t, 3>{0x0000u, 0xe001u, 0x0041u};
  ASSERT_TRUE(pio.load_program({.instructions = kCode}, 5u).has_value());
  EXPECT_EQ(raw(regs.instr_mem5), 0x0005u);
  EXPECT_EQ(raw(regs.instr_mem6), 0xe001u);
  EXPECT_EQ(raw(regs.instr_mem7), 0x0046u);
}

TEST(Rp2040PioTest, AProgramWithAnOriginLoadsOnlyThere) {
  SimPio regs{};
  auto pio = rp2040::hal::PioBlock<0, SimOps>{regs};
  constexpr auto kCode = std::array<std::uint16_t, 1>{0xa042u};
  EXPECT_FALSE(pio.load_program({.instructions = kCode, .origin = 3}, 0u).has_value());
  EXPECT_TRUE(pio.load_program({.instructions = kCode, .origin = 3}, 3u).has_value());
}

TEST(Rp2040PioTest, ProgramConfigCarriesWrapAndSideSet) {
  static constexpr auto kCode = std::array<std::uint16_t, 4>{};
  constexpr auto cfg = rp2040::hal::pio_program_config(
      {.instructions = kCode, .wrap_target = 1u, .wrap = 3u, .sideset_bits = 2u, .sideset_optional = true}, 8u);
  static_assert(cfg.wrap_bottom == 9u);
  static_assert(cfg.wrap_top == 11u);
  static_assert(cfg.sideset_count == 3u);  // the enable bit counts
  static_assert(cfg.sideset_optional);
}

TEST(Rp2040PioTest, ClockDivider) {
  using rp2040::hal::pio_divider_for_hz;
  static_assert(pio_divider_for_hz(125'000'000u, 8'000'000u).integer == 15u);
  static_assert(pio_divider_for_hz(125'000'000u, 8'000'000u).frac == 160u);  // 0.625
  static_assert(pio_divider_for_hz(125'000'000u, 200'000'000u).integer == 1u);
  static_assert(pio_divider_for_hz(125'000'000u, 1u).integer == 0xffffu);
}

TEST(Rp2040PioTest, ConfigureWritesExecShiftAndPinControl) {
  SimPio regs{};
  auto sm = rp2040::hal::PioStateMachine<0, 1, SimOps>{regs};
  sm.configure({.wrap_top = 7u,
                .sideset_base = 3u,
                .sideset_count = 2u,
                .sideset_optional = true,
                .sideset_pindirs = true,
                .jmp_pin = 9u,
                .fifo_join = rp2040::hal::PioFifoJoin::TxOnly});
  EXPECT_EQ(raw(regs.sm1_execctrl), (7u << 12u) | (9u << 24u) | (1u << 29u) | (1u << 30u));
  EXPECT_NE(raw(regs.sm1_shiftctrl) & (1u << 30u), 0u);  // FJOIN_TX
  EXPECT_EQ(raw(regs.sm1_shiftctrl) & (1u << 31u), 0u);  // FJOIN_RX restored after clearing the FIFOs
  EXPECT_EQ(raw(regs.sm1_pinctrl), (3u << 10u) | (2u << 29u));
}

// The hardware writes a threshold of 32 bits as 0.
TEST(Rp2040PioTest, ShiftThresholdsOfUpTo32Bits) {
  using Shift = SimPio::Sm1Shiftctrl;
  SimPio regs{};
  auto sm = rp2040::hal::PioStateMachine<0, 1, SimOps>{regs};
  sm.configure({.pull_thresh = 32u, .push_thresh = 24u});
  EXPECT_EQ(regs.sm1_shiftctrl.read<Shift::PullThresh>(), 0u);
  EXPECT_EQ(regs.sm1_shiftctrl.read<Shift::PushThresh>(), 24u);
  sm.configure({.pull_thresh = 31u, .push_thresh = 32u});
  EXPECT_EQ(regs.sm1_shiftctrl.read<Shift::PullThresh>(), 31u);
  EXPECT_EQ(regs.sm1_shiftctrl.read<Shift::PushThresh>(), 0u);
  EXPECT_EXIT(sm.configure({.pull_thresh = 33u}), testing::KilledBySignal(SIGILL), "");
}

TEST(Rp2040PioTest, SettingPindirsRunsSetInstructionsAndRestoresPinControl) {
  SimPio regs{};
  auto sm = rp2040::hal::PioStateMachine<0, 0, SimOps>{regs};
  sm.configure({.out_base = 4u, .out_count = 1u});
  const auto before = raw(regs.sm0_pinctrl);

  sm.set_consecutive_pindirs(10u, 7u, true);  // 5 pins, then 2
  EXPECT_EQ(raw(regs.sm0_instr), 0xe083u);    // the last one: set pindirs, 0b11
  EXPECT_EQ(raw(regs.sm0_pinctrl), before);
  sm.set_pins(2u, 1u, false);
  EXPECT_EQ(raw(regs.sm0_instr), 0xe000u);
}

TEST(Rp2040PioTest, FifoAddressesAndDmaRequests) {
  SimPio regs{};
  const auto sm = rp2040::hal::PioStateMachine<1, 2, SimOps>{regs};
  EXPECT_EQ(sm.tx_fifo_addr(), reinterpret_cast<std::uintptr_t>(&regs.txf2));
  EXPECT_EQ(sm.rx_fifo_addr(), reinterpret_cast<std::uintptr_t>(&regs.rxf2));
  static_assert(static_cast<unsigned>(rp2040::hal::PioStateMachine<0, 3, SimOps>::dreq_tx()) == 3u);
  static_assert(static_cast<unsigned>(rp2040::hal::PioStateMachine<1, 2, SimOps>::dreq_tx()) == 10u);
  static_assert(static_cast<unsigned>(rp2040::hal::PioStateMachine<1, 2, SimOps>::dreq_rx()) == 14u);
}
