#include <gtest/gtest.h>

#include <cstdint>

#include "mmio/AtomicOps.hpp"
#include "mmio/Register.hpp"
#include "rp2040/hal/Clocks.hpp"

namespace {

using SimOps = mmio::SimulatedRp2040AtomicOps;
using SimClocksRegs = rp2040::regs::Clocks<SimOps>;
using SimXoscRegs = rp2040::regs::Xosc<SimOps>;
using SimPllRegs = rp2040::regs::Pll<SimOps>;
using SimWatchdogRegs = rp2040::regs::Watchdog<SimOps>;
using SimResetsRegs = rp2040::regs::Resets<SimOps>;

struct MockClockTree {
  SimClocksRegs clocks{};
  SimXoscRegs xosc{};
  SimPllRegs pll_sys{};
  SimPllRegs pll_usb{};
  SimWatchdogRegs watchdog{};
  SimResetsRegs resets{};

  MockClockTree() {
    // Hardware power-on defaults matching RP2040 datasheet
    mmio::simulate_hw_state(clocks.slice(rp2040::regs::ClockId::Ref).selected, 1u);
    mmio::simulate_hw_state(clocks.slice(rp2040::regs::ClockId::Sys).selected, 1u);
    clocks.slice(rp2040::regs::ClockId::Ref).div.write_raw(0x100u);
    clocks.slice(rp2040::regs::ClockId::Sys).div.write_raw(0x100u);
    clocks.slice(rp2040::regs::ClockId::Usb).div.write_raw(0x100u);
    clocks.slice(rp2040::regs::ClockId::Adc).div.write_raw(0x100u);
    clocks.slice(rp2040::regs::ClockId::Rtc).div.write_raw(0x100u);

    // PLLs start powered down at reset (PD|DSMPD|POSTDIVPD|VCOPD = 0x2d)
    pll_sys.pwr.write_raw(0x2du);
    pll_usb.pwr.write_raw(0x2du);
  }

  // Advances simulated silicon status bits (XOSC.STABLE, RESET_DONE, PLL.LOCK,
  // glitchless mux SELECTED, and WATCHDOG.TICK.RUNNING) on each poll step.
  void step_hardware() {
    if (xosc.ctrl.read<SimXoscRegs::Ctrl::Enable>() == rp2040::regs::XoscEnable::Enable) {
      xosc.status.set<SimXoscRegs::Status::Stable>();
    }

    const std::uint32_t unreset_bits = (~resets.reset.read()) & rp2040::regs::kAllResetsMask;
    mmio::simulate_hw_state(resets.reset_done, unreset_bits);

    if (!pll_sys.pwr.read<SimPllRegs::Pwr::Pd>() && !pll_sys.pwr.read<SimPllRegs::Pwr::VcoPd>()) {
      pll_sys.cs.set<SimPllRegs::Cs::Lock>();
    }
    if (!pll_usb.pwr.read<SimPllRegs::Pwr::Pd>() && !pll_usb.pwr.read<SimPllRegs::Pwr::VcoPd>()) {
      pll_usb.cs.set<SimPllRegs::Cs::Lock>();
    }

    const std::uint32_t ref_src =
        clocks.slice(rp2040::regs::ClockId::Ref).ctrl.read<SimClocksRegs::ClockSlice::Ctrl::Src>();
    mmio::simulate_hw_state(clocks.slice(rp2040::regs::ClockId::Ref).selected, 1u << ref_src);

    const std::uint32_t sys_src =
        clocks.slice(rp2040::regs::ClockId::Sys).ctrl.read<SimClocksRegs::ClockSlice::Ctrl::Src>();
    mmio::simulate_hw_state(clocks.slice(rp2040::regs::ClockId::Sys).selected, 1u << sys_src);

    if (watchdog.tick.read<SimWatchdogRegs::Tick::Enable>()) {
      watchdog.tick.set<SimWatchdogRegs::Tick::Running>();
    }
  }

  rp2040::hal::Clocks<SimOps> hal() noexcept {
    return rp2040::hal::Clocks<SimOps>(clocks, xosc, pll_sys, pll_usb, watchdog, resets);
  }
};

}  // namespace

