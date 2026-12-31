#include <cstdint>
#include <cstdio>

#include "pico/stdlib.h"
#include "rp2040/AtomicOps.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Clocks.hpp"
#include "rp2040/hal/PinPlan.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/Uart.hpp"
#include "rp2040/regs/types/Resets.hpp"

namespace {

// 100% native consulate::rp2040 platform adapter for rp2040::hal::Uart (zero hardware/* SDK calls).
struct NativeUart0Platform {
  std::uint32_t clock_hz() const noexcept { return rp2040::hal::Clocks{}.peri_clock_hz(); }
  void reset() const noexcept { rp2040::hal::Resets{}.reset_block<rp2040::hal::ResetBlock::Uart0>(); }
  void unreset() const noexcept { rp2040::hal::Resets{}.unreset_block_blocking<rp2040::hal::ResetBlock::Uart0>(); }
  void busy_wait_us(std::uint32_t us) const noexcept { rp2040::hal::Timer{}.busy_wait_us(us); }
  void tight_loop() const noexcept { tight_loop_contents(); }
};

// Sends a character through the loopback and prints what comes back.
void echo(auto& uart, std::uint8_t ch) {
  uart.putc_raw(ch);
  const rp2040::hal::RxFrame frame = uart.read_frame_blocking();
  if (frame.has_error()) {
    std::printf("[uart0 loopback] rx error (fe=%d pe=%d be=%d oe=%d)\r\n", frame.framing_error, frame.parity_error,
                frame.break_error, frame.overrun_error);
  } else {
    std::printf("[uart0 loopback] '%c' (0x%02x)\r\n",
                (frame.data >= 32 && frame.data < 127) ? static_cast<char>(frame.data) : '.', frame.data);
  }
}

void print_heartbeat(std::uint32_t tick, bool led_on, std::uint8_t probe, const rp2040::hal::RxFrame& rx) {
  const bool ok = !rx.has_error() && (rx.data == probe);
  std::printf("heartbeat #%lu | LED=%s | UART0 loopback '%c'->'%c' (%s)\r\n", static_cast<unsigned long>(tick),
              led_on ? "ON " : "OFF", static_cast<char>(probe), static_cast<char>(rx.data), ok ? "OK" : "FAIL");
}

}  // namespace

static_assert(rp2040::hal::pins_are_exclusive<rp2040::board::pico::LedPin, rp2040::board::pico::Uart0>());

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo =
    info::entries<info::Description<"UART0 loopback test, controlled over USB serial">,
                  info::Pins<"LED", rp2040::board::pico::LedPin>, info::Port<rp2040::board::pico::Uart0>>;

int main() {
  using Uart = rp2040::hal::Uart<rp2040::HwAtomicOps, NativeUart0Platform>;

  // USB CDC serial console (TinyUSB via pico_enable_stdio_usb)
  stdio_init_all();

  // Board devices & pins via rp2040::board::pico
  rp2040::board::pico::OnboardLed led;
  led.init(/*initial_on=*/false);

  rp2040::hal::GpioPin<rp2040::board::pico::kDefaultUart0TxPin> uart0_tx;
  rp2040::hal::GpioPin<rp2040::board::pico::kDefaultUart0RxPin> uart0_rx;
  uart0_tx.set_function(rp2040::hal::GpioFunction::Uart);
  uart0_rx.set_function(rp2040::hal::GpioFunction::Uart);

  // Initialize real PL011 UART0 silicon and enable internal hardware loopback
  NativeUart0Platform platform{};
  Uart uart(rp2040::regs::svd::uart<0>(), platform);
  const std::uint32_t actual_baud = uart.init({.baudrate = 115200});
  uart.set_loopback(true);

  rp2040::hal::Timer timer;
  std::uint32_t tick = 0;
  std::uint64_t next_heartbeat_us = timer.now_us() + 1'000'000u;
  bool banner_printed = false;

  while (true) {
    if (!banner_printed && stdio_usb_connected()) {
      banner_printed = true;
      std::printf("\r\n=== Consulate pico-sdk Demo (USB CDC + PL011 UART0 Loopback + SIO LED) ===\r\n");
      std::printf(
          "UART0 baud=%lu Hz | IBRD=%lu FBRD=%lu LCR_H=0x%02lx CR=0x%04lx\r\n", static_cast<unsigned long>(actual_baud),
          static_cast<unsigned long>(uart.regs().ibrd.read()), static_cast<unsigned long>(uart.regs().fbrd.read()),
          static_cast<unsigned long>(uart.regs().lcr_h.read()), static_cast<unsigned long>(uart.regs().cr.read()));
      std::printf("Type any character to round-trip it through real UART0 hardware loopback.\r\n");
    }

    const int ch = getchar_timeout_us(0);
    if (ch != PICO_ERROR_TIMEOUT) {
      echo(uart, static_cast<std::uint8_t>(ch));
    }

    const std::uint64_t now_us = timer.now_us();
    if (now_us >= next_heartbeat_us) {
      next_heartbeat_us = now_us + 1'000'000u;
      led.toggle();

      const auto probe = static_cast<std::uint8_t>('A' + (tick % 26u));
      uart.putc_raw(probe);
      const rp2040::hal::RxFrame rx = uart.read_frame_blocking();

      ++tick;
      if (stdio_usb_connected()) {
        print_heartbeat(tick, led.is_on(), probe, rx);
      }
    }

    tight_loop_contents();
  }
}
