#ifndef CONSULATE_DRIVERS_MAX7219_HPP
#define CONSULATE_DRIVERS_MAX7219_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>

#include "drivers/Concepts.hpp"

// Portable, chip-agnostic Maxim MAX7219 SPI 8x8 LED matrix / 8-digit 7-segment driver.
// Parameterized over any SpiBus + active-low OutputPin chip select.

namespace drivers {

template <SpiBus SpiBusT, OutputPin CsPinT>
class Max7219 {
 public:
  static constexpr auto kRowCount = std::uint8_t{8u};
  static constexpr auto kMaxIntensity = std::uint8_t{0x0fu};

  constexpr Max7219(SpiBusT& spi, CsPinT& cs) noexcept : spi_(spi), cs_(cs) {}

  Max7219(const Max7219&) = delete;
  Max7219& operator=(const Max7219&) = delete;

  [[nodiscard]] std::expected<void, BusError> init(std::uint8_t intensity = 0x07u) noexcept {
    cs_.init_output(true);

    if (const auto res = set_display_test(false); !res.has_value()) {
      return res;
    }
    if (const auto res = set_scan_limit(7u); !res.has_value()) {
      return res;
    }
    if (const auto res = set_decode_mode(0x00u); !res.has_value()) {
      return res;
    }
    if (const auto res = set_intensity(intensity); !res.has_value()) {
      return res;
    }
    if (const auto res = clear(); !res.has_value()) {
      return res;
    }
    return set_shutdown(false);
  }

  [[nodiscard]] std::expected<void, BusError> set_shutdown(bool shutdown) noexcept {
    return write_register(kRegShutdown, shutdown ? 0x00u : 0x01u);
  }

  [[nodiscard]] std::expected<void, BusError> set_display_test(bool enabled) noexcept {
    return write_register(kRegDisplayTest, enabled ? 0x01u : 0x00u);
  }

  [[nodiscard]] std::expected<void, BusError> set_decode_mode(std::uint8_t mask) noexcept {
    return write_register(kRegDecodeMode, mask);
  }

  [[nodiscard]] std::expected<void, BusError> set_scan_limit(std::uint8_t max_digit_0_to_7) noexcept {
    if (max_digit_0_to_7 >= kRowCount) {
      return std::unexpected(BusError::InvalidArg);
    }
    return write_register(kRegScanLimit, max_digit_0_to_7);
  }

  [[nodiscard]] std::expected<void, BusError> set_intensity(std::uint8_t level_0_to_15) noexcept {
    const auto clamped = level_0_to_15 > kMaxIntensity ? kMaxIntensity : level_0_to_15;
    return write_register(kRegIntensity, clamped);
  }

  [[nodiscard]] std::expected<void, BusError> set_row(std::uint8_t row_0_to_7, std::uint8_t pattern) noexcept {
    if (row_0_to_7 >= kRowCount) {
      return std::unexpected(BusError::InvalidArg);
    }
    return write_register(static_cast<std::uint8_t>(kRegDigit0 + row_0_to_7), pattern);
  }

  [[nodiscard]] std::expected<void, BusError> write_frame(const std::array<std::uint8_t, 8>& rows) noexcept {
    for (auto row = std::uint8_t{0u}; row < kRowCount; ++row) {
      if (const auto res = set_row(row, rows[row]); !res.has_value()) {
        return res;
      }
    }
    return {};
  }

  [[nodiscard]] std::expected<void, BusError> clear() noexcept {
    constexpr auto kEmpty = std::array<std::uint8_t, 8>{};
    return write_frame(kEmpty);
  }

  [[nodiscard]] std::expected<void, BusError> write_register(std::uint8_t reg, std::uint8_t data) noexcept {
    const auto frame = std::array<std::byte, 2>{std::byte{reg}, std::byte{data}};
    cs_.write(false);
    const auto res = spi_.write(frame);
    cs_.write(true);
    if (!res.has_value()) {
      return std::unexpected(res.error());
    }
    if (*res != frame.size()) {
      return std::unexpected(BusError::Timeout);
    }
    return {};
  }

 private:
  static constexpr auto kRegNoOp = std::uint8_t{0x00u};
  static constexpr auto kRegDigit0 = std::uint8_t{0x01u};
  static constexpr auto kRegDecodeMode = std::uint8_t{0x09u};
  static constexpr auto kRegIntensity = std::uint8_t{0x0au};
  static constexpr auto kRegScanLimit = std::uint8_t{0x0bu};
  static constexpr auto kRegShutdown = std::uint8_t{0x0cu};
  static constexpr auto kRegDisplayTest = std::uint8_t{0x0fu};

  SpiBusT& spi_;
  CsPinT& cs_;
};

}  // namespace drivers

#endif