TEST(Rp2040ClocksTest, ConstexprPllValidationAndPresets) {
  static_assert(rp2040::hal::kPllSys125MHz.is_valid());
  static_assert(rp2040::hal::kPllSys125MHz.vco_hz() == 1'500'000'000u);
  static_assert(rp2040::hal::kPllSys125MHz.output_hz() == 125'000'000u);

  static_assert(rp2040::hal::kPllUsb48MHz.is_valid());
  static_assert(rp2040::hal::kPllUsb48MHz.vco_hz() == 1'200'000'000u);
  static_assert(rp2040::hal::kPllUsb48MHz.output_hz() == 48'000'000u);

  // VCO too low (< 750 MHz)
  constexpr rp2040::hal::PllConfig low_vco{
      .xosc_hz = 12'000'000u, .refdiv = 1u, .fbdiv = 50u, .postdiv1 = 4u, .postdiv2 = 2u};
  static_assert(!low_vco.is_valid());

  // VCO too high (> 1600 MHz)
  constexpr rp2040::hal::PllConfig high_vco{
      .xosc_hz = 12'000'000u, .refdiv = 1u, .fbdiv = 140u, .postdiv1 = 6u, .postdiv2 = 2u};
  static_assert(!high_vco.is_valid());

  // postdiv1 < postdiv2 violates datasheet appnote constraint
  constexpr rp2040::hal::PllConfig bad_postdiv{
      .xosc_hz = 12'000'000u, .refdiv = 1u, .fbdiv = 125u, .postdiv1 = 2u, .postdiv2 = 6u};
  static_assert(!bad_postdiv.is_valid());

  // Reference frequency < 5 MHz (12 MHz / 3 = 4 MHz)
  constexpr rp2040::hal::PllConfig low_ref{
      .xosc_hz = 12'000'000u, .refdiv = 3u, .fbdiv = 200u, .postdiv1 = 4u, .postdiv2 = 2u};
  static_assert(!low_ref.is_valid());

  MockClockTree hw;
  EXPECT_FALSE(hw.hal().configure_pll_sys(low_vco));
  EXPECT_FALSE(hw.hal().configure_pll_usb(high_vco));
}

TEST(Rp2040ClocksTest, Full125MHzBringUpAndLiveFrequencyReadback) {
  MockClockTree hw;
  auto clk = hw.hal();

  unsigned polls = 0;
  clk.init_default_125mhz([&] {
    ++polls;
    hw.step_hardware();
  });

  EXPECT_GT(polls, 0u);
  EXPECT_TRUE(clk.xosc_stable());
  EXPECT_EQ(hw.xosc.ctrl.read<SimXoscRegs::Ctrl::FreqRange>(), rp2040::regs::XoscFreqRange::Range1To15MHz);
  EXPECT_EQ(hw.xosc.ctrl.read<SimXoscRegs::Ctrl::Enable>(), rp2040::regs::XoscEnable::Enable);
  EXPECT_EQ(hw.xosc.startup.read<SimXoscRegs::Startup::Delay>(), 47u);

  // Verify PLL registers and computed frequencies
  EXPECT_EQ(clk.pll_sys_hz(), 125'000'000u);
  EXPECT_EQ(clk.pll_usb_hz(), 48'000'000u);
  EXPECT_FALSE(hw.pll_sys.pwr.read<SimPllRegs::Pwr::PostDivPd>());
  EXPECT_FALSE(hw.pll_usb.pwr.read<SimPllRegs::Pwr::PostDivPd>());

  // Verify clock domains derived directly from silicon registers
  EXPECT_EQ(clk.ref_clock_hz(), 12'000'000u);
  EXPECT_EQ(clk.sys_clock_hz(), 125'000'000u);
  EXPECT_EQ(clk.peri_clock_hz(), 125'000'000u);
  EXPECT_EQ(clk.usb_clock_hz(), 48'000'000u);
  EXPECT_EQ(clk.adc_clock_hz(), 48'000'000u);
  EXPECT_EQ(hw.clocks.slice(rp2040::regs::ClockId::Rtc).div.read<SimClocksRegs::ClockSlice::Div::Int>(), 1024u);

  // Verify 1 MHz watchdog tick driving TIMER
  EXPECT_TRUE(clk.watchdog_tick_running());
  EXPECT_EQ(hw.watchdog.tick.read<SimWatchdogRegs::Tick::Cycles>(), 12u);

  // Reconfiguring an already-locked PLL with identical config must be a no-op (0 polls).
  unsigned reconfig_polls = 0;
  clk.configure_pll_sys<rp2040::hal::kPllSys125MHz>([&] { ++reconfig_polls; });
  EXPECT_EQ(reconfig_polls, 0u);

  // Stopping CLK_PERI reports 0 Hz.
  clk.stop_clock(rp2040::hal::ClockId::Peri);
  EXPECT_EQ(clk.peri_clock_hz(), 0u);
}

TEST(Rp2040ClocksTest, FrequencyCounterMeasurement) {
  MockClockTree hw;
  auto clk = hw.hal();

  const std::uint32_t khz = clk.measure_khz(rp2040::hal::Fc0Src::ClkSys, 12'000u, 10u, [&] {
    mmio::simulate_hw_state(hw.clocks.fc0.result, 125'000u << 5u);
    mmio::simulate_hw_state(hw.clocks.fc0.status, SimClocksRegs::FreqCounter::Status::Done::shifted_mask);
  });

  EXPECT_EQ(khz, 125'000u);
  EXPECT_EQ(hw.clocks.fc0.ref_khz.read(), 12'000u);
  EXPECT_EQ(hw.clocks.fc0.src.read<SimClocksRegs::FreqCounter::Src::Value>(), rp2040::hal::Fc0Src::ClkSys);
}
