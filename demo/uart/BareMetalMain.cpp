#include <cstdint>

#include "consulate/io/EdgeDetector.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/board/StatusLed.hpp"
#include "rp2040/hal/PinPlan.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/Uart.hpp"
#include "rp2040/usb/UsbSerial.hpp"

using namespace consulate;
using namespace std::chrono_literals;

struct consulate::io::DefaultSink {
  using type = rp2040::usb::UsbSerial;
};

// Standalone bare-metal PL011 UART0 internal hardware loopback + USB CDC console.
// Zero pico-sdk, zero newlib, zero printf, zero heap allocation.

namespace {

void print_banner(std::uint32_t actual_baud, const rp2040::board::pico::Uart0& uart) {
  io::println();
  io::println("=== Consulate Bare-Metal C++23 Demo (USB CDC + PL011 UART0 Loopback + SIO LED) ===");
  io::println("UART0 baud={} Hz | IBRD={} FBRD={} LCR_H={:#04x} CR={:#06x}", actual_baud, uart.regs().ibrd.read(),
              uart.regs().fbrd.read(), uart.regs().lcr_h.read(), uart.regs().cr.read());
  io::println("Type any character to round-trip it through real UART0 hardware loopback.");
}

// Sends a character through the loopback and prints what comes back.
void echo(rp2040::board::pico::Uart0& uart, std::uint8_t ch) {
  uart.putc_raw(ch);
  const rp2040::hal::RxFrame frame = uart.read_frame_blocking();
  if (frame.has_error()) {
    io::println("[uart0 loopback] rx error (fe={:d} pe={:d} be={:d} oe={:d})", frame.framing_error, frame.parity_error,
                frame.break_error, frame.overrun_error);
  } else {
    const char printable = (frame.data >= 32u && frame.data < 127u) ? static_cast<char>(frame.data) : '.';
    io::println("[uart0 loopback] '{}' ({:#04x})", printable, frame.data);
  }
}

void print_heartbeat(std::uint32_t tick, bool led_on, std::uint8_t probe, const rp2040::hal::RxFrame& rx) {
  const bool ok = !rx.has_error() && (rx.data == probe);
  io::println("heartbeat #{} | LED={} | UART0 loopback '{}'->'{}' ({})", tick, led_on ? "ON " : "OFF",
              static_cast<char>(probe), static_cast<char>(rx.data), ok ? "OK" : "FAIL");
}

}  // namespace

static_assert(rp2040::hal::pins_are_exclusive<rp2040::board::StatusLedPin, rp2040::board::pico::Uart0>());

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo =
    info::entries<info::Description<"UART0 loopback test, controlled over USB serial">,
                  info::Pins<"LED", rp2040::board::StatusLedPin>, info::Port<rp2040::board::pico::Uart0>>;

int main() {
  rp2040::usb::UsbSerial usb;

  rp2040::board::StatusLed led;
  led.init(/*initial_on=*/false);

  // Initialize real PL011 UART0 silicon (GP0/GP1) and enable internal hardware loopback.
  auto uart = rp2040::board::pico::Uart0{};
  const std::uint32_t actual_baud = uart.init({.baudrate = 115200});
  uart.set_loopback(true);

  rp2040::hal::Timer timer;
  std::uint32_t tick = 0u;
  auto heartbeat = time::Periodic{1s, timer.now_us()};
  auto link = io::EdgeDetector{};

  while (true) {
    usb.poll();

    const bool connected = usb.connected();
    if (link.update(connected) == io::Edge::Rising) {
      print_banner(actual_baud, uart);
    }

    while (const auto ch = usb.read_byte()) {
      echo(uart, *ch);
    }

    if (heartbeat.due(timer.now_us())) {
      led.toggle();

      const auto probe = static_cast<std::uint8_t>('A' + (tick % 26u));
      uart.putc_raw(probe);
      const rp2040::hal::RxFrame rx = uart.read_frame_blocking();
      ++tick;

      if (connected) {
        print_heartbeat(tick, led.is_on(), probe, rx);
      }
    }
  }
}
