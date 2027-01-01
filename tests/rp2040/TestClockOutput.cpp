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

TEST(Rp2040ClockOutputTest, SourceCodesAreTheDatasheets) {
  using enum hal::GpoutSrc;
  const auto in_order = {PllSys, Gpin0, Gpin1, PllUsb, Rosc, Xosc, ClkSys, ClkUsb, ClkAdc, ClkRtc, ClkRef};
  auto code = 0u;
  for (const auto src : in_order) {
    EXPECT_EQ(static_cast<unsigned>(src), code++);
  }
}

TEST(Rp2040ClockOutputTest, TheDutyCorrectionFollowsTheDivider) {
  auto bench = Bench{};
  auto output = bench.output<21>();
  const auto corrected = [&] {
    return (bench.clocks.clk[0].ctrl.read() & kDc50) != 0u;
  };

  output.start(hal::GpoutSrc::Xosc, 7u, 128u).set_divider(5u);
  EXPECT_TRUE(corrected());
  output.set_divider(7u, 128u);
  EXPECT_FALSE(corrected());
  EXPECT_TRUE(output.is_running());
}

TEST(Rp2040ClockOutputDeathTest, OneWithAFractionTraps) {
  auto bench = Bench{};
  auto output = bench.output<21>();
  output.set_divider(1u);
  output.set_divider(2u, 1u);
  EXPECT_DEATH(output.set_divider(1u, 1u), "");
}

namespace {

// Notes when AUXSRC changes while the generator runs, which the hardware does not allow.
struct AuxsrcOps : mmio::MemoryOps {
  static inline const volatile void* ctrl = nullptr;
  static inline auto switched_while_running = false;

  template <typename T>
  static void raw_write(volatile T* addr, T val) noexcept {
    note(addr, val);
    mmio::MemoryOps::raw_write(addr, val);
  }
  template <typename T>
  static void write_masked(volatile T* addr, T values, T mask) noexcept {
    note(addr, static_cast<T>((*addr & ~mask) | (values & mask)));
    mmio::MemoryOps::write_masked(addr, values, mask);
  }

 private:
  template <typename T>
  static void note(volatile T* addr, T val) noexcept {
    constexpr auto kAuxsrc = T{0xfu << 5u};
    if (addr == ctrl && (*addr & kEnable) != 0u && ((*addr ^ val) & kAuxsrc) != 0u) {
      switched_while_running = true;
    }
  }
};

}  // namespace

TEST(Rp2040ClockOutputTest, TheSourceChangesOnlyWhileStopped) {
  auto io = rp2040::regs::svd::IoBank0<AuxsrcOps>{};
  auto pads = rp2040::regs::svd::PadsBank0<AuxsrcOps>{};
  auto sio = rp2040::regs::svd::Sio<AuxsrcOps>{};
  auto clocks = rp2040::regs::svd::Clocks<AuxsrcOps>{};
  auto output = hal::ClockOutput<21, AuxsrcOps>{io, pads, sio, clocks};
  AuxsrcOps::ctrl = &clocks.clk[0].ctrl;
  AuxsrcOps::switched_while_running = false;

  output.start(hal::GpoutSrc::ClkRtc, 2u).start(hal::GpoutSrc::Xosc, 12u);

  EXPECT_FALSE(AuxsrcOps::switched_while_running);
  EXPECT_TRUE(output.is_running());
  EXPECT_EQ(clocks.clk[0].ctrl.read(), (5u << 5u) | kEnable | kDc50);
}

TEST(Rp2040ClockOutputTest, ANewSourceWaitsForAPeriodOfTheOldOutput) {
  auto bench = Bench{};
  auto output = bench.output<21>();
  auto waited = 0u;
  const auto wait = [&] {
    ++waited;
    EXPECT_EQ(bench.clocks.clk[0].ctrl.read() & (kEnable | (0xfu << 5u)), 5u << 5u);  // stopped, still the crystal
  };
  output.start(hal::GpoutSrc::Xosc, 12'000u);

  output.start(hal::GpoutSrc::ClkSys, 5u, 0u, wait);
  EXPECT_GE(waited, 12'000u);

  // stop() may not have taken effect yet, so it waits just the same.
  output.start(hal::GpoutSrc::Xosc, 0u).stop();
  waited = 0u;
  output.start(hal::GpoutSrc::ClkSys, 5u, 0u, wait);
  EXPECT_GE(waited, 65'536u);

  waited = 0u;
  output.start(hal::GpoutSrc::ClkSys, 7u, 0u, [&] {
    ++waited;
  });  // the same source needs no stop
  EXPECT_EQ(waited, 0u);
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
