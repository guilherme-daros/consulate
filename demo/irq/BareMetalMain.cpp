#include <cstdint>

#include "consulate/io/Commands.hpp"
#include "consulate/io/EdgeDetector.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/sync/RingBuffer.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/StatusLed.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/PinPlan.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/usb/UsbSerial.hpp"

using namespace consulate;
using namespace std::chrono_literals;

struct consulate::io::DefaultSink {
  using type = rp2040::usb::UsbSerial;
};

// Standalone bare-metal GPIO IRQ + NVIC + lock-free RingBuffer + USB CDC demo.
// Zero pico-sdk, zero newlib, zero printf, zero heap allocation.

namespace {

constexpr unsigned kButtonPin = 14u;  // GP14 (pull-up; short to GND for real falling-edge IRQ)

// Lock-free ISR -> main() event channel (no raw volatile globals, no tearing, no dropped bursts).
sync::RingBuffer<rp2040::hal::GpioIrqEvent, 16> g_irq_events;

void on_io_bank0_irq() {
  rp2040::hal::GpioPort port;
  rp2040::board::StatusLed led{rp2040::hal::kUnowned};  // main() owns the pins

  port.dispatch_irqs([&](rp2040::hal::GpioIrqEvent ev) {
    // Clear any software-forced bit on kButtonPin so forced IRQs fire once cleanly.
    if (ev.pin == kButtonPin) {
      rp2040::hal::GpioPin<kButtonPin> btn{rp2040::hal::kUnowned};
      btn.force_irq(ev.events, false);
    }

    led.toggle();
    (void)g_irq_events.try_push(ev);
  });
}

void print_banner() {
  io::println();
  io::println("=== Consulate Bare-Metal GPIO IRQ Demo ===");
  io::println("Watching GP{} falling edge (short to GND), or force one from the console.", kButtonPin);
  io::println("Also auto-forcing a test IRQ every 2s via IO_BANK0.INTF.");
}

}  // namespace

static_assert(rp2040::hal::pins_are_exclusive<rp2040::board::StatusLedPin, rp2040::hal::GpioPin<kButtonPin>>());

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo = info::entries<info::Description<"Counts GPIO interrupts from a button">,
                                     info::Pins<"LED", rp2040::board::StatusLedPin>,
                                     info::Pins<"button to GND", rp2040::hal::GpioPin<kButtonPin>>>;

int main() {
  rp2040::usb::UsbSerial serial;

  rp2040::board::StatusLed led;
  led.init(/*initial_on=*/false);

  rp2040::hal::GpioPin<kButtonPin> button;
  button.init_input(rp2040::hal::Pull::Up).set_hysteresis(true);

  // Hook NVIC IO_IRQ_BANK0 to our zero-allocation GpioPort::dispatch_irqs().
  rp2040::hal::Nvic nvic;
  nvic.set_handler<rp2040::hal::Irq::IoBank0>(on_io_bank0_irq);
  button.set_irq_enabled(rp2040::hal::IrqEvent::EdgeFall, true);
  nvic.enable<rp2040::hal::Irq::IoBank0>();

  rp2040::hal::Timer timer;
  std::uint32_t irq_count = 0u;
  auto self_test = time::Periodic{2s, timer.now_us()};
  auto link = io::EdgeDetector{};

  auto commands = io::CommandTable{
      io::Command{"f", "force a falling-edge IRQ on the button pin",
                  [&] {
                    button.force_irq(rp2040::hal::IrqEvent::EdgeFall, true);
                  }},
      io::HelpCommand{"h"},
  };

  while (true) {
    serial.poll();

    const bool connected = serial.connected();
    if (link.update(connected) == io::Edge::Rising) {
      print_banner();
      commands.print_help();
    }

    commands.poll(serial);

    if (self_test.due(timer.now_us())) {
      button.force_irq(rp2040::hal::IrqEvent::EdgeFall, true);
    }

    while (const auto ev = g_irq_events.try_pop()) {
      ++irq_count;
      if (connected) {
        io::println("IRQ #{} | pin=GP{} | events={:#x} | LED={}", irq_count, ev->pin,
                    static_cast<std::uint32_t>(ev->events), led.is_on() ? "ON " : "OFF");
      }
    }
  }
}
