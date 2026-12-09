#include <cstdint>
#include <cstdio>

#include "hardware/clocks.h"
#include "hardware/resets.h"
#include "hardware/timer.h"
#include "mmio/AtomicOps.hpp"
#include "pico/stdlib.h"
#include "rp2040/Gpio.hpp"
#include "rp2040/Led.hpp"
#include "rp2040/Uart.hpp"
#include "rp2040/UartDriver.hpp"

namespace {

// Option A bridge: adapts pico-sdk's clocks, resets, and microsecond timer to
// rp2040::UartDriver. All UART, GPIO, Pad, SIO, and LED register accesses go
// directly through pico::mmio and pico::rp2040.
struct PicoUart0Platform {
  std::uint32_t clock_hz() const noexcept { return clock_get_hz(clk_peri); }
  void reset() noexcept { reset_block_num(RESET_UART0); }
  void unreset() noexcept { unreset_block_num_wait_blocking(RESET_UART0); }
  void busy_wait_us(std::uint32_t us) noexcept { ::busy_wait_us(us); }
  void tight_loop() const noexcept { tight_loop_contents(); }
};

}  // namespace

int main() {
  using Uart = rp2040::UartHw<mmio::Rp2040AtomicOps>;
  using Driver = rp2040::UartDriver<mmio::Rp2040AtomicOps, PicoUart0Platform>;

  // USB CDC serial console (TinyUSB via pico_enable_stdio_usb)
  stdio_init_all();

  // Onboard LED (GP25) driven 100% through our IoBank0 / PadsBank0 / SIO libs
  rp2040::PicoOnboardLed<> led;
  led.init(/*initial_on=*/false);

  // Mux GP0/GP1 to UART0 through our own GpioPin driver (no hardware/gpio.h)
  rp2040::GpioPin<0> uart0_tx;
  rp2040::GpioPin<1> uart0_rx;
  uart0_tx.set_function(rp2040::GpioFunction::Uart);
  uart0_rx.set_function(rp2040::GpioFunction::Uart);

  // Initialize real PL011 UART0 silicon and enable internal hardware loopback
  // (UARTCR.LBE = 1) so bytes shifted out TX loop directly into RX on chip.
  PicoUart0Platform platform{};
  Driver uart(rp2040::uart<0>(), platform);
  const std::uint32_t actual_baud = uart.init({.baudrate = 115200});

  uart.hw().cr.set<Uart::Cr::Lbe>();

  std::uint32_t tick = 0;
  std::uint64_t next_heartbeat_us = time_us_64() + 1'000'000u;
  bool banner_printed = false;

  while (true) {
    // Print banner once a USB serial terminal attaches
    if (!banner_printed && stdio_usb_connected()) {
      banner_printed = true;
      std::printf("\r\n=== pico::rp2040 C++23 Demo (USB CDC + PL011 UART0 Loopback + SIO LED) ===\r\n");
      std::printf("UART0 baud=%lu Hz | IBRD=%lu FBRD=%lu LCR_H=0x%02lx CR=0x%04lx\r\n",
                  static_cast<unsigned long>(actual_baud), static_cast<unsigned long>(uart.hw().ibrd.read()),
                  static_cast<unsigned long>(uart.hw().fbrd.read()), static_cast<unsigned long>(uart.hw().lcr_h.read()),
                  static_cast<unsigned long>(uart.hw().cr.read()));
      std::printf("Type any character to round-trip it through real UART0 hardware loopback.\r\n");
    }

    // Interactive echo: USB CDC -> PL011 UART0 TX -> hardware loopback -> UART0 RX -> USB CDC
    const int ch = getchar_timeout_us(0);
    if (ch != PICO_ERROR_TIMEOUT) {
      uart.putc_raw(static_cast<std::uint8_t>(ch));
      const rp2040::RxFrame frame = uart.read_frame_blocking();
      if (frame.has_error()) {
        std::printf("[uart0 loopback] rx error (fe=%d pe=%d be=%d oe=%d)\r\n", frame.framing_error, frame.parity_error,
                    frame.break_error, frame.overrun_error);
      } else {
        std::printf("[uart0 loopback] '%c' (0x%02x)\r\n",
                    (frame.data >= 32 && frame.data < 127) ? static_cast<char>(frame.data) : '.', frame.data);
      }
    }

    // 1 Hz heartbeat: toggle GP25 via our Led driver and run a UART0 loopback check
    const std::uint64_t now_us = time_us_64();
    if (now_us >= next_heartbeat_us) {
      next_heartbeat_us = now_us + 1'000'000u;
      led.toggle();

      const auto probe = static_cast<std::uint8_t>('A' + (tick % 26u));
      uart.putc_raw(probe);
      const rp2040::RxFrame rx = uart.read_frame_blocking();
      const bool ok = !rx.has_error() && (rx.data == probe);

      if (stdio_usb_connected()) {
        std::printf("heartbeat #%lu | LED=%s | UART0 loopback '%c'->'%c' (%s)\r\n", static_cast<unsigned long>(++tick),
                    led.is_on() ? "ON " : "OFF", static_cast<char>(probe), static_cast<char>(rx.data),
                    ok ? "OK" : "FAIL");
      } else {
        ++tick;
      }
    }

    tight_loop_contents();
  }
}
