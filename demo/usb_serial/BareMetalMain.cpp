#include <cstdint>

#include "consulate/io/Commands.hpp"
#include "consulate/io/EdgeDetector.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/StatusLed.hpp"
#include "rp2040/hal/Adc.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/regs/svd/Sysinfo.hpp"
#include "rp2040/regs/types/Resets.hpp"
#include "rp2040/usb/UsbSerial.hpp"

using namespace consulate;
using namespace std::chrono_literals;

struct consulate::io::DefaultSink {
  using type = rp2040::usb::UsbSerial;
};

struct consulate::io::DefaultSource {
  using type = rp2040::usb::UsbSerial;
};

// Standalone bare-metal RP2040 USB CDC-ACM serial demo.
// Zero pico-sdk, zero newlib, zero printf, zero heap allocation:
//   - Upstream TinyUSB (hardware-agnostic core + CDC class only)
//   - Our pure C++23 RP2040 DCD (libs/rp2040/usb/TinyUsbDcd.cpp + hal::UsbDeviceController)
//   - Our C++23 UsbSerial wrapper + StatusLed + Timer + Adc
//
// Connect with `./scripts/attach-serial --monitor` (or `tio /dev/ttyACM0`).

namespace {

void print_temp(auto& adc) {
  const std::uint16_t raw = adc.read_input(rp2040::hal::AdcInput::TempSensor);
  const std::int32_t temp_x10 = adc.raw_to_temp_c_x10(raw);
  io::print("temp={:.2f} C (raw={})", io::Fixed<1>{temp_x10}, raw);
}

void print_banner() {
  const std::uint32_t rev = rp2040::regs::svd::sysinfo().chip_id.read<rp2040::regs::svd::HwSysinfo::ChipId::Revision>();
  io::println();
  io::println("==========================================");
  io::println(" Consulate — RP2040 Bare-Metal USB CDC");
  io::println(" Upstream TinyUSB + C++23 RP2040 DCD");
  io::println(" Zero pico-sdk | Zero malloc | Zero printf");
  io::println(" Silicon: RP2040 B{} @ 125 MHz (USB 48 MHz)", rev);
  io::println("==========================================");
}

}  // namespace

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo =
    info::entries<info::Description<"USB serial console">, info::Pins<"LED", rp2040::board::StatusLedPin>>;

int main() {
  rp2040::board::StatusLed led;
  led.init(/*initial_on=*/false);
  rp2040::hal::Timer timer;

  // Bring ADC out of reset and enable the onboard temperature sensor.
  rp2040::hal::Resets resets;
  resets.reset_unreset_block_blocking<rp2040::hal::ResetBlock::Adc>();
  rp2040::hal::Adc adc;
  adc.enable().set_temp_sensor_enabled(true);

  rp2040::usb::UsbSerial usb;

  auto commands = io::CommandTable{
      io::Command{"t", "toggle LED",
                  [&] {
                    led.toggle();
                    io::println("LED -> {}", led.is_on() ? "ON" : "OFF");
                  }},
      io::Command{"r", "read temp",
                  [&] {
                    print_temp(adc);
                    io::println();
                  }},
      io::Command{"i", "info",
                  [] {
                    print_banner();
                  }},
      io::HelpCommand{"h"},
      io::Command{"\r\n", "",
                  [] {
                    io::println();
                  }},
  };

  auto link = io::EdgeDetector{};
  auto heartbeat = time::Periodic{2s, timer.now_us()};
  auto waiting_blink = time::Periodic{500ms, timer.now_us()};
  std::uint32_t tick = 0u;

  while (true) {
    usb.poll();

    const std::uint64_t now = timer.now_us();
    const bool connected = usb.connected();

    if (link.update(connected) == io::Edge::Rising) {
      print_banner();
      commands.print_help();
      heartbeat.restart(now);
    }

    // Slow LED heartbeat while waiting for a host terminal to connect.
    if (!connected && waiting_blink.due(now)) {
      led.toggle();
    }

    // Run interactive commands; any other key is echoed back.
    commands.poll([](char ch) {
      io::println("echo: '{}' ({:#04x})", ch, static_cast<std::uint8_t>(ch));
    });

    // Print a status heartbeat every 2 seconds while a terminal is connected.
    if (connected && heartbeat.due(now)) {
      ++tick;
      led.toggle();
      io::print("[#{} uptime={}s] ", tick, static_cast<std::uint32_t>(now / 1'000'000u));
      print_temp(adc);
      io::println(" led={}", led.is_on() ? "ON" : "OFF");
    }
  }
}
