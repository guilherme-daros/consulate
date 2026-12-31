#include <cstdint>
#include <cstdio>

#include "consulate/sync/RingBuffer.hpp"
#include "pico/stdlib.h"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/PinPlan.hpp"
#include "rp2040/hal/Timer.hpp"

using namespace consulate;

namespace {

constexpr unsigned kButtonPin = 14u;  // GP14 (pull-up; short to GND for real falling-edge IRQ)

// Lock-free ISR -> main() event channel (no raw volatile globals, no tearing, no dropped bursts).
sync::RingBuffer<rp2040::hal::GpioIrqEvent, 16> g_irq_events;

void on_io_bank0_irq() {
  rp2040::hal::GpioPort port;
  rp2040::board::pico::OnboardLed led{rp2040::hal::kUnowned};  // main() owns the pins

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

void print_event(std::uint32_t count, const rp2040::hal::GpioIrqEvent& ev, bool led_on) {
  std::printf("IRQ #%lu | pin=GP%u | events=0x%lx | LED=%s\r\n", static_cast<unsigned long>(count), ev.pin,
              static_cast<unsigned long>(ev.events), led_on ? "ON " : "OFF");
}

}  // namespace

static_assert(rp2040::hal::pins_are_exclusive<rp2040::board::pico::LedPin, rp2040::hal::GpioPin<kButtonPin>>());

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo = info::entries<info::Description<"Counts GPIO interrupts from a button">,
                                     info::Pins<"LED", rp2040::board::pico::LedPin>,
                                     info::Pins<"button to GND", rp2040::hal::GpioPin<kButtonPin>>>;

int main() {
  stdio_init_all();

  rp2040::board::pico::OnboardLed led;
  led.init(/*initial_on=*/false);

  rp2040::hal::GpioPin<kButtonPin> button;
  button.init_input(rp2040::hal::Pull::Up);
  button.set_hysteresis(true);

  // Hook NVIC IO_IRQ_BANK0 to our zero-allocation GpioPort::dispatch_irqs()
  rp2040::hal::Nvic nvic;
  nvic.set_handler<rp2040::hal::Irq::IoBank0>(on_io_bank0_irq);
  button.set_irq_enabled(rp2040::hal::IrqEvent::EdgeFall, true);
  nvic.enable<rp2040::hal::Irq::IoBank0>();

  rp2040::hal::Timer timer;
  std::uint32_t irq_count = 0;
  std::uint64_t next_self_test_us = timer.now_us() + 2'000'000u;
  bool banner_printed = false;

  while (true) {
    if (!banner_printed && stdio_usb_connected()) {
      banner_printed = true;
      std::printf("\r\n=== Consulate pico-sdk GPIO IRQ Demo ===\r\n");
      std::printf("Watching GP%u falling edge (short to GND), or press 'f' to force IRQ.\r\n", kButtonPin);
      std::printf("Also auto-forcing a test IRQ every 2s via IO_BANK0.INTF.\r\n");
    }

    const int ch = getchar_timeout_us(0);
    if (ch == 'f' || ch == 'F') {
      button.force_irq(rp2040::hal::IrqEvent::EdgeFall, true);
    }

    const std::uint64_t now_us = timer.now_us();
    if (now_us >= next_self_test_us) {
      next_self_test_us = now_us + 2'000'000u;
      button.force_irq(rp2040::hal::IrqEvent::EdgeFall, true);
    }

    while (const auto ev = g_irq_events.try_pop()) {
      ++irq_count;
      if (stdio_usb_connected()) {
        print_event(irq_count, *ev, led.is_on());
      }
    }

    tight_loop_contents();
  }
}
