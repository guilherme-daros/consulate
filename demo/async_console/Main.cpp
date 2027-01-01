#include <cstdint>

#include "consulate/async/Async.hpp"
#include "consulate/async/TimerQueue.hpp"
#include "consulate/io/Commands.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/time/Chrono.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/StatusLed.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/GpioEvents.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/PinPlan.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/TimerAlarm.hpp"
#include "rp2040/usb/AsyncUsbSerial.hpp"

using namespace consulate;
using namespace std::chrono_literals;

struct consulate::io::DefaultSink {
  using type = rp2040::usb::UsbSerial;
};

// Standalone bare-metal async console: zero pico-sdk, zero newlib, zero heap.
// Nothing here polls. Five coroutines sleep until something wakes them, and the executor sleeps in WFI in between:
//   usb_task     woken by the USB interrupt, runs TinyUSB's service routine
//   console_task woken by a received byte (co_await read_byte), runs the command table
//   link_task    woken when a terminal attaches or detaches
//   button_task  woken by a GPIO falling edge, then sleeps 30 ms to debounce (timer queue)
//   heartbeat    sleeps on the timer queue and blinks the LED while no terminal is attached

namespace {

constexpr unsigned kButtonPin = 14u;  // GP14 (pull-up; short to GND to press)

// When a terminal attaches, the host's tty can still have ECHO on for a moment and bounce everything we print straight
// back at us. Ignore input for this long after a connect, and print the banner only once it is over.
constexpr auto kSettleTime = 300ms;

// Coroutine frames here are 52..104 bytes (read from the allocate() calls in the ELF), so 128-byte slots fit with
// headroom.
using Runtime = async::Runtime<6, 128>;

auto g_led = rp2040::board::StatusLed{};
auto g_timer = rp2040::hal::Timer{};
auto g_alarm = rp2040::hal::TimerAlarm<0>{g_timer};
auto g_sleeper = async::TimerQueue{g_alarm};
auto g_port = rp2040::hal::GpioPort{};
auto g_gpio_events = rp2040::hal::GpioEvents{g_port};
auto g_presses = std::uint32_t{0u};
auto g_ignore_input_until_us = std::uint64_t{0u};

auto g_commands = io::CommandTable{
    io::Command{"t", "toggle LED",
                [] {
                  g_led.toggle();
                  io::println("LED -> {}", g_led.is_on() ? "ON" : "OFF");
                }},
    io::Command{"u", "uptime",
                [] {
                  io::println("uptime {} ms, {} button presses", g_sleeper.now_us() / 1000u, g_presses);
                }},
    io::HelpCommand{"h"},
    io::Command{"\r\n", "",
                [] {
                  io::println();
                }},
};

void on_timer_irq() {
  g_alarm.acknowledge();
  g_sleeper.on_alarm();
}

void on_io_bank0_irq() { g_gpio_events.on_irq(); }

void print_banner() {
  io::println();
  io::println("=== Consulate Bare-Metal Async Console ===");
  io::println("Every task sleeps until woken; press GP{} (to GND) or type a key.", kButtonPin);
  g_commands.print_help();
}

// Each received byte wakes this task exactly once; between bytes it costs nothing.
Runtime::Task console_task() {
  auto& usb = rp2040::usb::usb_stream();
  while (true) {
    const auto key = static_cast<char>(co_await usb.read_byte());
    if (g_sleeper.now_us() < g_ignore_input_until_us) {
      continue;  // Probably our own output echoed back by the host.
    }
    if (!g_commands.dispatch(key)) {
      io::println("unknown key '{}' (press h for help)", key);
    }
  }
}

Runtime::Task link_task() {
  auto& usb = rp2040::usb::usb_stream();
  auto connected = usb.backend().connected();
  auto greeted = false;  // The port may close and reopen while we settle (stty, then tio): one banner is enough.
  while (true) {
    if (connected) {
      g_ignore_input_until_us = g_sleeper.now_us() + std::chrono::microseconds{kSettleTime}.count();
      co_await g_sleeper.sleep_for(kSettleTime);
      if (usb.backend().connected() && !greeted) {
        print_banner();
        greeted = true;
      }
    } else {
      greeted = false;
    }
    connected = co_await usb.connection_changed();
  }
}

Runtime::Task button_task() {
  while (true) {
    (void)co_await g_gpio_events.wait_for<kButtonPin>(rp2040::hal::IrqEvent::EdgeFall);
    co_await g_sleeper.sleep_for(30ms);                                  // Debounce: let the contact settle...
    g_gpio_events.discard<kButtonPin>(rp2040::hal::IrqEvent::EdgeBoth);  // ...and forget the bounce edges.
    ++g_presses;
    g_led.toggle();
    io::println("button press #{}", g_presses);
  }
}

Runtime::Task heartbeat_task() {
  auto& usb = rp2040::usb::usb_stream();
  auto next_us = g_sleeper.now_us();
  while (true) {
    next_us += std::chrono::microseconds{250ms}.count();
    co_await g_sleeper.sleep_until(next_us);
    if (!usb.backend().connected()) {
      g_led.toggle();  // Slow blink while waiting for a terminal.
    }
  }
}

}  // namespace

static_assert(rp2040::hal::pins_are_exclusive<rp2040::board::StatusLedPin, rp2040::hal::GpioPin<kButtonPin>>());

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo = info::entries<info::Description<"USB console made of coroutines that sleep until woken">,
                                     info::Pins<"LED", rp2040::board::StatusLedPin>,
                                     info::Pins<"button to GND", rp2040::hal::GpioPin<kButtonPin>>>;

int main() {
  auto usb = rp2040::usb::UsbSerial{};  // Brings up TinyUSB; its interrupt feeds usb_stream().
  g_led.init(/*initial_on=*/false);

  auto button = rp2040::hal::GpioPin<kButtonPin>{};
  button.init_input(rp2040::hal::Pull::Up).set_hysteresis(true).set_irq_enabled(rp2040::hal::IrqEvent::EdgeFall, true);

  auto nvic = rp2040::hal::Nvic{};
  g_alarm.enable();
  nvic.attach<rp2040::hal::Irq::IoBank0>(on_io_bank0_irq).attach<rp2040::hal::Irq::Timer0>(on_timer_irq);

  auto executor = Runtime::Executor{};
  // A task that does not fit its frame slot cannot run; make that obvious instead of silently losing a feature.
  const auto spawned = executor.spawn(rp2040::usb::usb_service_task<Runtime::Task>())
                           .spawn(console_task())
                           .spawn(link_task())
                           .spawn(button_task())
                           .spawn(heartbeat_task());
  while (!spawned) {
    g_led.toggle();
    g_timer.busy_wait(50ms);
  }

  // Runs only when no task is ready, with interrupts masked; WFI still wakes on a pending interrupt.
  executor.run_forever([] {
    asm volatile("wfi");
  });
}
