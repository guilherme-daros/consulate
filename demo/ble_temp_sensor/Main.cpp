// A Bluetooth LE temperature sensor on a Pico W (scripts/build --baremetal --board pico_w), for a phone's BLE app such
// as nRF Connect. It advertises the name "consulate" and takes one connection. It offers:
//   - Environmental Sensing (0x181A) / Temperature (0x2A6E): read, or subscribe. Hundredths of a degree C, signed.
//   - Automation IO (0x1815) / Digital (0x2A56): write 1 or 0 to light the LED or not, and read it back.
// Anyone in range can connect. The console is UART0, GP0 (TX) / GP1 (RX), 115200 8N1.

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

#include "consulate/io/Format.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/ble/Advertiser.hpp"
#include "rp2040/ble/Peripheral.hpp"
#include "rp2040/board/PicoW.hpp"
#include "rp2040/hal/Adc.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/Uart.hpp"
#include "rp2040/regs/types/Resets.hpp"

namespace {

struct Console {
  static constexpr std::string_view kLineEnding = "\r\n";

  static void write(std::string_view text) noexcept {
    static auto uart = rp2040::board::pico_w::Uart0{};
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
constexpr auto kInfo = info::entries<info::Description<"A temperature sensor over Bluetooth LE">,
                                     info::Pins<"CYW43 power|CYW43 data|CYW43 CS|CYW43 clock", wifi::Cyw43>>;

constexpr auto kName = std::string_view{"consulate"};
constexpr auto kEnvironmentalSensing = std::uint16_t{0x181au};
constexpr auto kTemperature = std::uint16_t{0x2a6eu};
constexpr auto kAutomationIo = std::uint16_t{0x1815u};
constexpr auto kDigital = std::uint16_t{0x2a56u};

bool g_led_wanted = false;

void on_led_write(std::span<const std::uint8_t> value) noexcept { g_led_wanted = !value.empty() && value[0] != 0u; }

[[nodiscard]] std::array<std::uint8_t, 2> hundredths(std::int32_t temp_c_x10) noexcept {
  const auto value = static_cast<std::uint16_t>(temp_c_x10 * 10);
  return {static_cast<std::uint8_t>(value), static_cast<std::uint8_t>(value >> 8u)};
}

}  // namespace

int main() {
  const auto timer = rp2040::hal::Timer{};
  const auto now_ms = [&] { return static_cast<std::uint32_t>(timer.now_us() / 1000u); };
  io::println();
  io::println("=== Consulate BLE temperature sensor ===");

  rp2040::hal::Resets{}.reset_unreset_block_blocking<rp2040::hal::ResetBlock::Adc>();
  auto adc = rp2040::hal::Adc{};
  adc.enable().set_temp_sensor_enabled(true);
  const auto temperature_x10 = [&] { return adc.raw_to_temp_c_x10(adc.read_input(rp2040::hal::AdcInput::TempSensor)); };

  const auto radio = ble::Peripheral::init(kName);
  if (!radio) {
    io::println("Bluetooth did not start: {}", wifi::name(radio.error()));
    while (true) {
    }
  }
  auto led = rp2040::board::pico_w::OnboardLed{};
  led.init();

  const auto off = std::array{std::uint8_t{0u}};
  auto added = ble::Peripheral::add_service(kEnvironmentalSensing);
  const auto temperature =
      ble::Peripheral::add_characteristic(kTemperature, {.read = true, .notify = true}, hundredths(temperature_x10()));
  added = ble::Peripheral::add_service(kAutomationIo) && added;
  const auto light = ble::Peripheral::add_characteristic(kDigital, {.read = true, .write = true}, off, on_led_write);

  auto advertisement = ble::AdvertisingData{};
  added = advertisement.add_flags() && added;
  added = advertisement.add_name(kName) && added;
  constexpr auto kServices = std::array<std::uint8_t, 2>{0x1au, 0x18u};
  added = advertisement.add(0x03u, kServices) && added;  // the complete list of 16-bit services

  if (!added || !temperature || !light || !ble::Peripheral::start(advertisement.bytes())) {
    io::println("The services do not fit");
    while (true) {
    }
  }

  using State = ble::Peripheral::State;
  auto shown = State::Starting;
  auto lit = false;
  auto reading = consulate::time::Periodic{2s, timer.now_us()};
  while (true) {
    ble::Peripheral::poll(now_ms());

    if (const auto state = ble::Peripheral::state(); state != shown) {
      shown = state;
      if (state == State::Connected) {
        io::println("Connected");
      } else if (state == State::Advertising) {
        io::println("Advertising as \"{}\"", kName);
      } else if (state == State::Failed) {
        io::println("Bluetooth failed: reset the board");
      }
    }
    if (g_led_wanted != lit) {
      lit = g_led_wanted;
      lit ? led.on() : led.off();
      io::println("LED {}", lit ? "on" : "off");
    }
    if (reading.due(timer.now_us())) {
      const auto temp_c_x10 = temperature_x10();
      static_cast<void>(ble::Peripheral::set_value(*temperature, hundredths(temp_c_x10)));
      if (ble::Peripheral::subscribed(*temperature)) {
        io::println("{} C sent", io::Fixed<1>{temp_c_x10});
      }
    }
  }
}
