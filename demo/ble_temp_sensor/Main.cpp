// A Bluetooth LE temperature sensor on a Pico W (scripts/build --baremetal --board pico_w), for a phone's BLE app such
// as nRF Connect. It advertises the name "consulate" and takes one connection; SensorServices.hpp says what it offers.
// Anyone in range can connect and read the temperature; to pair, type in the passkey that the console shows. The
// console is UART0, GP0 (TX) / GP1 (RX), 115200 8N1.

#include <cstdint>
#include <optional>
#include <string_view>

#include "SensorServices.hpp"

#include "consulate/io/Format.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/ble/Peripheral.hpp"
#include "rp2040/board/PicoW.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/Uart.hpp"
#include "rp2040/wifi/Bluetooth.hpp"

namespace {

struct Console {
  static constexpr std::string_view kLineEnding = "\r\n";

  static void write(std::string_view text) noexcept {
    static auto uart = rp2040::board::pico_w::Uart0{};
    [[maybe_unused]] static const auto baud = uart.init({.baudrate = 115200u});  // once
    uart.puts(text);
  }
};

}  // namespace

struct consulate::io::DefaultSink {
  using type = Console;
};

namespace io = consulate::io;
namespace ble = rp2040::ble;
namespace wifi = rp2040::wifi;
using namespace std::chrono_literals;

namespace {

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo =
    info::entries<info::Description<"A temperature sensor over Bluetooth LE">,
                  info::Pins<"CYW43 power|CYW43 data|CYW43 CS|CYW43 clock", rp2040::board::pico_w::Radio>>;

}  // namespace

int main() {
  const auto timer = rp2040::hal::Timer{};
  const auto now_ms = [&] { return static_cast<std::uint32_t>(timer.now_us() / 1000u); };
  io::println();
  io::println("=== Consulate BLE temperature sensor ===");

  const auto radio = wifi::Bluetooth::start();
  auto sensor = demo::SensorServices{};
  if (!radio || !sensor.start(wifi::kCyw43Controller)) {
    io::println("Bluetooth did not start: {}", radio ? "no room for the services" : wifi::name(radio.error()));
    while (true) {
    }
  }
  auto led = rp2040::board::pico_w::OnboardLed{};
  led.init();

  using State = ble::Peripheral::State;
  auto shown = State::Starting;
  auto reading = consulate::time::Periodic{2s, timer.now_us()};
  auto shown_passkey = std::optional<std::uint32_t>{};
  auto was_encrypted = false;
  while (true) {
    ble::Peripheral::poll(now_ms());

    if (const auto state = ble::Peripheral::state(); state != shown) {
      shown = state;
      if (state == State::Connected) {
        io::println("Connected");
      } else if (state == State::Advertising) {
        io::println("Advertising as \"{}\"", demo::SensorServices::kName);
      } else if (state == State::Failed) {
        io::println("Bluetooth failed: reset the board");
      }
    }
    if (const auto passkey = ble::Peripheral::passkey(); passkey != shown_passkey) {
      shown_passkey = passkey;
      if (passkey) {
        io::println("Passkey: {:0>6}", *passkey);
      }
    }
    if (const auto encrypted = ble::Peripheral::encrypted(); encrypted != was_encrypted) {
      was_encrypted = encrypted;
      if (encrypted) {
        io::println("Encrypted");
      }
    }
    if (const auto lit = sensor.take_led_write(); lit && *lit != led.is_on()) {
      led.toggle();
      io::println("LED {}", *lit ? "on" : "off");
    }
    if (reading.due(timer.now_us())) {
      if (const auto sent = sensor.update_temperature()) {
        io::println("{} C sent", io::Fixed<1>{*sent});
      }
    }
  }
}
