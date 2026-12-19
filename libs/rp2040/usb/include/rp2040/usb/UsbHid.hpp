#ifndef CONSULATE_RP2040_USB_USB_HID_HPP
#define CONSULATE_RP2040_USB_USB_HID_HPP

#include <cstdint>

#include "rp2040/usb/HidProtocol.hpp"

extern "C" {
#include "tusb.h"
}

// Idiomatic C++23 wrapper around upstream TinyUSB HID device class (Keyboard, Mouse, Consumer Control).
// Designed as a lightweight class facet that composes cleanly alongside UsbSerial (which initializes TinyUSB).

namespace rp2040::usb {

namespace detail {

[[nodiscard]] std::uint8_t hid_led_flags() noexcept;

}  // namespace detail

class UsbHid {
 public:
  [[nodiscard]] static bool mounted() noexcept { return tud_mounted(); }

  [[nodiscard]] static bool ready() noexcept { return tud_hid_ready(); }

  static bool send_keyboard(const HidKeyboardReport& report) noexcept {
    if (!ready()) {
      return false;
    }
    const auto bytes = report.to_bytes();
    return tud_hid_report(static_cast<std::uint8_t>(HidReportId::Keyboard), bytes.data(),
                          static_cast<std::uint16_t>(bytes.size()));
  }

  static bool release_keys() noexcept {
    const auto empty = HidKeyboardReport{};
    return send_keyboard(empty);
  }

  static bool send_mouse(const HidMouseReport& report) noexcept {
    if (!ready()) {
      return false;
    }
    const auto bytes = report.to_bytes();
    return tud_hid_report(static_cast<std::uint8_t>(HidReportId::Mouse), bytes.data(),
                          static_cast<std::uint16_t>(bytes.size()));
  }

  static bool send_consumer(std::uint16_t usage) noexcept {
    if (!ready()) {
      return false;
    }
    const auto report = HidConsumerReport{.usage = usage};
    const auto bytes = report.to_bytes();
    return tud_hid_report(static_cast<std::uint8_t>(HidReportId::Consumer), bytes.data(),
                          static_cast<std::uint16_t>(bytes.size()));
  }

  // Latest keyboard OUTPUT report LED bitmask from host (see HidLedFlags).
  [[nodiscard]] static std::uint8_t led_flags() noexcept { return detail::hid_led_flags(); }
};

}  // namespace rp2040::usb

#endif
