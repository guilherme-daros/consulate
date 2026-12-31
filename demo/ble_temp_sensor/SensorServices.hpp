#ifndef CONSULATE_DEMO_SENSOR_SERVICES_HPP
#define CONSULATE_DEMO_SENSOR_SERVICES_HPP

// The GATT services of the BLE demos, and their advertisement:
//   - Environmental Sensing (0x181A) / Temperature (0x2A6E): read, or subscribe. Hundredths of a degree C, signed.
//   - Automation IO (0x1815) / Digital (0x2A56): write 1 or 0 to light the LED or not, and read it back. This one takes
//     pairing, with the passkey that the program shows; the temperature is open to all.
// The temperature is the RP2040's own.

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "rp2040/ble/Advertiser.hpp"
#include "rp2040/ble/Peripheral.hpp"
#include "rp2040/hal/Adc.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/regs/types/Resets.hpp"

namespace demo {

class SensorServices {
 public:
  static constexpr auto kName = std::string_view{"consulate"};

  // Once, and only one of these in a program. False if Bluetooth does not start; error() says why, if the chip did.
  [[nodiscard]] bool start() noexcept {
    using rp2040::ble::Peripheral;
    rp2040::hal::Resets{}.reset_unreset_block_blocking<rp2040::hal::ResetBlock::Adc>();
    adc_.enable().set_temp_sensor_enabled(true);

    if (const auto radio = Peripheral::init(kName); !radio) {
      error_ = radio.error();
      return false;
    }
    const auto off = std::array{std::uint8_t{0u}};
    auto added = Peripheral::allow_pairing(Peripheral::Pairing::Passkey);
    added = Peripheral::add_service(0x181au) && added;
    temperature_ = Peripheral::add_characteristic(0x2a6eu, {.read = true, .notify = true}, hundredths(read_temp_x10()));
    added = Peripheral::add_service(0x1815u) && added;
    light_ = Peripheral::add_characteristic(0x2a56u, {.read = true, .write = true, .secure = true}, off, on_led_write);

    auto advertisement = rp2040::ble::AdvertisingData{};
    added = advertisement.add_flags() && added;
    added = advertisement.add_name(kName) && added;
    constexpr auto kServices = std::array<std::uint8_t, 2>{0x1au, 0x18u};
    added = advertisement.add(0x03u, kServices) && added;  // the complete list of 16-bit services
    return added && temperature_ && light_ && Peripheral::start(advertisement.bytes());
  }

  [[nodiscard]] std::optional<rp2040::wifi::Cyw43Error> error() const noexcept { return error_; }

  // A new reading, in tenths of a degree, which it returns. Nothing if nobody has subscribed to it.
  std::optional<std::int32_t> update_temperature() noexcept {
    const auto temp_c_x10 = read_temp_x10();
    static_cast<void>(rp2040::ble::Peripheral::set_value(*temperature_, hundredths(temp_c_x10)));
    if (!rp2040::ble::Peripheral::subscribed(*temperature_)) {
      return std::nullopt;
    }
    return temp_c_x10;
  }

  // What has been written to the LED since the last call, if anything.
  [[nodiscard]] static std::optional<bool> take_led_write() noexcept {
    const auto written = led_written_;
    led_written_.reset();
    return written;
  }

  // What a read of the LED answers, for a program that switches it by other means too.
  void show_led(bool lit) noexcept {
    const auto value = std::array{static_cast<std::uint8_t>(lit ? 1u : 0u)};
    static_cast<void>(rp2040::ble::Peripheral::set_value(*light_, value));
  }

 private:
  static void on_led_write(std::span<const std::uint8_t> value) noexcept {
    led_written_ = !value.empty() && value[0] != 0u;
  }

  [[nodiscard]] static std::array<std::uint8_t, 2> hundredths(std::int32_t temp_c_x10) noexcept {
    const auto value = static_cast<std::uint16_t>(temp_c_x10 * 10);
    return {static_cast<std::uint8_t>(value), static_cast<std::uint8_t>(value >> 8u)};
  }

  [[nodiscard]] std::int32_t read_temp_x10() noexcept {
    return adc_.raw_to_temp_c_x10(adc_.read_input(rp2040::hal::AdcInput::TempSensor));
  }

  static inline std::optional<bool> led_written_;

  rp2040::hal::Adc<> adc_{};
  std::optional<rp2040::ble::Peripheral::Characteristic> temperature_{};
  std::optional<rp2040::ble::Peripheral::Characteristic> light_{};
  std::optional<rp2040::wifi::Cyw43Error> error_{};
};

}  // namespace demo

#endif
