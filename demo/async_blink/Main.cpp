#include <cstdint>

#include "consulate/async/Async.hpp"
#include "consulate/async/TimerQueue.hpp"
#include "consulate/time/Chrono.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/TimerAlarm.hpp"

using namespace consulate;
using namespace std::chrono_literals;

// Zero-allocation C++23 coroutine WFI blink demo - 100% standalone bare-metal (zero pico-sdk, zero malloc).
// Tasks `co_await sleeper.sleep_for(...)`. A sorted queue of sleepers drives ONE hardware alarm (TIMER alarm 0) armed
// for the earliest deadline; its ISR wakes exactly the tasks that are due. Nothing is polled: when no task is ready
// the executor puts Cortex-M0+ into WFI until the next deadline.

namespace {

using Runtime = async::Runtime<4, 128>;

auto g_timer = rp2040::hal::Timer{};
auto g_alarm = rp2040::hal::TimerAlarm<0>{g_timer};
auto g_sleeper = async::TimerQueue{g_alarm};

void on_timer_irq() {
  g_alarm.acknowledge();
  g_sleeper.on_alarm();
}

// Toggles the onboard GP25 LED every 500 ms. sleep_until(next += period) keeps the rate fixed even when a wakeup is
// serviced late; sleep_for(500ms) would add that latency to every period.
Runtime::Task blink_task() {
  auto led = rp2040::board::pico::OnboardLed{};
  led.init(/*initial_on=*/false);

  auto next_us = g_sleeper.now_us();
  while (true) {
    next_us += std::chrono::microseconds{500ms}.count();
    co_await g_sleeper.sleep_until(next_us);
    led.toggle();
  }
}

}  // namespace

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo = info::entries<info::Description<"Blinks the LED from a coroutine that sleeps on a timer alarm">,
                                     info::Pins<"LED", rp2040::board::pico::LedPin>>;

int main() {
  auto nvic = rp2040::hal::Nvic{};

  // Wire TIMER_IRQ_0 into our SRAM vector table; the queue arms the alarm itself when the first task sleeps.
  g_alarm.enable();
  nvic.attach<rp2040::hal::Irq::Timer0>(on_timer_irq);

  auto executor = Runtime::Executor{};
  (void)executor.spawn(blink_task());

  // The idle hook runs only when no task is ready, with interrupts masked: WFI still wakes on a pending interrupt, so
  // an alarm that fires right before the sleep is never lost.
  executor.run_forever([] { asm volatile("wfi"); });
}
