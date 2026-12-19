#ifndef CONSULATE_RP2040_USB_USB_HOST_HPP
#define CONSULATE_RP2040_USB_USB_HOST_HPP

#include <array>
#include <cstdint>
#include <optional>

#include "rp2040/hal/UsbHost.hpp"
#include "rp2040/usb/HidProtocol.hpp"

extern "C" {
#include "host/hcd.h"
#include "tusb.h"
}

// Idiomatic C++23 RAII wrapper around upstream TinyUSB Host (USBH + Hub + HID Host),
// backed by our pure C++23 RP2040 HCD (libs/rp2040/usb/TinyUsbHcd.cpp).
// Zero pico-sdk, zero heap allocation, and zero newlib/printf dependency.

namespace rp2040::usb {

enum class HidHostProtocol : std::uint8_t {
  None = 0u,
  Keyboard = 1u,
  Mouse = 2u,
};

enum class HidHostEventKind : std::uint8_t {
  DeviceMounted = 0u,
  DeviceUnmounted = 1u,
  HidMounted = 2u,
  HidUnmounted = 3u,
  KeyboardReport = 4u,
  MouseReport = 5u,
  RawReport = 6u,
};

struct HidHostEvent {
  HidHostEventKind kind = HidHostEventKind::DeviceMounted;
  std::uint8_t dev_addr = 0u;
  std::uint8_t instance = 0u;
  std::uint16_t vid = 0u;
  std::uint16_t pid = 0u;
  HidHostProtocol protocol = HidHostProtocol::None;
  HidKeyboardReport keyboard{};
  HidMouseReport mouse{};
  std::array<std::uint8_t, 8> raw{};
  std::uint16_t raw_len = 0u;
};

namespace detail {

[[nodiscard]] std::optional<HidHostEvent> pop_hid_host_event() noexcept;
[[nodiscard]] std::uint32_t hid_host_dropped_events() noexcept;
[[nodiscard]] bool send_hid_keyboard_leds(std::uint8_t dev_addr, std::uint8_t instance,
                                          std::uint8_t led_flags) noexcept;

}  // namespace detail

class UsbHost {
 public:
  // Initializes the TinyUSB host stack on root hub port 0 if not already active.
  UsbHost() noexcept : active_(!tuh_inited() && tuh_init(0u)) {}

  ~UsbHost() noexcept {
    if (active_) {
      tuh_deinit(0u);
    }
  }

  UsbHost(const UsbHost&) = delete;
  UsbHost& operator=(const UsbHost&) = delete;

  UsbHost(UsbHost&& other) noexcept : active_(other.active_) { other.active_ = false; }

  UsbHost& operator=(UsbHost&& other) noexcept {
    if (this != &other) {
      if (active_) {
        tuh_deinit(0u);
      }
      active_ = other.active_;
      other.active_ = false;
    }
    return *this;
  }

  // Must be called regularly from the main loop to process TinyUSB host events without blocking.
  static void poll() noexcept { tuh_task_ext(0u, false); }

  [[nodiscard]] bool ok() const noexcept { return active_ || tuh_inited(); }

  [[nodiscard]] static bool port_connected() noexcept { return hcd_port_connect_status(0u); }

  [[nodiscard]] static hal::UsbHostSpeed port_speed() noexcept {
    switch (hcd_port_speed_get(0u)) {
      case TUSB_SPEED_LOW:
        return hal::UsbHostSpeed::Low;
      case TUSB_SPEED_FULL:
        return hal::UsbHostSpeed::Full;
      default:
        return hal::UsbHostSpeed::Disconnected;
    }
  }

  [[nodiscard]] static std::uint32_t frame_number() noexcept { return hcd_frame_number(0u); }

  [[nodiscard]] static std::uint8_t mounted_hid_count() noexcept { return tuh_hid_itf_get_total_count(); }

  [[nodiscard]] static std::optional<HidHostEvent> next_event() noexcept { return detail::pop_hid_host_event(); }

  [[nodiscard]] static std::uint32_t dropped_events() noexcept { return detail::hid_host_dropped_events(); }

  static bool set_keyboard_leds(std::uint8_t dev_addr, std::uint8_t instance, std::uint8_t led_flags) noexcept {
    return detail::send_hid_keyboard_leds(dev_addr, instance, led_flags);
  }

 private:
  bool active_ = false;
};

}  // namespace rp2040::usb

#endif
