#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>

#include "mmio/AtomicOps.hpp"
#include "rp2040/boot/FaultReport.hpp"
#include "rp2040/hal/Rtc.hpp"
#include "rp2040/hal/Watchdog.hpp"

namespace {

using namespace std::chrono_literals;
using SimOps = mmio::SimulatedRp2040AtomicOps;
using SimWatchdogRegs = rp2040::regs::Watchdog<SimOps>;
using SimPsmRegs = rp2040::regs::svd::Psm<SimOps>;
using SimRtcRegs = rp2040::regs::svd::Rtc<SimOps>;
using SimResetsRegs = rp2040::regs::Resets<SimOps>;

template <typename RegT>
void set_raw_reg(RegT& reg, std::uint32_t value) noexcept {
  *reinterpret_cast<volatile std::uint32_t*>(&reg) = value;
}

template <typename RegT>
std::uint32_t get_raw_reg(const RegT& reg) noexcept {
  return *reinterpret_cast<const volatile std::uint32_t*>(&reg);
}

// --- Watchdog Tests ---

TEST(Rp2040WatchdogTest, EnableAppliesRp2040E1FactorPsmWdselAndDebugPause) {
  SimWatchdogRegs wdt_regs{};
  SimPsmRegs psm_regs{};
  rp2040::hal::Watchdog<SimOps> wdt(wdt_regs, psm_regs);

  wdt.enable(1500ms, /*pause_on_debug=*/true);

  EXPECT_TRUE(wdt.is_enabled());
  EXPECT_EQ(psm_regs.wdsel.read(), rp2040::hal::kPsmWdselDefaultMask);
  EXPECT_EQ(wdt.read_scratch<4>(), rp2040::hal::kWatchdogEnableMagic);
  // RP2040-E1: 1500 ms * 1000 us/ms * 2 ticks/us = 3,000,000.
  EXPECT_EQ(wdt.load_value(), 3'000'000u);
  EXPECT_EQ(get_raw_reg(wdt_regs.load), 3'000'000u);
  EXPECT_TRUE(wdt_regs.ctrl.read<SimWatchdogRegs::Ctrl::PauseDbg0>());
  EXPECT_TRUE(wdt_regs.ctrl.read<SimWatchdogRegs::Ctrl::PauseDbg1>());
  EXPECT_TRUE(wdt_regs.ctrl.read<SimWatchdogRegs::Ctrl::PauseJtag>());

  // Time remaining readout divides CTRL.TIME by 2 per RP2040-E1.
  wdt_regs.ctrl.modify(SimWatchdogRegs::Ctrl::Time::value(2'400'000u));
  EXPECT_EQ(wdt.time_remaining_us(), 1'200'000u);
  EXPECT_EQ(wdt.time_remaining_ms(), 1200u);

  // Oversized timeout clamps cleanly to kWatchdogMaxDelayUs (8,388,607 us * 2 = 16,777,214).
  wdt.enable(20'000ms, /*pause_on_debug=*/false);
  EXPECT_EQ(wdt.load_value(), rp2040::hal::kWatchdogMaxDelayUs * rp2040::hal::kWatchdogTickFactor);
  EXPECT_FALSE(wdt_regs.ctrl.read<SimWatchdogRegs::Ctrl::PauseDbg0>());

  wdt.disable();
  EXPECT_FALSE(wdt.is_enabled());
}

TEST(Rp2040WatchdogTest, RebootModesScratchRegistersAndReasonDetection) {
  SimWatchdogRegs wdt_regs{};
  SimPsmRegs psm_regs{};
  rp2040::hal::Watchdog<SimOps> wdt(wdt_regs, psm_regs);

  // Immediate software reboot clears SCRATCH4 and sets CTRL.TRIGGER.
  wdt.write_scratch<0>(0x12345678u);
  EXPECT_EQ(wdt.read_scratch<0>(), 0x12345678u);

  wdt.reboot(0u);
  EXPECT_EQ(wdt.read_scratch<4>(), 0u);
  EXPECT_TRUE(wdt_regs.ctrl.read<SimWatchdogRegs::Ctrl::Trigger>());

  // Reboot to specific PC/SP writes bootrom jump signature to SCRATCH4..7 with Thumb bit.
  wdt.reboot_to(0x20001000u, 0x20040000u, 50u);
  EXPECT_EQ(wdt.read_scratch<4>(), rp2040::hal::kWatchdogRebootMagic);
  EXPECT_EQ(wdt.read_scratch<5>(), 0x20001001u ^ (0u - rp2040::hal::kWatchdogRebootMagic));
  EXPECT_EQ(wdt.read_scratch<6>(), 0x20040000u);
  EXPECT_EQ(wdt.read_scratch<7>(), 0x20001001u);

  // Reason detection distinguishes timeout (SCRATCH4 == enable magic) vs software reboot.
  EXPECT_FALSE(wdt.caused_reboot());
  set_raw_reg(wdt_regs.reason, SimWatchdogRegs::Reason::Timer::shifted_mask);
  EXPECT_TRUE(wdt.caused_reboot());
  EXPECT_EQ(wdt.reason(), rp2040::hal::WatchdogReason::Timer);
  EXPECT_FALSE(wdt.enable_caused_reboot());

  wdt.write_scratch<4>(rp2040::hal::kWatchdogEnableMagic);
  EXPECT_TRUE(wdt.enable_caused_reboot());
}

// --- RTC Tests ---

TEST(Rp2040RtcTest, InitConfiguresDividerAndRejectsInvalidClockFreq) {
  SimRtcRegs rtc_regs{};
  SimResetsRegs resets_regs{};
  set_raw_reg(resets_regs.reset_done, rp2040::regs::kAllResetsMask);

  rp2040::hal::Rtc<SimOps> rtc(rtc_regs, resets_regs);

  EXPECT_EQ(rtc.init(0u).error(), rp2040::hal::RtcError::InvalidClockFreq);
  EXPECT_EQ(rtc.init(70'000u).error(), rp2040::hal::RtcError::InvalidClockFreq);

  ASSERT_TRUE(rtc.init(rp2040::hal::kDefaultClkRtcHz).has_value());
  EXPECT_EQ(rtc_regs.clkdiv_m1.read<SimRtcRegs::ClkdivM1::ClkdivM1Field>(), 46'874u);
}

TEST(Rp2040RtcTest, SetAndGetDateTimeEnforcesValidationAndClockDomainHandshake) {
  SimRtcRegs rtc_regs{};
  SimResetsRegs resets_regs{};
  set_raw_reg(resets_regs.reset_done, rp2040::regs::kAllResetsMask);

  rp2040::hal::Rtc<SimOps> rtc(rtc_regs, resets_regs);
  ASSERT_TRUE(rtc.init().has_value());

  // Reading before RTC is active returns NotRunning.
  EXPECT_EQ(rtc.get_datetime().error(), rp2040::hal::RtcError::NotRunning);

  // Invalid date/time is rejected.
  rp2040::hal::DateTime bad{.year = 2026u, .month = 13u, .day = 1u, .dotw = 0u, .hour = 0u, .min = 0u, .sec = 0u};
  EXPECT_EQ(rtc.set_datetime(bad).error(), rp2040::hal::RtcError::InvalidDateTime);

  // Simulate RTC hardware mirroring CTRL.RTC_ENABLE into CTRL.RTC_ACTIVE on wait callback.
  const rp2040::hal::DateTime expected{
      .year = 2026u, .month = 12u, .day = 10u, .dotw = 4u, .hour = 15u, .min = 25u, .sec = 42u};
  auto sim_rtc_hw = [&]() {
    if (rtc_regs.ctrl.read<SimRtcRegs::Ctrl::RtcEnable>()) {
      rtc_regs.ctrl.set<SimRtcRegs::Ctrl::RtcActive>();
    } else {
      rtc_regs.ctrl.clear<SimRtcRegs::Ctrl::RtcActive>();
    }
  };

  ASSERT_TRUE(rtc.set_datetime(expected, sim_rtc_hw).has_value());
  EXPECT_TRUE(rtc.is_running());
  EXPECT_EQ(rtc_regs.setup_0.read<SimRtcRegs::Setup0::Year>(), 2026u);
  EXPECT_EQ(rtc_regs.setup_0.read<SimRtcRegs::Setup0::Month>(), 12u);
  EXPECT_EQ(rtc_regs.setup_0.read<SimRtcRegs::Setup0::Day>(), 10u);
  EXPECT_EQ(rtc_regs.setup_1.read<SimRtcRegs::Setup1::Dotw>(), 4u);
  EXPECT_EQ(rtc_regs.setup_1.read<SimRtcRegs::Setup1::Hour>(), 15u);
  EXPECT_EQ(rtc_regs.setup_1.read<SimRtcRegs::Setup1::Min>(), 25u);
  EXPECT_EQ(rtc_regs.setup_1.read<SimRtcRegs::Setup1::Sec>(), 42u);

  // Populate hardware RO registers RTC_0 and RTC_1 and verify get_datetime() decode.
  set_raw_reg(rtc_regs.rtc_0, rtc_regs.setup_1.read());
  set_raw_reg(rtc_regs.rtc_1, rtc_regs.setup_0.read());
  const auto actual = rtc.get_datetime();
  ASSERT_TRUE(actual.has_value());
  EXPECT_EQ(*actual, expected);
}

TEST(Rp2040RtcTest, AlarmWildcardsRepeatAndAcknowledgeRearms) {
  SimRtcRegs rtc_regs{};
  SimResetsRegs resets_regs{};
  set_raw_reg(resets_regs.reset_done, rp2040::regs::kAllResetsMask);

  rp2040::hal::Rtc<SimOps> rtc(rtc_regs, resets_regs);
  ASSERT_TRUE(rtc.init().has_value());

  // Empty alarm with all wildcards is invalid.
  EXPECT_EQ(rtc.set_alarm(rp2040::hal::RtcAlarm{}).error(), rp2040::hal::RtcError::InvalidDateTime);

  auto sim_match_active = [&]() {
    if (rtc_regs.irq_setup_0.read<SimRtcRegs::IrqSetup0::MatchEna>()) {
      rtc_regs.irq_setup_0.set<SimRtcRegs::IrqSetup0::MatchActive>();
    } else {
      rtc_regs.irq_setup_0.clear<SimRtcRegs::IrqSetup0::MatchActive>();
    }
  };

  // Repeating alarm: match only sec == 30 (every minute).
  const rp2040::hal::RtcAlarm repeating{.sec = 30u};
  EXPECT_TRUE(repeating.repeats());
  ASSERT_TRUE(rtc.set_alarm(repeating, sim_match_active).has_value());

  EXPECT_TRUE(rtc.alarm_repeats());
  EXPECT_TRUE(rtc_regs.inte.read<SimRtcRegs::Inte::Rtc>());
  EXPECT_TRUE(rtc_regs.irq_setup_0.read<SimRtcRegs::IrqSetup0::MatchEna>());
  EXPECT_FALSE(rtc_regs.irq_setup_0.read<SimRtcRegs::IrqSetup0::YearEna>());
  EXPECT_TRUE(rtc_regs.irq_setup_1.read<SimRtcRegs::IrqSetup1::SecEna>());
  EXPECT_EQ(rtc_regs.irq_setup_1.read<SimRtcRegs::IrqSetup1::Sec>(), 30u);

  // Acknowledge with rearm_if_repeating=true keeps alarm armed.
  rtc.acknowledge_alarm(/*rearm_if_repeating=*/true, sim_match_active);
  EXPECT_TRUE(rtc.is_alarm_active());

  // Exact one-shot alarm (all 7 fields set): repeats() == false, acknowledge leaves it disarmed.
  const rp2040::hal::RtcAlarm oneshot{
      .year = 2026u, .month = 12u, .day = 10u, .dotw = 4u, .hour = 16u, .min = 0u, .sec = 0u};
  EXPECT_FALSE(oneshot.repeats());
  ASSERT_TRUE(rtc.set_alarm(oneshot, sim_match_active).has_value());
  EXPECT_FALSE(rtc.alarm_repeats());
  EXPECT_TRUE(rtc_regs.irq_setup_0.read<SimRtcRegs::IrqSetup0::YearEna>());
  EXPECT_TRUE(rtc_regs.irq_setup_1.read<SimRtcRegs::IrqSetup1::DotwEna>());

  rtc.acknowledge_alarm(/*rearm_if_repeating=*/true, sim_match_active);
  EXPECT_FALSE(rtc.is_alarm_active());
}

}  // namespace

TEST(Rp2040WatchdogTest, EnableUpdateAndScratchWritesChain) {
  SimWatchdogRegs wdt_regs{};
  SimPsmRegs psm_regs{};
  rp2040::hal::Watchdog<SimOps> wdt(wdt_regs, psm_regs);

  EXPECT_EQ(&wdt.enable(1500ms), &wdt);
  EXPECT_TRUE(wdt.is_enabled());

  wdt.update().write_scratch<0>(0x11u).write_scratch<1>(0x22u);
  EXPECT_EQ(wdt.read_scratch<0>(), 0x11u);
  EXPECT_EQ(wdt.read_scratch<1>(), 0x22u);

  wdt.disable().update();
  EXPECT_FALSE(wdt.is_enabled());
}

// --- Fault report (survives a watchdog reset in SCRATCH0..3) ---

TEST(Rp2040FaultReportTest, RecordedFaultIsReturnedOnceThenForgotten) {
  SimWatchdogRegs wdt_regs{};
  SimPsmRegs psm_regs{};
  rp2040::hal::Watchdog<SimOps> wdt(wdt_regs, psm_regs);

  EXPECT_FALSE(rp2040::boot::take_fault(wdt).has_value());

  rp2040::boot::record_fault(wdt, {.pc = 0x1000'1234u, .lr = 0x1000'0abdu});
  const auto report = rp2040::boot::take_fault(wdt);
  ASSERT_TRUE(report.has_value());
  EXPECT_EQ(report->pc, 0x1000'1234u);
  EXPECT_EQ(report->lr, 0x1000'0abdu);
  EXPECT_FALSE(rp2040::boot::take_fault(wdt).has_value());
}

TEST(Rp2040FaultReportTest, GarbageScratchRegistersAreNotMistakenForAFault) {
  SimWatchdogRegs wdt_regs{};
  SimPsmRegs psm_regs{};
  rp2040::hal::Watchdog<SimOps> wdt(wdt_regs, psm_regs);

  // The magic is present but the check word is wrong (a torn or stale write).
  wdt.write_scratch<0>(rp2040::boot::kFaultReportMagic);
  wdt.write_scratch<1>(0x1000'0000u);
  wdt.write_scratch<2>(0x1000'0001u);
  wdt.write_scratch<3>(0u);
  EXPECT_FALSE(rp2040::boot::take_fault(wdt).has_value());
  EXPECT_EQ(wdt.read_scratch<0>(), 0u);
}
