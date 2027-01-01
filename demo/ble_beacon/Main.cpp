// A Bluetooth LE beacon on a Pico W (scripts/build --baremetal --board pico_w): it advertises the name "consulate" with
// the chip's temperature, and accepts no connections. A phone's BLE scanner app shows it. In the manufacturer data,
// after the test company ID FF FF: the temperature in tenths of a degree C (signed, 2 bytes) and a counter (1 byte),
// both least significant byte first. The console is UART0, GP0 (TX) / GP1 (RX), 115200 8N1. The LED, which is on the
// wireless chip too, changes with each new reading.

#include <array>
#include <cstdint>
#include <string_view>

#include "ble/Advertiser.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/time/Periodic.hpp"
#include "cyw43/Bluetooth.hpp"
#include "rp2040/BinaryInfo.hpp"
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
    [[maybe_unused]] static const auto baud = uart.init({.baudrate = 115200u});  // once
    uart.puts(text);
  }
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
    info::entries<info::Description<"Advertises the temperature over Bluetooth LE">,
                  info::Pins<"CYW43 power|CYW43 data|CYW43 CS|CYW43 clock", rp2040::board::pico_w::Radio>>;

constexpr auto kName = std::string_view{"consulate"};
constexpr auto kRetryUs = std::uint64_t{5'000'000u};  // after the advertising failed

[[nodiscard]] ble::AdvertisingData advertisement(std::int32_t temp_c_x10, std::uint8_t count) noexcept {
  const auto temperature = static_cast<std::uint16_t>(temp_c_x10);
  const auto values =
      std::array{static_cast<std::uint8_t>(temperature), static_cast<std::uint8_t>(temperature >> 8u), count};
  auto data = ble::AdvertisingData{};
  static_cast<void>(data.add_flags());
  static_cast<void>(data.add_name(kName));
  static_cast<void>(data.add_manufacturer_data(ble::AdvertisingData::kTestCompany, values));
  return data;
}

// The LED is at the wireless chip.
[[nodiscard]] bool start_radio(rp2040::board::pico_w::OnboardLed& led) noexcept {
  const auto radio = cyw43::Bluetooth::start();
  if (!radio) {
    io::println("Bluetooth did not start: {}", wifi::name(radio.error()));
    return false;
  }
  led.init();
  return true;
}

template <typename Advertiser>
void print_state(const Advertiser& advertiser, const ble::Address& address) noexcept {
  using State = typename Advertiser::State;
  if (advertiser.state() == State::Advertising) {
    io::println("Advertising as \"{}\" from {:02x}:{:02x}:{:02x}:{:02x}:{:02x}:{:02x}", kName, address[0], address[1],
                address[2], address[3], address[4], address[5]);
  } else if (advertiser.state() == State::Failed) {
    io::println("Advertising failed: {}", ble::name(advertiser.error()));
  }
}

}  // namespace

int main() {
  const auto timer = rp2040::hal::Timer{};
  io::println();
  io::println("=== Consulate BLE beacon ===");

  auto led = rp2040::board::pico_w::OnboardLed{};
  const auto has_radio = start_radio(led);

  rp2040::hal::Resets{}.reset_unreset_block_blocking<rp2040::hal::ResetBlock::Adc>();
  auto adc = rp2040::hal::Adc{};
  adc.enable().set_temp_sensor_enabled(true);
  const auto temperature = [&] {
    return adc.raw_to_temp_c_x10(adc.read_input(rp2040::hal::AdcInput::TempSensor));
  };

  const auto address = cyw43::Bluetooth::address();
  auto advertiser = ble::Advertiser{cyw43::kController};
  auto count = std::uint8_t{0u};
  if (has_radio) {
    advertiser.start(advertisement(temperature(), count).bytes());
  }
  auto shown = advertiser.state();
  auto retry_at = std::uint64_t{0u};
  auto reading = consulate::time::Periodic{2s, timer.now_us()};

  using State = decltype(advertiser)::State;
  while (true) {
    advertiser.update(timer.now_us());

    if (advertiser.state() != shown) {
      shown = advertiser.state();
      print_state(advertiser, address);
      if (shown == State::Failed) {
        retry_at = timer.now_us() + kRetryUs;
      }
    }
    if (shown == State::Failed && timer.now_us() >= retry_at) {
      advertiser.start(advertisement(temperature(), count).bytes());
      shown = advertiser.state();  // so that failing again is seen, and waits again
    }

    if (reading.due(timer.now_us()) && advertiser.state() == State::Advertising) {
      const auto temp_c_x10 = temperature();
      advertiser.set_data(advertisement(temp_c_x10, ++count).bytes());
      led.toggle();
      io::println("{} C (reading {})", io::Fixed<1>{temp_c_x10}, count);
    }
  }
}
