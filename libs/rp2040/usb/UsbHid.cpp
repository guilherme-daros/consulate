#include "rp2040/usb/UsbHid.hpp"

#include <cstddef>
#include <cstdint>

extern "C" {
#include "tusb.h"
}

namespace {

volatile std::uint8_t g_hid_led_flags = 0u;

[[nodiscard]] std::uint16_t input_report_size(std::uint8_t report_id) noexcept {
  switch (report_id) {
    case static_cast<std::uint8_t>(rp2040::usb::HidReportId::Keyboard):
      return 8u;
    case static_cast<std::uint8_t>(rp2040::usb::HidReportId::Mouse):
      return 5u;
    case static_cast<std::uint8_t>(rp2040::usb::HidReportId::Consumer):
      return 2u;
    default:
      return 0u;
  }
}

}  // namespace

namespace rp2040::usb::detail {

std::uint8_t hid_led_flags() noexcept { return g_hid_led_flags; }

}  // namespace rp2040::usb::detail

extern "C" {

uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type, uint8_t* buffer,
                               uint16_t reqlen) {
  (void)instance;
  if (buffer == nullptr || reqlen == 0u) {
    return 0u;
  }

  if (report_type == HID_REPORT_TYPE_INPUT) {
    const auto report_len = input_report_size(report_id);
    if (report_len == 0u) {
      return 0u;
    }
    const auto len = (reqlen < report_len) ? reqlen : report_len;
    for (auto i = std::size_t{0u}; i < len; ++i) {
      buffer[i] = 0u;
    }
    return len;
  }

  if (report_type == HID_REPORT_TYPE_OUTPUT) {
    const auto kbd_id = static_cast<std::uint8_t>(rp2040::usb::HidReportId::Keyboard);
    if (report_id == kbd_id || report_id == 0u) {
      buffer[0] = g_hid_led_flags;
      return 1u;
    }
  }

  return 0u;
}

void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type, uint8_t const* buffer,
                           uint16_t bufsize) {
  (void)instance;
  if (report_type != HID_REPORT_TYPE_OUTPUT || buffer == nullptr || bufsize == 0u) {
    return;
  }
  const auto kbd_id = static_cast<std::uint8_t>(rp2040::usb::HidReportId::Keyboard);
  if (report_id == kbd_id) {
    g_hid_led_flags = buffer[0];
  } else if (report_id == 0u) {
    if (bufsize >= 2u && buffer[0] == kbd_id) {
      g_hid_led_flags = buffer[1];
    } else if (bufsize == 1u) {
      g_hid_led_flags = buffer[0];
    }
  }
}

}  // extern "C"
