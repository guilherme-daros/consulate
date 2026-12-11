#include <cstdint>

#include "consulate/io/Format.hpp"
#include "mmio/AtomicOps.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Clocks.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/Uart.hpp"
#include "rp2040/usb/UsbSerial.hpp"

using namespace consulate;

struct consulate::io::DefaultSink {
  using type = rp2040::usb::UsbSerial;
};

// Standalone bare-metal PL011 UART0 internal hardware loopback + USB CDC console.
// Zero pico-sdk, zero newlib, zero printf, zero heap allocation.

namespace {

struct NativeUart0Platform {
  std::uint32_t clock_hz() const noexcept { return rp2040::hal::Clocks{}.peri_clock_hz(); }
  void reset() const noexcept { rp2040::hal::Resets{}.reset_block<rp2040::hal::ResetBlock::Uart0>(); }
  void unreset() const noexcept { rp2040::hal::Resets{}.unreset_block_blocking<rp2040::hal::ResetBlock::Uart0>(); }
  void busy_wait_us(std::uint32_t us) const noexcept { rp2040::hal::Timer{}.busy_wait_us(us); }
  void tight_loop() const noexcept { asm volatile("" ::: "memory"); }
};

void print_banner(std::uint32_t actual_baud,
                  const rp2040::hal::Uart<mmio::Rp2040AtomicOps, NativeUart0Platform>& uart) {
  io::println();
  io::println("=== Consulate Bare-Metal C++23 Demo (USB CDC + PL011 UART0 Loopback + SIO LED) ===");
  io::println("UART0 baud={} Hz | IBRD={} FBRD={} LCR_H={:#04x} CR={:#06x}", actual_baud, uart.regs().ibrd.read(),
              uart.regs().fbrd.read(), uart.regs().lcr_h.read(), uart.regs().cr.read());
  io::println("Type any character to round-trip it through real UART0 hardware loopback.");
}

}  // namespace

int main() {
  using Uart = rp2040::hal::Uart<mmio::Rp2040AtomicOps, NativeUart0Platform>;

  rp2040::usb::UsbSerial usb;

  rp2040::board::pico::OnboardLed led;
  led.init(/*initial_on=*/false);

  rp2040::board::pico::Uart0TxPin uart0_tx;
  rp2040::board::pico::Uart0RxPin uart0_rx;
  uart0_tx.set_function(rp2040::hal::GpioFunction::Uart);
  uart0_rx.set_function(rp2040::hal::GpioFunction::Uart);

  // Initialize real PL011 UART0 silicon and enable internal hardware loopback.
  NativeUart0Platform platform{};
  Uart uart(rp2040::regs::uart<0>(), platform);
  const std::uint32_t actual_baud = uart.init({.baudrate = 115200});
  uart.set_loopback(true);

  rp2040::hal::Timer timer;
  std::uint32_t tick = 0u;
  std::uint64_t next_heartbeat_us = timer.now_us() + 1'000'000u;
  bool was_connected = false;

  while (true) {
    usb.poll();

    const bool connected = usb.connected();
    if (connected && !was_connected) {
      was_connected = true;
      print_banner(actual_baud, uart);
    } else if (!connected && was_connected) {
      was_connected = false;
    }

    while (const auto ch = usb.read_byte()) {
      uart.putc_raw(*ch);
      const rp2040::hal::RxFrame frame = uart.read_frame_blocking();
      if (frame.has_error()) {
        io::println("[uart0 loopback] rx error (fe={:d} pe={:d} be={:d} oe={:d})", frame.framing_error,
                    frame.parity_error, frame.break_error, frame.overrun_error);
      } else {
        const char printable = (frame.data >= 32u && frame.data < 127u) ? static_cast<char>(frame.data) : '.';
        io::println("[uart0 loopback] '{}' ({:#04x})", printable, frame.data);
      }
    }

    const std::uint64_t now_us = timer.now_us();
    if (now_us >= next_heartbeat_us) {
      next_heartbeat_us = now_us + 1'000'000u;
      led.toggle();

      const auto probe = static_cast<std::uint8_t>('A' + (tick % 26u));
      uart.putc_raw(probe);
      const rp2040::hal::RxFrame rx = uart.read_frame_blocking();
      const bool ok = !rx.has_error() && (rx.data == probe);
      ++tick;

      if (connected) {
        io::println("heartbeat #{} | LED={} | UART0 loopback '{}'->'{}' ({})", tick, led.is_on() ? "ON " : "OFF",
                    static_cast<char>(probe), static_cast<char>(rx.data), ok ? "OK" : "FAIL");
      }
    }
  }
}
