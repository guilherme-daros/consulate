#include <cstdint>

#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/usb/UsbSerial.hpp"
#include "util/RingBuffer.hpp"

// Standalone bare-metal GPIO IRQ + NVIC + lock-free RingBuffer + USB CDC demo.
// Zero pico-sdk, zero newlib, zero printf, zero heap allocation.

namespace {

constexpr unsigned kButtonPin = 14u;  // GP14 (pull-up; short to GND for real falling-edge IRQ)

// Lock-free ISR -> main() event channel (no raw volatile globals, no tearing, no dropped bursts).
util::RingBuffer<rp2040::hal::GpioIrqEvent, 16> g_irq_events;

void on_io_bank0_irq() {
  rp2040::hal::GpioPort port;
  rp2040::board::pico::OnboardLed led;

  port.dispatch_irqs([&](rp2040::hal::GpioIrqEvent ev) {
    // Clear any software-forced bit on kButtonPin so forced IRQs fire once cleanly.
    if (ev.pin == kButtonPin) {
      rp2040::hal::GpioPin<kButtonPin> btn;
      btn.force_irq(ev.events, false);
    }

    led.toggle();
    (void)g_irq_events.try_push(ev);
  });
}

void print_banner(const rp2040::usb::UsbSerial& usb) {
  usb.writeln();
  usb.writeln("=== pico::rp2040 Bare-Metal GPIO IRQ Demo ===");
  usb.write_all("Watching GP");
  usb.write_uint(kButtonPin);
  usb.writeln(" falling edge (short to GND), or press 'f' to force IRQ.");
  usb.writeln("Also auto-forcing a test IRQ every 2s via IO_BANK0.INTF.");
}

}  // namespace

int main() {
  rp2040::usb::UsbSerial serial;

  rp2040::board::pico::OnboardLed led;
  led.init(/*initial_on=*/false);

  rp2040::hal::GpioPin<kButtonPin> button;
  button.init_input(rp2040::hal::Pull::Up);
  button.set_hysteresis(true);

  // Hook NVIC IO_IRQ_BANK0 to our zero-allocation GpioPort::dispatch_irqs().
  rp2040::hal::Nvic nvic;
  nvic.set_handler<rp2040::hal::Irq::IoBank0>(on_io_bank0_irq);
  button.set_irq_enabled(rp2040::hal::IrqEvent::EdgeFall, true);
  nvic.enable<rp2040::hal::Irq::IoBank0>();

  rp2040::hal::Timer timer;
  std::uint32_t irq_count = 0u;
  std::uint64_t next_self_test_us = timer.now_us() + 2'000'000u;
  bool was_connected = false;

  while (true) {
    serial.poll();

    const bool connected = serial.connected();
    if (connected && !was_connected) {
      was_connected = true;
      print_banner(serial);
    } else if (!connected && was_connected) {
      was_connected = false;
    }

    while (const auto ch = serial.read_byte()) {
      if (*ch == 'f' || *ch == 'F') {
        button.force_irq(rp2040::hal::IrqEvent::EdgeFall, true);
      }
    }

    const std::uint64_t now_us = timer.now_us();
    if (now_us >= next_self_test_us) {
      next_self_test_us = now_us + 2'000'000u;
      button.force_irq(rp2040::hal::IrqEvent::EdgeFall, true);
    }

    while (const auto ev = g_irq_events.try_pop()) {
      ++irq_count;
      if (connected) {
        serial.write_all("IRQ #");
        serial.write_uint(irq_count);
        serial.write_all(" | pin=GP");
        serial.write_uint(ev->pin);
        serial.write_all(" | events=");
        serial.write_hex(static_cast<std::uint32_t>(ev->events), 1u);
        serial.write_all(" | LED=");
        serial.writeln(led.is_on() ? "ON " : "OFF");
      }
    }
  }
}
