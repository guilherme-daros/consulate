#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "consulate/async/Async.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Register.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/GpioEvents.hpp"

namespace {

using SimOps = mmio::SimulatedRp2040AtomicOps;
using SimIo = rp2040::regs::svd::IoBank0<SimOps>;
using SimPads = rp2040::regs::svd::PadsBank0<SimOps>;
using SimSio = rp2040::regs::svd::Sio<SimOps>;
using rp2040::hal::IrqEvent;

struct Hardware {
  SimIo io{};
  SimPads pads{};
  SimSio sio{};
  rp2040::hal::GpioPort<SimOps> port{io, pads, sio};
  rp2040::hal::GpioEvents<SimOps> events{port};

  // What the IO_IRQ_BANK0 interrupt sees for `pin` on Proc0 (the simulated CPUID is 0), then runs the handler.
  void raise(unsigned pin, IrqEvent ev) {
    mmio::simulate_hw_state(io.proc0_irq_ctrl.ints[pin / 8u], static_cast<std::uint32_t>(ev) << ((pin % 8u) * 4u));
    events.on_irq();
    mmio::simulate_hw_state(io.proc0_irq_ctrl.ints[pin / 8u], 0u);
  }
};

enum class Pools { Gpio };

using Rt = consulate::async::Runtime<4, 256, Pools::Gpio>;
using Task = Rt::Task;
using Exec = Rt::Executor;

constexpr unsigned kPin = 14u;

Task wait_edge(rp2040::hal::GpioEvents<SimOps>& ev, IrqEvent mask, std::vector<IrqEvent>& got) {
  got.push_back(co_await ev.wait_for<kPin>(mask));
}

Task count_falls(rp2040::hal::GpioEvents<SimOps>& ev, int& count) {
  while (true) {
    (void)co_await ev.wait_for<kPin>(IrqEvent::EdgeFall);
    ++count;
  }
}

}  // namespace

TEST(Rp2040GpioEventsTest, AnEdgeInterruptWakesTheTaskWaitingOnThatPin) {
  Hardware hw;
  Exec exec;
  std::vector<IrqEvent> got;

  ASSERT_TRUE(exec.spawn(wait_edge(hw.events, IrqEvent::EdgeFall, got)));
  (void)exec.poll_once();
  EXPECT_EQ(exec.ready_tasks(), 0u);

  hw.raise(kPin, IrqEvent::EdgeFall);
  EXPECT_EQ(exec.ready_tasks(), 1u);
  (void)exec.poll_once();
  EXPECT_EQ(got, (std::vector<IrqEvent>{IrqEvent::EdgeFall}));
}

TEST(Rp2040GpioEventsTest, OtherPinsAndOtherEventsDoNotWakeIt) {
  Hardware hw;
  Exec exec;
  std::vector<IrqEvent> got;

  ASSERT_TRUE(exec.spawn(wait_edge(hw.events, IrqEvent::EdgeFall, got)));
  (void)exec.poll_once();

  hw.raise(kPin + 1u, IrqEvent::EdgeFall);  // Different pin.
  hw.raise(kPin, IrqEvent::EdgeRise);       // Same pin, event not requested.
  EXPECT_EQ(exec.ready_tasks(), 0u);
  EXPECT_TRUE(got.empty());
  EXPECT_EQ(hw.events.pending<kPin>(), IrqEvent::EdgeRise) << "the unrequested edge stays pending";
}

TEST(Rp2040GpioEventsTest, AnEdgeThatFiresBeforeTheTaskAwaitsIsNotLost) {
  Hardware hw;
  Exec exec;
  std::vector<IrqEvent> got;

  hw.raise(kPin, IrqEvent::EdgeFall);
  ASSERT_TRUE(exec.spawn(wait_edge(hw.events, IrqEvent::EdgeFall, got)));
  EXPECT_EQ(exec.poll_once(), 1u);
  EXPECT_EQ(got, (std::vector<IrqEvent>{IrqEvent::EdgeFall}));
  EXPECT_EQ(hw.events.pending<kPin>(), IrqEvent::None);
}

TEST(Rp2040GpioEventsTest, WaitReturnsOnlyTheRequestedSubsetOfWhatFired) {
  Hardware hw;
  Exec exec;
  std::vector<IrqEvent> got;

  ASSERT_TRUE(exec.spawn(wait_edge(hw.events, IrqEvent::EdgeFall | IrqEvent::EdgeRise, got)));
  (void)exec.poll_once();
  hw.raise(kPin, IrqEvent::EdgeRise | IrqEvent::LevelHigh);
  (void)exec.poll_once();
  EXPECT_EQ(got, (std::vector<IrqEvent>{IrqEvent::EdgeRise}));
  EXPECT_EQ(hw.events.pending<kPin>(), IrqEvent::LevelHigh);
}

TEST(Rp2040GpioEventsTest, OnIrqAcknowledgesTheHardwareEvent) {
  Hardware hw;
  hw.raise(3u, IrqEvent::EdgeFall);
  // GpioPort::dispatch_irqs clears the latched INTR bits (W1C): pin 3 is nibble 3 of word 0.
  EXPECT_EQ(hw.io.intr[0].read(), 0x4u << 12u);
}

TEST(Rp2040GpioEventsTest, ARepeatingWaiterSeesEveryEdgeOnePerAwait) {
  Hardware hw;
  Exec exec;
  int count = 0;

  ASSERT_TRUE(exec.spawn(count_falls(hw.events, count)));
  (void)exec.poll_once();

  for (int i = 1; i <= 3; ++i) {
    hw.raise(kPin, IrqEvent::EdgeFall);
    (void)exec.poll_once();
    EXPECT_EQ(count, i);
  }
}

TEST(Rp2040GpioEventsTest, TryTakeAndDiscardWorkWithoutWaiting) {
  Hardware hw;
  hw.raise(kPin, IrqEvent::EdgeFall | IrqEvent::EdgeRise);
  EXPECT_EQ(hw.events.try_take<kPin>(IrqEvent::EdgeFall), IrqEvent::EdgeFall);
  EXPECT_EQ(hw.events.try_take<kPin>(IrqEvent::EdgeFall), IrqEvent::None);

  hw.events.discard<kPin>(IrqEvent::EdgeRise);  // e.g. contact bounce during a debounce delay
  EXPECT_EQ(hw.events.pending<kPin>(), IrqEvent::None);
}

TEST(Rp2040GpioEventsTest, DestroyingAWaitingTaskLeavesTheEventPending) {
  Hardware hw;
  std::vector<IrqEvent> got;
  {
    Exec exec;
    ASSERT_TRUE(exec.spawn(wait_edge(hw.events, IrqEvent::EdgeFall, got)));
    (void)exec.poll_once();
  }
  hw.raise(kPin, IrqEvent::EdgeFall);
  EXPECT_TRUE(got.empty());
  EXPECT_EQ(hw.events.pending<kPin>(), IrqEvent::EdgeFall);
}
