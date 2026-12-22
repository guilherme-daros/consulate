#ifndef CONSULATE_RP2040_USB_USB_SERIAL_HPP
#define CONSULATE_RP2040_USB_USB_SERIAL_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

extern "C" {
#include "tusb.h"
}

// Idiomatic C++23 RAII wrapper around upstream TinyUSB CDC-ACM, backed by our
// pure C++23 RP2040 DCD (libs/rp2040/usb/TinyUsbDcd.cpp). Zero pico-sdk, zero
// heap allocation, and zero newlib/printf dependency.

namespace rp2040::usb {

class UsbSerial {
 public:
  static constexpr std::string_view kLineEnding = "\r\n";

  // Initializes the TinyUSB device stack on root hub port 0 if not already active.
  UsbSerial() noexcept : active_(!tusb_inited() && tusb_rhport_init(0u, nullptr)) {}

  ~UsbSerial() noexcept {
    if (active_) {
      tud_deinit(0u);
    }
  }

  UsbSerial(const UsbSerial&) = delete;
  UsbSerial& operator=(const UsbSerial&) = delete;

  UsbSerial(UsbSerial&& other) noexcept : active_(other.active_) { other.active_ = false; }

  UsbSerial& operator=(UsbSerial&& other) noexcept {
    if (this != &other) {
      if (active_) {
        tud_deinit(0u);
      }
      active_ = other.active_;
      other.active_ = false;
    }
    return *this;
  }

  // Must be called regularly from the main loop (or a coroutine) to service USB events.
  static void poll() noexcept { tud_task(); }

  [[nodiscard]] bool ok() const noexcept { return active_ || tusb_inited(); }

  // Drops off the bus / comes back (D+ pull-up), so the host sees an unplug and replug. Used around low-power modes.
  static void disconnect() noexcept { (void)tud_disconnect(); }
  static void reconnect() noexcept { (void)tud_connect(); }

  // True once the USB host has enumerated the device (SET_CONFIGURATION received).
  [[nodiscard]] static bool mounted() noexcept { return tud_mounted(); }

  // True once a host serial terminal (tio, picocom, etc.) asserts DTR.
  [[nodiscard]] static bool connected() noexcept { return tud_cdc_connected(); }

  [[nodiscard]] static std::uint32_t available() noexcept { return tud_cdc_available(); }

  [[nodiscard]] static std::uint32_t write_available() noexcept { return tud_cdc_write_available(); }

  static void flush() noexcept { (void)tud_cdc_write_flush(); }

  // Non-blocking byte write; returns number of bytes enqueued into the TinyUSB TX FIFO.
  static std::size_t write(std::span<const std::byte> data) noexcept {
    if (data.empty()) {
      return 0u;
    }
    return static_cast<std::size_t>(tud_cdc_write(data.data(), static_cast<std::uint32_t>(data.size())));
  }

  static std::size_t write(std::string_view text) noexcept {
    if (text.empty()) {
      return 0u;
    }
    return static_cast<std::size_t>(tud_cdc_write(text.data(), static_cast<std::uint32_t>(text.size())));
  }

  // Blocking-until-queued write that pumps tud_task() while the host is connected.
  // Returns immediately if the host disconnects so firmware never hangs.
  static void write_all(std::string_view text) noexcept {
    std::size_t offset = 0u;
    while (offset < text.size() && connected()) {
      const std::size_t written = write(std::string_view(text.data() + offset, text.size() - offset));
      offset += written;
      flush();
      poll();
    }
  }

  void writeln(std::string_view text = {}) const noexcept {
    write_all(text);
    write_all("\r\n");
  }

  void write_char(char ch) const noexcept {
    const char buf[1]{ch};
    write_all(std::string_view(buf, 1u));
  }

  void write_uint(std::uint32_t value) const noexcept {
    std::array<char, 10> digits{};
    std::size_t pos = digits.size();
    do {
      digits[--pos] = static_cast<char>('0' + (value % 10u));
      value /= 10u;
    } while (value != 0u);
    write_all(std::string_view(&digits[pos], digits.size() - pos));
  }

  void write_int(std::int32_t value) const noexcept {
    if (value < 0) {
      write_char('-');
      const std::uint32_t mag = static_cast<std::uint32_t>(-(value + 1)) + 1u;
      write_uint(mag);
    } else {
      write_uint(static_cast<std::uint32_t>(value));
    }
  }

  void write_hex(std::uint32_t value, std::size_t min_digits = 8u) const noexcept {
    constexpr char kHex[] = "0123456789abcdef";
    std::array<char, 8> digits{};
    std::size_t pos = digits.size();
    do {
      digits[--pos] = kHex[value & 0x0fu];
      value >>= 4u;
    } while (value != 0u);
    while (digits.size() - pos < min_digits && pos > 0u) {
      digits[--pos] = '0';
    }
    write_all("0x");
    write_all(std::string_view(&digits[pos], digits.size() - pos));
  }

  // Formats a scaled integer in tenths (e.g. 245 -> "24.5").
  void write_fixed_10(std::int32_t tenths) const noexcept {
    if (tenths < 0) {
      write_char('-');
      tenths = -tenths;
    }
    const auto whole = static_cast<std::uint32_t>(tenths / 10);
    const auto frac = static_cast<std::uint32_t>(tenths % 10);
    write_uint(whole);
    write_char('.');
    write_uint(frac);
  }

  // Formats a scaled integer (e.g. centidegrees 2345 with scale=100 -> "23.45").
  void write_fixed_100(std::int32_t hundredths) const noexcept {
    if (hundredths < 0) {
      write_char('-');
      hundredths = -hundredths;
    }
    const auto whole = static_cast<std::uint32_t>(hundredths / 100);
    const auto frac = static_cast<std::uint32_t>(hundredths % 100);
    write_uint(whole);
    write_char('.');
    if (frac < 10u) {
      write_char('0');
    }
    write_uint(frac);
  }

  // Non-blocking read into caller buffer.
  std::size_t read(std::span<std::byte> out) const noexcept {
    if (out.empty()) {
      return 0u;
    }
    return static_cast<std::size_t>(tud_cdc_read(out.data(), static_cast<std::uint32_t>(out.size())));
  }

  [[nodiscard]] static std::optional<std::uint8_t> read_byte() noexcept {
    if (available() == 0u) {
      return std::nullopt;
    }
    const std::int32_t ch = tud_cdc_read_char();
    if (ch < 0) {
      return std::nullopt;
    }
    return static_cast<std::uint8_t>(ch);
  }

 private:
  bool active_ = false;
};

}  // namespace rp2040::usb

#endif
