#include <gtest/gtest.h>

#include "mmio/Ops.hpp"
#include "rp2040/hal/ClockOutput.hpp"
#include "support/PinBoard.hpp"

namespace {

namespace hal = rp2040::hal;
using SimOps = mmio::MemoryOps;
using SimClocks = rp2040::regs::svd::Clocks<SimOps>;

struct Bench {
  test_support::PinBoard board{};
  SimClocks clocks{};

  template <unsigned Pin>
  auto output() noexcept {
    return hal::ClockOutput<Pin, SimOps>(board.io, board.pads, board.sio, clocks);
  }
};

// Bits from the datasheet: AUXSRC 8:5, ENABLE 11, DC50 12; DIV is 24.8.
constexpr auto kEnable = 1u << 11u;
constexpr auto kDc50 = 1u << 12u;

}  // namespace

TEST(Rp2040ClockOutputTest, EachPinHasItsOwnGenerator) {
  static_assert(hal::ClockOutput<21, SimOps>::kClock == rp2040::regs::ClockId::Gpout0);
  static_assert(hal::ClockOutput<23, SimOps>::kClock == rp2040::regs::ClockId::Gpout1);
  static_assert(hal::ClockOutput<24, SimOps>::kClock == rp2040::regs::ClockId::Gpout2);
  static_assert(hal::ClockOutput<25, SimOps>::kClock == rp2040::regs::ClockId::Gpout3);
  for (auto pin = 0u; pin < 32u; ++pin) {
    EXPECT_EQ(rp2040::pinmap::is_clock_out_pin(pin), pin == 21u || pin == 23u || pin == 24u || pin == 25u) << pin;
  }
}

TEST(Rp2040ClockOutputTest, StartSetsSourceDividerAndPin) {
  auto bench = Bench{};
  auto output = bench.output<25>();
  EXPECT_FALSE(output.is_running());

  output.start(hal::GpoutSrc::ClkRef, 12'000u);

  EXPECT_EQ(bench.clocks.clk[3].ctrl.read(), (10u << 5u) | kEnable | kDc50);
  EXPECT_EQ(bench.clocks.clk[3].div.read(), 12'000u << 8u);
  EXPECT_EQ(output.pin().function(), hal::GpioFunction::Gpck);
  EXPECT_TRUE(output.is_running());
  EXPECT_EQ(bench.clocks.clk[0].ctrl.read(), 0u);
}

TEST(Rp2040ClockOutputTest, AFractionalDividerHasNoDutyCorrection) {
  auto bench = Bench{};
  auto output = bench.output<21>();

  output.start(hal::GpoutSrc::PllSys, 7u, 128u);

  EXPECT_EQ(bench.clocks.clk[0].ctrl.read(), kEnable);
  EXPECT_EQ(bench.clocks.clk[0].div.read(), (7u << 8u) | 128u);
}

TEST(Rp2040ClockOutputTest, StopKeepsTheSetup) {
  auto bench = Bench{};
  auto output = bench.output<21>();
  output.start(hal::GpoutSrc::Xosc, 12u).set_divider(24u).stop();

  EXPECT_FALSE(output.is_running());
  EXPECT_EQ(bench.clocks.clk[0].ctrl.read(), (5u << 5u) | kDc50);
  EXPECT_EQ(bench.clocks.clk[0].div.read(), 24u << 8u);
}
