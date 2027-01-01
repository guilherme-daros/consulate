#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "mmio/Ops.hpp"
#include "mmio/Register.hpp"
#include "rp2040/hal/Clocks.hpp"
#include "rp2040/hal/LowPower.hpp"
#include "rp2040/regs/svd/Scb.hpp"
#include "rp2040/regs/types/Resets.hpp"
#include "support/PinBoard.hpp"

namespace {

// Memory that remembers what was written, and in which order.
struct SimOps : mmio::MemoryOps {
  struct Write {
    const volatile void* address;
    std::uint32_t value;
  };
  static inline std::vector<Write> writes{};

  template <typename T>
  static void raw_write(volatile T* addr, T value) noexcept {
    *addr = value;
    writes.push_back({addr, value});
  }
  template <typename T>
  static void atomic_set(volatile T* addr, T mask) noexcept {
    raw_write(addr, static_cast<T>(*addr | mask));
  }
  template <typename T>
  static void atomic_clr(volatile T* addr, T mask) noexcept {
    raw_write(addr, static_cast<T>(*addr & ~mask));
  }
  template <typename T>
  static void write_masked(volatile T* addr, T values, T mask) noexcept {
    raw_write(addr, static_cast<T>((*addr & ~mask) | (values & mask)));
  }
};
using SimClocksRegs = rp2040::regs::svd::Clocks<SimOps>;
using SimXoscRegs = rp2040::regs::svd::Xosc<SimOps>;
using SimPllRegs = rp2040::regs::svd::Pll<SimOps>;
using SimWatchdogRegs = rp2040::regs::svd::Watchdog<SimOps>;
using SimResetsRegs = rp2040::regs::svd::Resets<SimOps>;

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
      mmio::simulate_hw_state(xosc.status, xosc.status.read() | SimXoscRegs::Status::Stable::shifted_mask);
    }

    const std::uint32_t unreset_bits = (~resets.reset.read()) & rp2040::regs::kAllResetsMask;
    mmio::simulate_hw_state(resets.reset_done, unreset_bits);

    if (!pll_sys.pwr.read<SimPllRegs::Pwr::Pd>() && !pll_sys.pwr.read<SimPllRegs::Pwr::Vcopd>()) {
      pll_sys.cs.set<SimPllRegs::Cs::Lock>();
    }
    if (!pll_usb.pwr.read<SimPllRegs::Pwr::Pd>() && !pll_usb.pwr.read<SimPllRegs::Pwr::Vcopd>()) {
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
  EXPECT_FALSE(hw.pll_sys.pwr.read<SimPllRegs::Pwr::Postdivpd>());
  EXPECT_FALSE(hw.pll_usb.pwr.read<SimPllRegs::Pwr::Postdivpd>());

  // Verify clock domains derived directly from silicon registers
  EXPECT_EQ(clk.ref_clock_hz(), 12'000'000u);
  EXPECT_EQ(clk.sys_clock_hz(), 125'000'000u);
  EXPECT_EQ(clk.peri_clock_hz(), 125'000'000u);
  EXPECT_EQ(clk.usb_clock_hz(), 48'000'000u);
  EXPECT_EQ(clk.adc_clock_hz(), 48'000'000u);
  EXPECT_EQ(hw.clocks.slice(rp2040::regs::ClockId::Rtc).div.read<SimClocksRegs::ClockSlice::Div::Int_>(), 1024u);

  // Verify 1 MHz watchdog tick driving TIMER
  EXPECT_TRUE(clk.watchdog_tick_running());
  EXPECT_EQ(hw.watchdog.tick.read<SimWatchdogRegs::Tick::Cycles>(), 12u);

  // Reconfiguring an already-locked PLL with identical config must be a no-op (0 polls).
  unsigned reconfig_polls = 0;
  clk.configure_pll_sys<rp2040::hal::kPllSys125MHz>([&] {
    ++reconfig_polls;
  });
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

TEST(Rp2040ClocksTest, MeasuringADeadClockCanGiveUp) {
  MockClockTree hw;
  auto clk = hw.hal();
  auto polls = 0u;

  EXPECT_EQ(clk.measure_khz(rp2040::hal::Fc0Src::Gpin0, 12'000u, 10u,
                            [&] {
                              return ++polls < 5u;
                            }),
            0u);

  EXPECT_EQ(polls, 5u);
  EXPECT_EQ(hw.clocks.fc0.src.read<SimClocksRegs::FreqCounter::Src::Value>(), rp2040::hal::Fc0Src::ClkRef);
}

// --- Rescue ---

TEST(Rp2040ClocksTest, ARescuedClockIsPutOnTheCrystalByChoiceAndTheRescueStaysOn) {
  using Ctrl = SimClocksRegs::Resus::Ctrl;
  MockClockTree hw;
  auto clk = hw.hal();
  clk.init_default_125mhz([&] {
    hw.step_hardware();
  });
  clk.enable_rescue(20u);
  EXPECT_EQ(hw.clocks.inte.read(), 1u);
  EXPECT_EQ(hw.clocks.resus.ctrl.read(), 0x114u);  // enabled, 20 cycles

  EXPECT_FALSE(clk.recover_from_rescue());
  const auto sys_src = [&] {
    return hw.clocks.slice(rp2040::regs::ClockId::Sys).ctrl.read<SimClocksRegs::ClockSlice::Ctrl::Src>();
  };
  EXPECT_EQ(sys_src(), 1u);  // still the PLL

  clk.force_rescue();
  EXPECT_TRUE(hw.clocks.resus.ctrl.read<Ctrl::Frce>());
  mmio::simulate_hw_state(hw.clocks.resus.status, 1u);
  mmio::simulate_hw_state(hw.clocks.slice(rp2040::regs::ClockId::Sys).selected, 1u);  // what the rescue does
  SimOps::writes.clear();
  EXPECT_TRUE(clk.recover_from_rescue());
  EXPECT_EQ(sys_src(), 0u);
  // The clock is switched before the force ends, and "clear" is a pulse, or the interrupt never ends.
  auto moved_at_once = false;
  auto steps = std::vector<std::uint32_t>{};
  for (const auto& [address, value] : SimOps::writes) {
    if (address == &hw.clocks.slice(rp2040::regs::ClockId::Sys).ctrl) {
      moved_at_once = steps.empty();
    } else if (address == &hw.clocks.resus.ctrl) {
      steps.push_back(value);
    }
  }
  EXPECT_TRUE(moved_at_once);
  EXPECT_EQ(steps, (std::vector<std::uint32_t>{0x114u, 0x10114u, 0x114u}));

  clk.disable_rescue();
  EXPECT_EQ(hw.clocks.resus.ctrl.read(), 0u);
  EXPECT_EQ(hw.clocks.inte.read(), 0u);
}

TEST(Rp2040ClocksTest, SettingTheClocksUpAgainEndsARescueFirst) {
  MockClockTree hw;
  auto clk = hw.hal();
  clk.enable_rescue();
  mmio::simulate_hw_state(hw.clocks.resus.status, 1u);
  SimOps::writes.clear();
  clk.init_default_125mhz([&] {
    hw.step_hardware();
  });
  auto steps = std::vector<std::uint32_t>{};
  for (const auto& [address, value] : SimOps::writes) {
    if (address == &hw.clocks.resus.ctrl) {
      steps.push_back(value);
    }
  }
  EXPECT_EQ(steps, (std::vector<std::uint32_t>{0x1ffu, 0x101ffu, 0x1ffu, 0u}));
}

// --- Low power ---

namespace {

struct LowPowerBench {
  MockClockTree hw;
  rp2040::regs::svd::Scb<SimOps> scb{};

  rp2040::hal::LowPower<SimOps> power() noexcept {
    return rp2040::hal::LowPower<SimOps>(hw.clocks, hw.xosc, hw.pll_sys, hw.pll_usb, hw.watchdog, hw.resets, scb);
  }
  auto step() noexcept {
    return [this] {
      hw.step_hardware();
    };
  }
};

constexpr std::uint32_t kSleepDeepBit = 1u << 2;

}  // namespace

TEST(Rp2040LowPowerTest, RunFromXoscPutsEverythingOnTheCrystalAndHoldsThePllsInReset) {
  LowPowerBench bench;
  auto clocks = bench.hw.hal();
  clocks.init_default_125mhz(bench.step());
  auto power = bench.power();
  const auto plls = rp2040::regs::reset_bit(rp2040::hal::ResetBlock::PllSys) |
                    rp2040::regs::reset_bit(rp2040::hal::ResetBlock::PllUsb);

  // A PLL may only be held in reset once clk_sys no longer runs from it.
  power.run_from_xosc([&] {
    if ((bench.hw.resets.reset.read() & plls) != 0u) {
      EXPECT_EQ(bench.hw.clocks.slice(rp2040::regs::ClockId::Sys).selected.read(), 1u);
    }
    bench.hw.step_hardware();
  });
  EXPECT_EQ(bench.hw.clocks.slice(rp2040::regs::ClockId::Sys).selected.read(), 1u);

  EXPECT_EQ(clocks.sys_clock_hz(), 12'000'000u);
  EXPECT_EQ(clocks.peri_clock_hz(), 12'000'000u);
  EXPECT_EQ(clocks.rtc_clock_hz(), 46'875u);
  EXPECT_EQ(clocks.usb_clock_hz(), 0u);
  EXPECT_EQ(clocks.adc_clock_hz(), 0u);
  const auto held = bench.hw.resets.reset.read();
  EXPECT_NE(held & rp2040::regs::reset_bit(rp2040::hal::ResetBlock::PllSys), 0u);
  EXPECT_NE(held & rp2040::regs::reset_bit(rp2040::hal::ResetBlock::PllUsb), 0u);
}

TEST(Rp2040LowPowerTest, RestoreClocksBringsBack125MHz) {
  LowPowerBench bench;
  auto power = bench.power();
  power.run_from_xosc(bench.step());

  power.restore_clocks(bench.step());

  auto clocks = bench.hw.hal();
  EXPECT_EQ(clocks.sys_clock_hz(), 125'000'000u);
  EXPECT_EQ(clocks.usb_clock_hz(), 48'000'000u);
}

TEST(Rp2040LowPowerTest, SleepGatesClocksAndSetsSleepDeepOnlyWhileAsleep) {
  LowPowerBench bench;
  bench.hw.clocks.sleep_en0.write_raw(0xffffffffu);
  bench.hw.clocks.sleep_en1.write_raw(0x7fffu);
  auto power = bench.power();
  unsigned wakes = 0u;

  power.sleep_until(
      rp2040::hal::kWakeOnRtc | rp2040::hal::kWakeOnGpio,
      [&] {
        return wakes == 3u;
      },
      [&] {
        const auto keep = rp2040::hal::kWakeOnRtc | rp2040::hal::kWakeOnGpio;
        EXPECT_EQ(bench.hw.clocks.sleep_en0.read(), keep.en0);
        EXPECT_EQ(bench.hw.clocks.sleep_en1.read(), keep.en1);
        EXPECT_NE(bench.scb.scr.read() & kSleepDeepBit, 0u);
        ++wakes;
      });

  EXPECT_EQ(wakes, 3u);  // other interrupts put it back to sleep until done() is true
  EXPECT_EQ(bench.hw.clocks.sleep_en0.read(), 0xffffffffu);
  EXPECT_EQ(bench.hw.clocks.sleep_en1.read(), 0x7fffu);
  EXPECT_EQ(bench.scb.scr.read() & kSleepDeepBit, 0u);
}

TEST(Rp2040LowPowerTest, AWakeThatAlreadyHappenedDoesNotSleep) {
  LowPowerBench bench;
  auto power = bench.power();
  unsigned sleeps = 0u;

  power.sleep_until(
      rp2040::hal::kWakeOnTimer,
      [] {
        return true;
      },
      [&] {
        ++sleeps;
      });

  EXPECT_EQ(sleeps, 0u);
}

TEST(Rp2040LowPowerTest, WakePresetsNameTheRightClockBits) {
  // Datasheet SLEEP_EN0 bit 21 = clk_rtc_rtc, 8 = clk_sys_io, 11 = clk_sys_pads; SLEEP_EN1 bit 5 = clk_sys_timer.
  static_assert(rp2040::hal::kKeepPwm == rp2040::hal::SleepClocks{1u << 17, 0u});
  static_assert(rp2040::hal::kWakeOnRtc == rp2040::hal::SleepClocks{1u << 21, 0u});
  static_assert(rp2040::hal::kWakeOnGpio == rp2040::hal::SleepClocks{(1u << 8) | (1u << 11), 0u});
  static_assert(rp2040::hal::kWakeOnTimer == rp2040::hal::SleepClocks{0u, 1u << 5});
  SUCCEED();
}

TEST(Rp2040LowPowerTest, DormantStopsTheCrystalWithThePinArmedAndDisarmsItOnWake) {
  LowPowerBench bench;
  auto board = test_support::PinBoardOf<SimOps>{};
  auto pin = board.pin<14>();
  auto power = bench.power();
  bench.hw.hal().init_default_125mhz(bench.step());  // starts the crystal, as boot does
  power.run_from_xosc(bench.step());
  mmio::simulate_hw_state(bench.hw.xosc.status, 0u);
  const auto wake_bits = [&] {
    return board.io.dormant_wake_irq_ctrl.inte[14 / 8].read();
  };
  auto armed_while_dormant = std::uint32_t{0u};

  power.dormant_until(pin, rp2040::hal::IrqEvent::EdgeFall, [&] {
    armed_while_dormant = wake_bits();
    bench.hw.step_hardware();
  });

  EXPECT_NE(armed_while_dormant, 0u);
  EXPECT_EQ(wake_bits(), 0u);
  EXPECT_EQ(bench.hw.xosc.dormant.read(), static_cast<std::uint32_t>(rp2040::regs::XoscDormantMode::Dormant));
}
