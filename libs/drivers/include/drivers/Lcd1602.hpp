#ifndef CONSULATE_DRIVERS_LCD1602_HPP
#define CONSULATE_DRIVERS_LCD1602_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <string_view>

#include "drivers/Concepts.hpp"

// Portable, chip-agnostic Hitachi HD44780 character LCD driver over a PCF8574
// I2C 8-bit GPIO expander backpack (4-bit mode, write-only).
//
// Standard PCF8574 backpack pinout:
//   P0 = RS (0x01), P1 = RW (0x02, held 0), P2 = EN (0x04),
//   P3 = Backlight (0x08), P4..P7 = D4..D7.

namespace drivers {

template <I2cBus BusT, DelayTimer TimerT, std::uint8_t Cols = 16u, std::uint8_t Rows = 2u>
class Lcd1602 {
  static_assert(Cols > 0u && Cols <= 40u && Rows >= 1u && Rows <= 4u &&
                    static_cast<std::uint16_t>(Cols) * static_cast<std::uint16_t>(Rows) <= 80u,
                "Lcd1602 supports 1..4 rows, 1..40 columns, and <= 80 total DDRAM characters");

 public:
  static constexpr auto kDefaultAddr = std::uint8_t{0x27u};
  static constexpr auto kSecondaryAddr = std::uint8_t{0x3fu};
  static constexpr auto kCols = Cols;
  static constexpr auto kRows = Rows;

  static constexpr auto kPinRs = std::uint8_t{0x01u};
  static constexpr auto kPinRw = std::uint8_t{0x02u};
  static constexpr auto kPinEn = std::uint8_t{0x04u};
  static constexpr auto kPinBacklight = std::uint8_t{0x08u};

  constexpr Lcd1602(BusT& bus, const TimerT& timer, std::uint8_t addr = kDefaultAddr) noexcept
      : bus_(bus), timer_(timer), addr_(addr) {}

  Lcd1602(const Lcd1602&) = delete;
  Lcd1602& operator=(const Lcd1602&) = delete;

