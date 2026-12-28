#include <cstdint>
#include <cstdio>

#include "pico/stdlib.h"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Adc.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/regs/svd/Sysinfo.hpp"
#include "rp2040/regs/types/Resets.hpp"

// Interactive USB CDC-ACM serial demo running on top of pico-sdk USB stdio
// (side-by-side counterpart to demo/usb_serial/BareMetalMain.cpp).
//
// Connect with `./scripts/attach-serial --monitor` (or `tio /dev/ttyACM0`).

namespace {

void print_temp(auto& adc) {
  const std::uint16_t raw = adc.read_input(rp2040::hal::AdcInput::TempSensor);
  const std::int32_t temp_x10 = adc.raw_to_temp_c_x10(raw);
  const std::int32_t whole = temp_x10 / 10;
  const std::int32_t frac = (temp_x10 < 0 ? -temp_x10 : temp_x10) % 10;
  std::printf("temp=%ld.%ld0 C (raw=%u)", static_cast<long>(whole), static_cast<long>(frac), raw);
}

void print_banner() {
  const std::uint32_t rev = rp2040::regs::svd::sysinfo().chip_id.read<rp2040::regs::svd::HwSysinfo::ChipId::Revision>();
  std::printf("\r\n==========================================\r\n");
  std::printf(" Consulate — RP2040 pico-sdk USB CDC\r\n");
  std::printf(" pico_stdlib USB stdio (comparison target)\r\n");
  std::printf(" Silicon: RP2040 B%lu @ 125 MHz (USB 48 MHz)\r\n", static_cast<unsigned long>(rev));
  std::printf(" Commands: [t]oggle LED, [r]ead temp, [i]nfo, [h]elp\r\n");
  std::printf("==========================================\r\n");
}

}  // namespace

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo =
    info::entries<info::Description<"USB serial console">, info::Pins<"LED", rp2040::board::pico::LedPin>>;

int main() {
  stdio_init_all();

  rp2040::board::pico::OnboardLed led;
  led.init(/*initial_on=*/false);
  rp2040::hal::Timer timer;

  // Bring ADC out of reset and enable the onboard temperature sensor.
  rp2040::hal::Resets resets;
  resets.reset_unreset_block_blocking<rp2040::hal::ResetBlock::Adc>();
  rp2040::hal::Adc adc;
  adc.enable();
  adc.set_temp_sensor_enabled(true);

  bool was_connected = false;
  std::uint64_t last_heartbeat_us = timer.now_us();
  std::uint64_t last_blink_us = timer.now_us();
  std::uint32_t tick = 0u;

  while (true) {
    const std::uint64_t now = timer.now_us();
    const bool connected = stdio_usb_connected();

    if (connected && !was_connected) {
      was_connected = true;
      print_banner();
      last_heartbeat_us = now;
    } else if (!connected && was_connected) {
      was_connected = false;
    }

    // Slow LED heartbeat while waiting for a host terminal to connect.
    if (!connected && (now - last_blink_us) >= 500'000u) {
      last_blink_us = now;
      led.toggle();
    }

    // Service incoming interactive commands or echo characters.
    for (int ch = getchar_timeout_us(0); ch != PICO_ERROR_TIMEOUT; ch = getchar_timeout_us(0)) {
      switch (ch) {
        case 't':
        case 'T':
          led.toggle();
          std::printf("LED -> %s\r\n", led.is_on() ? "ON" : "OFF");
          break;
        case 'r':
        case 'R':
          print_temp(adc);
          std::printf("\r\n");
          break;
        case 'i':
        case 'I':
          print_banner();
          break;
        case 'h':
        case 'H':
          std::printf("Commands: [t]oggle LED, [r]ead temp, [i]nfo, [h]elp (any other key echoes)\r\n");
          break;
        case '\r':
        case '\n':
          std::printf("\r\n");
          break;
        default:
          std::printf("echo: '%c' (0x%02x)\r\n", static_cast<char>(ch), static_cast<unsigned>(ch & 0xff));
          break;
      }
    }

    // Print a status heartbeat every 2 seconds while a terminal is connected.
    if (connected && (now - last_heartbeat_us) >= 2'000'000u) {
      last_heartbeat_us = now;
      ++tick;
      led.toggle();
      std::printf("[#%lu uptime=%lus] ", static_cast<unsigned long>(tick),
                  static_cast<unsigned long>(now / 1'000'000u));
      print_temp(adc);
      std::printf(" led=%s\r\n", led.is_on() ? "ON" : "OFF");
    }

    tight_loop_contents();
  }
}
