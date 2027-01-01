// A Bluetooth LE temperature sensor on a Pico W (scripts/build --baremetal --board pico_w), for a phone's BLE app such
// as nRF Connect. It advertises the name "consulate" and takes one connection; SensorServices.hpp says what it offers.
// Anyone in range can connect and read the temperature; to pair, type in the passkey that the console shows. It
// remembers the last four devices, also after a reset; f on the console makes it forget them. The console is UART0,
// GP0 (TX) / GP1 (RX), 115200 8N1.

#include <cstdint>
#include <optional>
#include <string_view>

#include "SensorServices.hpp"

#include "ble/Peripheral.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/time/Periodic.hpp"
#include "cyw43/Bluetooth.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/PicoW.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/Uart.hpp"

namespace {

struct Console {
  static constexpr std::string_view kLineEnding = "\r\n";

  static auto& uart() noexcept {
    static auto instance = rp2040::board::pico_w::Uart0{};
    [[maybe_unused]] static const auto baud = instance.init({.baudrate = 115200u, .rx_pull_up = true});  // once
    return instance;
  }
  static void write(std::string_view text) noexcept { uart().puts(text); }
};

}  // namespace

struct consulate::io::DefaultSink {
  using type = Console;
};

namespace io = consulate::io;
using namespace std::chrono_literals;

namespace {

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo =
    info::entries<info::Description<"A temperature sensor over Bluetooth LE">,
                  info::Pins<"CYW43 power|CYW43 data|CYW43 CS|CYW43 clock", rp2040::board::pico_w::Radio>>;

// Says what has changed since the last time.
class Reporter {
 public:
  void update() noexcept {
    if (const auto state = ble::Peripheral::state(); state != shown_) {
      shown_ = state;
      print_state(state);
    }
    if (const auto passkey = ble::Peripheral::passkey(); passkey != shown_passkey_) {
      shown_passkey_ = passkey;
      if (passkey) {
        io::println("Passkey: {:0>6}", *passkey);
      }
    }
    report_bond();
  }

 private:
  using State = ble::Peripheral::State;

  void report_bond() noexcept {
    if (const auto encrypted = ble::Peripheral::encrypted(); encrypted != was_encrypted_) {
      was_encrypted_ = encrypted;
      if (encrypted) {
        io::println("Encrypted");
      }
    }
    if (const auto kept = ble::Peripheral::bonds_kept(); kept != were_kept_) {
      were_kept_ = kept;
      if (!kept) {
        io::println("{}", demo::kNotKept);
      }
    }
  }

  static void print_state(State state) noexcept {
    if (state == State::Connected) {
      io::println("Connected");
    } else if (state == State::Advertising) {
      io::println("Advertising as \"{}\"", demo::SensorServices::kName);
    } else if (state == State::Failed) {
      io::println("Bluetooth failed: reset the board");
    }
  }

  State shown_ = State::Starting;
  std::optional<std::uint32_t> shown_passkey_{};
  bool was_encrypted_ = false;
  bool were_kept_ = true;
};

void switch_led(auto& led, bool lit) noexcept {
  if (lit != led.is_on()) {
    led.toggle();
    io::println("LED {}", lit ? "on" : "off");
  }
}

void take_command() noexcept {
  if (Console::uart().is_readable() && Console::uart().read_frame_blocking().data == 'f') {
    io::println("{}", ble::Peripheral::forget_bonds() ? "Forgotten" : demo::kNotForgotten);
  }
}

void send_temperature(demo::SensorServices& sensor) noexcept {
  if (const auto sent = sensor.update_temperature()) {
    io::println("{} C sent", io::Fixed<1>{*sent});
  }
}

}  // namespace

int main() {
  const auto timer = rp2040::hal::Timer{};
  const auto now_ms = [&] {
    return static_cast<std::uint32_t>(timer.now_us() / 1000u);
  };
  io::println();
  io::println("=== Consulate BLE temperature sensor ===");

  const auto radio = cyw43::Bluetooth::start();
  auto sensor = demo::SensorServices{};
  if (!radio || !sensor.start(cyw43::kController)) {
    io::println("Bluetooth did not start: {}", radio ? "no room for the services" : wifi::name(radio.error()));
    while (true) {
    }
  }
  auto led = rp2040::board::pico_w::OnboardLed{};
  led.init();

  io::println("{} device(s) remembered; f forgets them", ble::Peripheral::bond_count());

  auto reporter = Reporter{};
  auto reading = consulate::time::Periodic{2s, timer.now_us()};
  while (true) {
    ble::Peripheral::poll(now_ms());

    reporter.update();
    if (const auto lit = sensor.take_led_write()) {
      switch_led(led, *lit);
    }
    take_command();
    if (reading.due(timer.now_us())) {
      send_temperature(sensor);
    }
    cyw43::Cyw43::wait(1000u);
  }
}
