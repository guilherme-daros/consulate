#include <gtest/gtest.h>

#include <cstdint>

#include "mmio/Ops.hpp"
#include "mmio/Register.hpp"
#include "rp2040/hal/PinWait.hpp"

namespace {

namespace hal = rp2040::hal;
namespace svd = rp2040::regs::svd;
using SimOps = mmio::MemoryOps;

constexpr auto kPin = 24u;
constexpr auto kPinIrq = std::uint32_t{1u} << 13u;   // IO_IRQ_BANK0
constexpr auto kAlarmIrq = std::uint32_t{1u} << 3u;  // TIMER_IRQ_3
constexpr auto kPinHigh = std::uint32_t{0x2u};       // GP24 is the first pin of INTE3

class PinWaitTest : public testing::Test {
 protected:
  void SetUp() override { mmio::simulate_hw_state(timer_regs.timerawl, 1000u); }

  // What is set up at the moment the core goes to sleep.
  void wait(std::uint32_t max_us) {
    hal::wait_for_high(pin, alarm, nvic, max_us, [&] {
      ++sleeps;
      pin_events = io.proc0_irq_ctrl.inte[3].read();
      enabled = nvic_regs.iser.read();
      target = timer_regs.alarm[3].read();
      forced = timer_regs.intf.read();
      nvic_regs.set_pending_mask(kPinIrq | kAlarmIrq);  // both came
    });
  }

  svd::IoBank0<SimOps> io{};
  svd::PadsBank0<SimOps> pads{};
  svd::Sio<SimOps> sio{};
  svd::Timer<SimOps> timer_regs{};
  svd::Nvic<SimOps> nvic_regs{};
  hal::GpioPin<kPin, SimOps> pin{io, pads, sio};
  hal::Timer<SimOps> timer{timer_regs};
  hal::TimerAlarm<3, SimOps> alarm{timer};
  hal::Nvic<SimOps> nvic{nvic_regs};

  int sleeps = 0;
  std::uint32_t pin_events = 0u;
  std::uint32_t enabled = 0u;
  std::uint32_t target = 0u;
  std::uint32_t forced = 0u;
};

}  // namespace

TEST_F(PinWaitTest, SleepsWithThePinAndTheAlarmSwitchedOn) {
  wait(500u);
  EXPECT_EQ(sleeps, 1);
  EXPECT_EQ(pin_events, kPinHigh);
  EXPECT_NE(enabled & kAlarmIrq, 0u);
  EXPECT_NE(enabled & kPinIrq, 0u);
  EXPECT_EQ(target, 1500u);
  EXPECT_EQ(forced, 0u);
}

TEST_F(PinWaitTest, LeavesNothingSwitchedOnThatWouldCallAHandler) {
  wait(500u);
  EXPECT_EQ(io.proc0_irq_ctrl.inte[3].read(), 0u);
  EXPECT_NE(timer_regs.armed.read() & 8u, 0u);  // disarmed
  EXPECT_EQ(nvic_regs.iser.read(), 0u);
  EXPECT_EQ(nvic_regs.ispr.read(), 0u);
}

TEST_F(PinWaitTest, DoesNotSleepWhileThePinIsHigh) {
  mmio::simulate_hw_state(sio.gpio_in, 1u << kPin);
  wait(500u);
  EXPECT_EQ(sleeps, 0);
  EXPECT_EQ(io.proc0_irq_ctrl.inte[3].read(), 0u);
}

TEST_F(PinWaitTest, DoesNotSleepForNoTime) {
  wait(0u);
  EXPECT_EQ(sleeps, 0);
}

TEST_F(PinWaitTest, ThePinInterruptsOfTheProgramStayOn) {
  nvic_regs.set_enable_mask(kPinIrq | 1u);  // and those of alarm 0, and events for GP25
  mmio::simulate_hw_state(io.proc0_irq_ctrl.inte[3], 0x40u);
  wait(500u);
  EXPECT_EQ(pin_events, 0x40u | kPinHigh);
  EXPECT_EQ(nvic_regs.iser.read(), kPinIrq | 1u);
  EXPECT_EQ(io.proc0_irq_ctrl.inte[3].read(), 0x40u);
}
