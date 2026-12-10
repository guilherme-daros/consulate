#include <chrono>
#include <cstdint>

#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/Timer.hpp"
#include "util/Async.hpp"

using namespace std::chrono_literals;

// Zero-allocation C++23 coroutine WFI blink demo — 100% standalone bare-metal (zero pico-sdk, zero malloc).
// RP2040 Hardware Alarm 0 fires every 250 ms -> wakes Cortex-M0+ out of WFI -> notifies util::Signal
// -> cooperative Executor resumes two zero-heap coroutines!

namespace {

constexpr auto kTickPeriod = 250ms;

util::Signal g_alarm0_signal;
util::Signal g_led_toggle_signal;

void on_timer0_irq() {
  rp2040::hal::Timer timer;
  timer.clear_alarm_irq<0>();
  timer.arm_alarm_in<0>(kTickPeriod);
  g_alarm0_signal.notify();
}

// Coroutine 1: divides 250 ms timer alarm ticks into 500 ms LED toggle notifications.
util::StaticTask<128, 4> divider_task() {
  std::uint32_t half_ticks = 0;
  while (true) {
    while (!g_alarm0_signal.consume()) {
      co_await util::yield();
    }
    if ((++half_ticks & 1u) == 0u) {
      g_led_toggle_signal.notify();
    }
  }
}

// Coroutine 2: toggles the onboard GP25 LED whenever notified.
util::StaticTask<128, 4> led_task() {
  rp2040::board::pico::OnboardLed led;
  led.init(/*initial_on=*/false);
  while (true) {
    while (!g_led_toggle_signal.consume()) {
      co_await util::yield();
    }
    led.toggle();
  }
}

}  // namespace

int main() {
  rp2040::hal::Timer timer;
  rp2040::hal::Nvic nvic;

  // Wire RP2040 TIMER_IRQ_0 into our SRAM vector table and arm Alarm 0 for 250 ms.
  nvic.set_handler<rp2040::hal::Irq::Timer0>(on_timer0_irq);
  timer.enable_alarm_irq<0>();
  timer.arm_alarm_in<0>(kTickPeriod);
  nvic.enable<rp2040::hal::Irq::Timer0>();

  util::Executor<4, 128> executor;
  (void)executor.spawn(divider_task());
  (void)executor.spawn(led_task());

  // Sleep Core 0 in hardware WFI between Timer Alarm 0 interrupts!
  executor.run_forever([] { asm volatile("wfi"); });
}
