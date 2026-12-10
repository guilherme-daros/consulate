#include <cstdint>

#include "mmio/AtomicOps.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Clocks.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/Uart.hpp"
#include "rp2040/usb/UsbSerial.hpp"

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

void print_banner(const rp2040::usb::UsbSerial& usb, std::uint32_t actual_baud,
                  const rp2040::hal::Uart<mmio::Rp2040AtomicOps, NativeUart0Platform>& uart) {
  usb.writeln();
  usb.writeln("=== pico::rp2040 Bare-Metal C++23 Demo (USB CDC + PL011 UART0 Loopback + SIO LED) ===");
  usb.write_all("UART0 baud=");
  usb.write_uint(actual_baud);
  usb.write_all(" Hz | IBRD=");
  usb.write_uint(uart.regs().ibrd.read());
  usb.write_all(" FBRD=");
  usb.write_uint(uart.regs().fbrd.read());
  usb.write_all(" LCR_H=");
  usb.write_hex(uart.regs().lcr_h.read(), 2u);
  usb.write_all(" CR=");
  usb.write_hex(uart.regs().cr.read(), 4u);
  usb.writeln();
  usb.writeln("Type any character to round-trip it through real UART0 hardware loopback.");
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
      print_banner(usb, actual_baud, uart);
    } else if (!connected && was_connected) {
      was_connected = false;
    }

    while (const auto ch = usb.read_byte()) {
      uart.putc_raw(*ch);
      const rp2040::hal::RxFrame frame = uart.read_frame_blocking();
      if (frame.has_error()) {
        usb.write_all("[uart0 loopback] rx error (fe=");
        usb.write_uint(frame.framing_error ? 1u : 0u);
        usb.write_all(" pe=");
        usb.write_uint(frame.parity_error ? 1u : 0u);
        usb.write_all(" be=");
        usb.write_uint(frame.break_error ? 1u : 0u);
        usb.write_all(" oe=");
        usb.write_uint(frame.overrun_error ? 1u : 0u);
        usb.writeln(")");
      } else {
        usb.write_all("[uart0 loopback] '");
        usb.write_char((frame.data >= 32u && frame.data < 127u) ? static_cast<char>(frame.data) : '.');
        usb.write_all("' (");
        usb.write_hex(frame.data, 2u);
        usb.writeln(")");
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
        usb.write_all("heartbeat #");
        usb.write_uint(tick);
        usb.write_all(" | LED=");
        usb.write_all(led.is_on() ? "ON " : "OFF");
        usb.write_all(" | UART0 loopback '");
        usb.write_char(static_cast<char>(probe));
        usb.write_all("'->'");
        usb.write_char(static_cast<char>(rx.data));
        usb.write_all("' (");
        usb.write_all(ok ? "OK" : "FAIL");
        usb.writeln(")");
      }
    }
  }
}