  [[nodiscard]] std::expected<void, BusError> init(bool backlight = true) noexcept {
    backlight_ = backlight;
    ddram_addr_ = 0u;

    // HD44780 datasheet Figure 24: wait >40 ms after Vcc rises to 2.7 V.
    timer_.busy_wait_us(50'000u);

    // Ensure expander lines start idle (EN=0, RW=0, RS=0, backlight configured)
    // and let any PCF8574 POR EN: 1 -> 0 falling edge settle before strobing.
    if (const auto res = write_expander(backlight_mask()); !res.has_value()) {
      return res;
    }
    timer_.busy_wait_us(1'000u);

    if (const auto res = enter_4bit_mode(); !res.has_value()) {
      return res;
    }

    // Now in 4-bit interface mode: send full 8-bit configuration commands.
    constexpr auto kFuncSet = static_cast<std::uint8_t>(0x20u | (Rows > 1u ? 0x08u : 0x00u));
    if (const auto res = write_command(kFuncSet); !res.has_value()) {
      return res;
    }
    if (const auto res = write_command(0x08u); !res.has_value()) {  // Display OFF
      return res;
    }
    if (const auto res = clear(); !res.has_value()) {
      return res;
    }
    if (const auto res = write_command(0x06u); !res.has_value()) {  // Entry mode: increment, no shift
      return res;
    }
    return set_display(true, false, false);
  }

  [[nodiscard]] std::expected<void, BusError> clear() noexcept {
    if (const auto res = write_command(0x01u); !res.has_value()) {
      return res;
    }
    ddram_addr_ = 0u;
    timer_.busy_wait_us(2'000u);
    return {};
  }

  [[nodiscard]] std::expected<void, BusError> home() noexcept {
    if (const auto res = write_command(0x02u); !res.has_value()) {
      return res;
    }
    ddram_addr_ = 0u;
    timer_.busy_wait_us(2'000u);
    return {};
  }

  [[nodiscard]] std::expected<void, BusError> set_backlight(bool on) noexcept {
    backlight_ = on;
    return write_expander(backlight_mask());
  }

  [[nodiscard]] std::expected<void, BusError> set_display(bool display_on, bool cursor_on = false,
                                                          bool blink_on = false) noexcept {
    const auto cmd = static_cast<std::uint8_t>(0x08u | (display_on ? 0x04u : 0x00u) | (cursor_on ? 0x02u : 0x00u) |
                                               (blink_on ? 0x01u : 0x00u));
    return write_command(cmd);
  }

  [[nodiscard]] std::expected<void, BusError> set_cursor(std::uint8_t col, std::uint8_t row) noexcept {
    if (col >= Cols || row >= Rows) {
      return std::unexpected(BusError::InvalidArg);
    }
    constexpr auto kRowOffsets = std::array<std::uint8_t, 4>{
        0x00u,
        0x40u,
        Cols,
        static_cast<std::uint8_t>(0x40u + Cols),
    };
    const auto ddram_addr = static_cast<std::uint8_t>(kRowOffsets[row] + col);
    if (const auto res = write_command(static_cast<std::uint8_t>(0x80u | ddram_addr)); !res.has_value()) {
      return res;
    }
    ddram_addr_ = static_cast<std::uint8_t>(ddram_addr & 0x7fu);
    return {};
  }

  // The address the HD44780 moves to after a data write: the 40 characters of a line end at 0x27 (0x67), then it jumps
  // to the other line's start (0x40, or back to 0x00), whatever the visible number of columns.
  [[nodiscard]] static constexpr std::uint8_t next_ddram_addr(std::uint8_t addr) noexcept {
    const auto next = static_cast<std::uint8_t>((addr + 1u) & 0x7fu);
    if (next == 0x28u) {
      return 0x40u;
    }
    return next == 0x68u ? std::uint8_t{0x00u} : next;
  }

  [[nodiscard]] std::expected<void, BusError> write_char(char c) noexcept {
    if (const auto res = write_byte(static_cast<std::uint8_t>(c), true); !res.has_value()) {
      return res;
    }
    ddram_addr_ = next_ddram_addr(ddram_addr_);
    return {};
  }

  [[nodiscard]] std::expected<void, BusError> print(std::string_view text) noexcept {
    for (const auto ch : text) {
      if (const auto res = write_char(ch); !res.has_value()) {
        return res;
      }
    }
    return {};
  }

  [[nodiscard]] std::expected<void, BusError> create_char(std::uint8_t slot_0_to_7,
                                                          const std::array<std::uint8_t, 8>& bitmap) noexcept {
    if (slot_0_to_7 >= 8u) {
      return std::unexpected(BusError::InvalidArg);
    }
    const auto cgram_cmd = static_cast<std::uint8_t>(0x40u | static_cast<std::uint8_t>(slot_0_to_7 << 3u));
    if (const auto res = write_command(cgram_cmd); !res.has_value()) {
      return res;
    }
    for (const auto row_bits : bitmap) {
      if (const auto res = write_byte(static_cast<std::uint8_t>(row_bits & 0x1fu), true); !res.has_value()) {
        return res;
      }
    }
    // Restore DDRAM address mode so subsequent writes go to DDRAM rather than CGRAM.
    return write_command(static_cast<std::uint8_t>(0x80u | (ddram_addr_ & 0x7fu)));
  }

  [[nodiscard]] bool backlight() const noexcept { return backlight_; }
  [[nodiscard]] std::uint8_t address() const noexcept { return addr_; }

 private:
  [[nodiscard]] std::uint8_t backlight_mask() const noexcept { return backlight_ ? kPinBacklight : 0x00u; }

  // Initialization by instruction: three 0x30 strobes, then 0x20 for 4-bit mode.
  [[nodiscard]] std::expected<void, BusError> enter_4bit_mode() noexcept {
    struct Strobe {
      std::uint8_t nibble;
      std::uint16_t wait_us;
    };
    constexpr auto kStrobes =
        std::array{Strobe{0x30u, 4'500u}, Strobe{0x30u, 200u}, Strobe{0x30u, 200u}, Strobe{0x20u, 200u}};
    for (const auto& strobe : kStrobes) {
      if (const auto res = write_nibble(strobe.nibble, false); !res.has_value()) {
        return res;
      }
      timer_.busy_wait_us(strobe.wait_us);
    }
    return {};
  }

  [[nodiscard]] std::expected<void, BusError> write_expander(std::uint8_t value) noexcept {
    const auto frame = std::array<std::byte, 1>{std::byte{value}};
    return detail::i2c_write_all(bus_, addr_, frame);
  }

  [[nodiscard]] std::expected<void, BusError> write_nibble(std::uint8_t upper_nibble, bool rs) noexcept {
    const auto base = static_cast<std::uint8_t>((upper_nibble & 0xf0u) | (rs ? kPinRs : 0x00u) | backlight_mask());
    // Set up RS/RW/D4..D7 with EN=0 first to guarantee HD44780 tAS >= 60 ns before EN rises.
    if (const auto res = write_expander(base); !res.has_value()) {
      return res;
    }
    if (const auto res = write_expander(static_cast<std::uint8_t>(base | kPinEn)); !res.has_value()) {
      return res;
    }
    timer_.busy_wait_us(1u);
    if (const auto res = write_expander(base); !res.has_value()) {
      return res;
    }
    timer_.busy_wait_us(50u);
    return {};
  }

  [[nodiscard]] std::expected<void, BusError> write_byte(std::uint8_t value, bool rs) noexcept {
    if (const auto res = write_nibble(static_cast<std::uint8_t>(value & 0xf0u), rs); !res.has_value()) {
      return res;
    }
    return write_nibble(static_cast<std::uint8_t>((value << 4u) & 0xf0u), rs);
  }

  [[nodiscard]] std::expected<void, BusError> write_command(std::uint8_t cmd) noexcept {
    return write_byte(cmd, false);
  }

  BusT& bus_;
  const TimerT& timer_;
  std::uint8_t addr_ = kDefaultAddr;
  std::uint8_t ddram_addr_ = 0u;
  bool backlight_ = true;
};

}  // namespace drivers

#endif
