#include <cstdint>

#include "consulate/io/Format.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Adc.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/regs/svd/Sysinfo.hpp"
#include "rp2040/usb/UsbSerial.hpp"

using namespace consulate;

// Standalone bare-metal RP2040 USB CDC-ACM serial demo.
// Zero pico-sdk, zero newlib, zero printf, zero heap allocation:
//   - Upstream TinyUSB (hardware-agnostic core + CDC class only)
//   - Our pure C++23 RP2040 DCD (libs/rp2040/usb/TinyUsbDcd.cpp + hal::UsbDeviceController)
//   - Our C++23 UsbSerial wrapper + OnboardLed + Timer + Adc
//
// Connect with `./scripts/attach-serial --monitor` (or `tio /dev/ttyACM0`).

namespace {

void print_temp(const rp2040::usb::UsbSerial& usb, auto& adc) {
  const std::uint16_t raw = adc.read_input(rp2040::hal::AdcInput::TempSensor);
  const std::int32_t temp_x10 = adc.raw_to_temp_c_x10(raw);
  io::print(usb, "temp={:.2f} C (raw={})", io::Fixed<1>{temp_x10}, raw);
}

void print_banner(const rp2040::usb::UsbSerial& usb) {
  const std::uint32_t rev = rp2040::regs::svd::sysinfo().chip_id.read<rp2040::regs::svd::HwSysinfo::ChipId::Revision>();
  io::println(usb);
  io::println(usb, "==========================================");
  io::println(usb, " Consulate — RP2040 Bare-Metal USB CDC");
  io::println(usb, " Upstream TinyUSB + C++23 RP2040 DCD");
  io::println(usb, " Zero pico-sdk | Zero malloc | Zero printf");
  io::println(usb, " Silicon: RP2040 B{} @ 125 MHz (USB 48 MHz)", rev);
  io::println(usb, " Commands: [t]oggle LED, [r]ead temp, [i]nfo, [h]elp");
  io::println(usb, "==========================================");
}

}  // namespace

int main() {
  rp2040::board::pico::OnboardLed led;
  led.init(/*initial_on=*/false);
  rp2040::hal::Timer timer;

  // Bring ADC out of reset and enable the onboard temperature sensor.
  rp2040::hal::Resets resets;
  resets.reset_unreset_block_blocking<rp2040::hal::ResetBlock::Adc>();
  rp2040::hal::Adc adc;
  adc.enable();
  adc.set_temp_sensor_enabled(true);

  rp2040::usb::UsbSerial usb;

  bool was_connected = false;
  std::uint64_t last_heartbeat_us = timer.now_us();
  std::uint64_t last_blink_us = timer.now_us();
  std::uint32_t tick = 0u;

  while (true) {
    usb.poll();

    const std::uint64_t now = timer.now_us();
    const bool connected = usb.connected();

    if (connected && !was_connected) {
      was_connected = true;
      print_banner(usb);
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
    while (const auto byte = usb.read_byte()) {
      const char ch = static_cast<char>(*byte);
      switch (ch) {
        case 't':
        case 'T':
          led.toggle();
          io::println(usb, "LED -> {}", led.is_on() ? "ON" : "OFF");
          break;
        case 'r':
        case 'R':
          print_temp(usb, adc);
          io::println(usb);
          break;
        case 'i':
        case 'I':
          print_banner(usb);
          break;
        case 'h':
        case 'H':
          io::println(usb, "Commands: [t]oggle LED, [r]ead temp, [i]nfo, [h]elp (any other key echoes)");
          break;
        case '\r':
        case '\n':
          io::println(usb);
          break;
        default:
          io::println(usb, "echo: '{}' ({:#04x})", ch, *byte);
          break;
      }
    }

    // Print a status heartbeat every 2 seconds while a terminal is connected.
    if (connected && (now - last_heartbeat_us) >= 2'000'000u) {
      last_heartbeat_us = now;
      ++tick;
      led.toggle();
      io::print(usb, "[#{} uptime={}s] ", tick, static_cast<std::uint32_t>(now / 1'000'000u));
      print_temp(usb, adc);
      io::println(usb, " led={}", led.is_on() ? "ON" : "OFF");
    }
  }
}
