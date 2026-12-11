#include <chrono>
#include <cstdint>

#include "consulate/async/Async.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/Timer.hpp"

using namespace consulate;
using namespace std::chrono_literals;

// Zero-allocation C++23 coroutine WFI blink demo - 100% standalone bare-metal (zero pico-sdk, zero malloc).
// RP2040 Hardware Alarm 0 fires every 250 ms -> its ISR notifies an async::Signal -> the executor wakes exactly the
// task awaiting it. Nothing is polled: when no task is ready the executor puts Cortex-M0+ into WFI.

namespace {

constexpr auto kTickPeriod = 250ms;

using Runtime = async::Runtime<4, 128>;

async::Signal g_alarm0_signal;
async::Signal g_led_toggle_signal;

void on_timer0_irq() {
  auto timer = rp2040::hal::Timer{};
  timer.clear_alarm_irq<0>();
  timer.arm_alarm_in<0>(kTickPeriod);
  g_alarm0_signal.notify();
}

// Coroutine 1: divides 250 ms timer alarm ticks into 500 ms LED toggle notifications.
Runtime::Task divider_task() {
  auto half_ticks = std::uint32_t{0};
  while (true) {
    co_await g_alarm0_signal;
    if ((++half_ticks & 1u) == 0u) {
      g_led_toggle_signal.notify();
    }
  }
}

// Coroutine 2: toggles the onboard GP25 LED whenever notified.
Runtime::Task led_task() {
  auto led = rp2040::board::pico::OnboardLed{};
  led.init(/*initial_on=*/false);

  while (true) {
    co_await g_led_toggle_signal;
    led.toggle();
  }
}

}  // namespace

int main() {
  auto timer = rp2040::hal::Timer{};
  auto nvic = rp2040::hal::Nvic{};

  // Wire RP2040 TIMER_IRQ_0 into our SRAM vector table and arm Alarm 0 for 250 ms.
  nvic.set_handler<rp2040::hal::Irq::Timer0>(on_timer0_irq);
  timer.enable_alarm_irq<0>();
  timer.arm_alarm_in<0>(kTickPeriod);
  nvic.enable<rp2040::hal::Irq::Timer0>();

  auto executor = Runtime::Executor{};
  (void)executor.spawn(divider_task());
  (void)executor.spawn(led_task());

  // The idle hook runs only when no task is ready, with interrupts masked: WFI still wakes on a pending interrupt, so
  // an alarm that fires right before the sleep is never lost.
  executor.run_forever([] { asm volatile("wfi"); });
}
