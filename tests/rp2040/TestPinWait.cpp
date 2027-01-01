#include <gtest/gtest.h>

#include <cstdint>
#include <functional>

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

// Stands in for ScopedIrqDisable, which does nothing on the host.
struct Masked {
  Masked() noexcept { ++depth; }
  ~Masked() {
    at_end();
    --depth;
  }
  static inline int depth = 0;
  static inline std::function<void()> at_end{};
};

// Tells when it is looked at.
struct WatchedPin : hal::GpioPin<kPin, SimOps> {
  using hal::GpioPin<kPin, SimOps>::GpioPin;
  [[nodiscard]] bool read_in() const noexcept {
    masked_at_look = Masked::depth;
    return hal::GpioPin<kPin, SimOps>::read_in();
  }
  mutable int masked_at_look = -1;
};

class PinWaitTest : public testing::Test {
 protected:
  void SetUp() override {
    mmio::simulate_hw_state(timer_regs.timerawl, 1000u);
    Masked::at_end = [this] {
      handler_could_run = (io.proc0_irq_ctrl.inte[3].read() & kPinHigh) != 0u ||
                          (nvic_regs.iser.read() & kAlarmIrq) != 0u || nvic_regs.ispr.read() != 0u;
    };
  }
  void TearDown() override { EXPECT_EQ(Masked::depth, 0); }

  // What is set up at the moment the core goes to sleep.
  void wait(std::uint32_t max_us) {
    hal::wait_for_high<Masked>(pin, alarm, nvic, max_us, [&] {
      ++sleeps;
      masked = Masked::depth;
      alarm_events = timer_regs.inte.read();
      acknowledged = timer_regs.intr.read();  // the memory keeps the ones that are written to clear a flag
      mmio::simulate_hw_state(timer_regs.intr, 0u);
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
  WatchedPin pin{io, pads, sio};
  hal::Timer<SimOps> timer{timer_regs};
  hal::TimerAlarm<3, SimOps> alarm{timer};
  hal::Nvic<SimOps> nvic{nvic_regs};

  int sleeps = 0;
  int masked = 0;
  bool handler_could_run = false;
  std::uint32_t alarm_events = 0u;
  std::uint32_t acknowledged = 0u;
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
  EXPECT_EQ(alarm_events, 8u);
  EXPECT_NE(enabled & kAlarmIrq, 0u);
  EXPECT_NE(enabled & kPinIrq, 0u);
  EXPECT_EQ(target, 1500u);
  EXPECT_EQ(forced, 0u);
}

TEST_F(PinWaitTest, LeavesNothingSwitchedOnThatWouldCallAHandler) {
  wait(500u);
  EXPECT_EQ(io.proc0_irq_ctrl.inte[3].read(), 0u);
  EXPECT_NE(timer_regs.armed.read() & 8u, 0u);  // disarmed
  EXPECT_EQ(timer_regs.inte.read(), 0u);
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

TEST_F(PinWaitTest, InterruptsAreMaskedFromTheLookAtThePinUntilAllIsOffAgain) {
  wait(500u);
  EXPECT_EQ(pin.masked_at_look, 1);
  EXPECT_EQ(masked, 1);
  EXPECT_FALSE(handler_could_run);
}

TEST_F(PinWaitTest, AnAlarmFromBeforeDoesNotEndTheSleepAndNoneIsLeft) {
  mmio::simulate_hw_state(timer_regs.intf, 8u);
  wait(500u);
  EXPECT_EQ(acknowledged, 8u);
  EXPECT_EQ(forced, 0u);
  EXPECT_EQ(timer_regs.intr.read(), 8u);  // and once more afterwards
  EXPECT_EQ(timer_regs.intf.read(), 0u);
}

TEST_F(PinWaitTest, AVeryLongTimeIsCutToWhatTheAlarmCanDo) {
  hal::wait_for_high<Masked>(pin, alarm, nvic, 0xffff'ffffu, [&] {
    target = timer_regs.alarm[3].read();
  });
  EXPECT_EQ(target, 1000u + 0x7fff'ffffu);  // the longest that an alarm can wait
}
