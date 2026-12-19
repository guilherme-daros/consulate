#ifndef CONSULATE_DRIVERS_SSD1306_HPP
#define CONSULATE_DRIVERS_SSD1306_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

#include "drivers/Concepts.hpp"

// Portable, chip-agnostic Solomon Systech SSD1306 monochrome I2C OLED display driver.
// Uses an inline zero-heap page framebuffer and built-in constexpr 5x7 ASCII font.

namespace drivers {

namespace detail {

// Classic 5x7 printable ASCII font (0x20 ' ' through 0x7E '~'), 5 vertical columns per glyph.
// Bit 0 is the top pixel row (y + 0), bit 6 is the bottom pixel row (y + 6).
inline constexpr auto kFont5x7 = std::array<std::array<std::uint8_t, 5>, 95>{{
    {0x00u, 0x00u, 0x00u, 0x00u, 0x00u},  // 0x20 ' '
    {0x00u, 0x00u, 0x5fu, 0x00u, 0x00u},  // 0x21 '!'
    {0x00u, 0x07u, 0x00u, 0x07u, 0x00u},  // 0x22 '"'
    {0x14u, 0x7fu, 0x14u, 0x7fu, 0x14u},  // 0x23 '#'
    {0x24u, 0x2au, 0x7fu, 0x2au, 0x12u},  // 0x24 '$'
    {0x23u, 0x13u, 0x08u, 0x64u, 0x62u},  // 0x25 '%'
    {0x36u, 0x49u, 0x55u, 0x22u, 0x50u},  // 0x26 '&'
    {0x00u, 0x05u, 0x03u, 0x00u, 0x00u},  // 0x27 '\''
    {0x00u, 0x1cu, 0x22u, 0x41u, 0x00u},  // 0x28 '('
    {0x00u, 0x41u, 0x22u, 0x1cu, 0x00u},  // 0x29 ')'
    {0x14u, 0x08u, 0x3eu, 0x08u, 0x14u},  // 0x2a '*'
    {0x08u, 0x08u, 0x3eu, 0x08u, 0x08u},  // 0x2b '+'
    {0x00u, 0x50u, 0x30u, 0x00u, 0x00u},  // 0x2c ','
    {0x08u, 0x08u, 0x08u, 0x08u, 0x08u},  // 0x2d '-'
    {0x00u, 0x60u, 0x60u, 0x00u, 0x00u},  // 0x2e '.'
    {0x20u, 0x10u, 0x08u, 0x04u, 0x02u},  // 0x2f '/'
    {0x3eu, 0x51u, 0x49u, 0x45u, 0x3eu},  // 0x30 '0'
    {0x00u, 0x42u, 0x7fu, 0x40u, 0x00u},  // 0x31 '1'
    {0x42u, 0x61u, 0x51u, 0x49u, 0x46u},  // 0x32 '2'
    {0x21u, 0x41u, 0x45u, 0x4bu, 0x31u},  // 0x33 '3'
    {0x18u, 0x14u, 0x12u, 0x7fu, 0x10u},  // 0x34 '4'
    {0x27u, 0x45u, 0x45u, 0x45u, 0x39u},  // 0x35 '5'
    {0x3cu, 0x4au, 0x49u, 0x49u, 0x30u},  // 0x36 '6'
    {0x01u, 0x71u, 0x09u, 0x05u, 0x03u},  // 0x37 '7'
    {0x36u, 0x49u, 0x49u, 0x49u, 0x36u},  // 0x38 '8'
    {0x06u, 0x49u, 0x49u, 0x29u, 0x1eu},  // 0x39 '9'
    {0x00u, 0x36u, 0x36u, 0x00u, 0x00u},  // 0x3a ':'
    {0x00u, 0x56u, 0x36u, 0x00u, 0x00u},  // 0x3b ';'
    {0x08u, 0x14u, 0x22u, 0x41u, 0x00u},  // 0x3c '<'
    {0x14u, 0x14u, 0x14u, 0x14u, 0x14u},  // 0x3d '='
    {0x00u, 0x41u, 0x22u, 0x14u, 0x08u},  // 0x3e '>'
    {0x02u, 0x01u, 0x51u, 0x09u, 0x06u},  // 0x3f '?'
    {0x32u, 0x49u, 0x79u, 0x41u, 0x3eu},  // 0x40 '@'
    {0x7eu, 0x11u, 0x11u, 0x11u, 0x7eu},  // 0x41 'A'
    {0x7fu, 0x49u, 0x49u, 0x49u, 0x36u},  // 0x42 'B'
    {0x3eu, 0x41u, 0x41u, 0x41u, 0x22u},  // 0x43 'C'
    {0x7fu, 0x41u, 0x41u, 0x22u, 0x1cu},  // 0x44 'D'
    {0x7fu, 0x49u, 0x49u, 0x49u, 0x41u},  // 0x45 'E'
    {0x7fu, 0x09u, 0x09u, 0x09u, 0x01u},  // 0x46 'F'
    {0x3eu, 0x41u, 0x49u, 0x49u, 0x7au},  // 0x47 'G'
    {0x7fu, 0x08u, 0x08u, 0x08u, 0x7fu},  // 0x48 'H'
    {0x00u, 0x41u, 0x7fu, 0x41u, 0x00u},  // 0x49 'I'
    {0x20u, 0x40u, 0x41u, 0x3fu, 0x01u},  // 0x4a 'J'
    {0x7fu, 0x08u, 0x14u, 0x22u, 0x41u},  // 0x4b 'K'
    {0x7fu, 0x40u, 0x40u, 0x40u, 0x40u},  // 0x4c 'L'
    {0x7fu, 0x02u, 0x0cu, 0x02u, 0x7fu},  // 0x4d 'M'
    {0x7fu, 0x04u, 0x08u, 0x10u, 0x7fu},  // 0x4e 'N'
    {0x3eu, 0x41u, 0x41u, 0x41u, 0x3eu},  // 0x4f 'O'
    {0x7fu, 0x09u, 0x09u, 0x09u, 0x06u},  // 0x50 'P'
    {0x3eu, 0x41u, 0x51u, 0x21u, 0x5eu},  // 0x51 'Q'
    {0x7fu, 0x09u, 0x19u, 0x29u, 0x46u},  // 0x52 'R'
    {0x46u, 0x49u, 0x49u, 0x49u, 0x31u},  // 0x53 'S'
    {0x01u, 0x01u, 0x7fu, 0x01u, 0x01u},  // 0x54 'T'
    {0x3fu, 0x40u, 0x40u, 0x40u, 0x3fu},  // 0x55 'U'
    {0x1fu, 0x20u, 0x40u, 0x20u, 0x1fu},  // 0x56 'V'
    {0x3fu, 0x40u, 0x38u, 0x40u, 0x3fu},  // 0x57 'W'
    {0x63u, 0x14u, 0x08u, 0x14u, 0x63u},  // 0x58 'X'
    {0x07u, 0x08u, 0x70u, 0x08u, 0x07u},  // 0x59 'Y'
    {0x61u, 0x51u, 0x49u, 0x45u, 0x43u},  // 0x5a 'Z'
    {0x00u, 0x7fu, 0x41u, 0x41u, 0x00u},  // 0x5b '['
    {0x02u, 0x04u, 0x08u, 0x10u, 0x20u},  // 0x5c '\\'
    {0x00u, 0x41u, 0x41u, 0x7fu, 0x00u},  // 0x5d ']'
    {0x04u, 0x02u, 0x01u, 0x02u, 0x04u},  // 0x5e '^'
    {0x40u, 0x40u, 0x40u, 0x40u, 0x40u},  // 0x5f '_'
    {0x00u, 0x01u, 0x02u, 0x04u, 0x00u},  // 0x60 '`'
    {0x20u, 0x54u, 0x54u, 0x54u, 0x78u},  // 0x61 'a'
    {0x7fu, 0x48u, 0x44u, 0x44u, 0x38u},  // 0x62 'b'
    {0x38u, 0x44u, 0x44u, 0x44u, 0x20u},  // 0x63 'c'
    {0x38u, 0x44u, 0x44u, 0x48u, 0x7fu},  // 0x64 'd'
    {0x38u, 0x54u, 0x54u, 0x54u, 0x18u},  // 0x65 'e'
    {0x08u, 0x7eu, 0x09u, 0x01u, 0x02u},  // 0x66 'f'
    {0x0cu, 0x52u, 0x52u, 0x52u, 0x3eu},  // 0x67 'g'
    {0x7fu, 0x08u, 0x04u, 0x04u, 0x78u},  // 0x68 'h'
    {0x00u, 0x44u, 0x7du, 0x40u, 0x00u},  // 0x69 'i'
    {0x20u, 0x40u, 0x44u, 0x3du, 0x00u},  // 0x6a 'j'
    {0x7fu, 0x10u, 0x28u, 0x44u, 0x00u},  // 0x6b 'k'
    {0x00u, 0x41u, 0x7fu, 0x40u, 0x00u},  // 0x6c 'l'
    {0x7cu, 0x04u, 0x18u, 0x04u, 0x78u},  // 0x6d 'm'
    {0x7cu, 0x08u, 0x04u, 0x04u, 0x78u},  // 0x6e 'n'
    {0x38u, 0x44u, 0x44u, 0x44u, 0x38u},  // 0x6f 'o'
    {0x7cu, 0x14u, 0x14u, 0x14u, 0x08u},  // 0x70 'p'
    {0x08u, 0x14u, 0x14u, 0x18u, 0x7cu},  // 0x71 'q'
    {0x7cu, 0x08u, 0x04u, 0x04u, 0x08u},  // 0x72 'r'
    {0x48u, 0x54u, 0x54u, 0x54u, 0x20u},  // 0x73 's'
    {0x04u, 0x3fu, 0x44u, 0x40u, 0x20u},  // 0x74 't'
    {0x3cu, 0x40u, 0x40u, 0x20u, 0x7cu},  // 0x75 'u'
    {0x1cu, 0x20u, 0x40u, 0x20u, 0x1cu},  // 0x76 'v'
    {0x3cu, 0x40u, 0x30u, 0x40u, 0x3cu},  // 0x77 'w'
    {0x44u, 0x28u, 0x10u, 0x28u, 0x44u},  // 0x78 'x'
    {0x0cu, 0x50u, 0x50u, 0x50u, 0x3cu},  // 0x79 'y'
    {0x44u, 0x64u, 0x54u, 0x4cu, 0x44u},  // 0x7a 'z'
    {0x00u, 0x08u, 0x36u, 0x41u, 0x00u},  // 0x7b '{'
    {0x00u, 0x00u, 0x7fu, 0x00u, 0x00u},  // 0x7c '|'
    {0x00u, 0x41u, 0x36u, 0x08u, 0x00u},  // 0x7d '}'
    {0x10u, 0x08u, 0x08u, 0x10u, 0x08u},  // 0x7e '~'
}};

[[nodiscard]] constexpr const std::array<std::uint8_t, 5>& font5x7_glyph(char c) noexcept {
  const auto code = static_cast<unsigned char>(c);
  if (code < 0x20u || code > 0x7eu) {
    return kFont5x7['?' - 0x20u];
  }
  return kFont5x7[code - 0x20u];
}

}  // namespace detail

template <I2cBus BusT, std::size_t Width = 128u, std::size_t Height = 64u>
class Ssd1306 {
  static_assert(Width == 128u && (Height == 64u || Height == 32u),
                "Ssd1306 supports standard 128x64 and 128x32 OLED panels");

 public:
  static constexpr auto kDefaultAddr = std::uint8_t{0x3cu};
  static constexpr auto kSecondaryAddr = std::uint8_t{0x3du};
  static constexpr auto kWidth = Width;
  static constexpr auto kHeight = Height;
  static constexpr auto kPages = Height / 8u;
  static constexpr auto kBufferSize = Width * kPages;
  static constexpr auto kFontCharWidth = 6;
  static constexpr auto kFontCharHeight = 8;

  constexpr explicit Ssd1306(BusT& bus, std::uint8_t addr = kDefaultAddr) noexcept : bus_(bus), addr_(addr) {}

  Ssd1306(const Ssd1306&) = delete;
  Ssd1306& operator=(const Ssd1306&) = delete;

  [[nodiscard]] std::expected<void, BusError> init() noexcept {
    constexpr auto kMuxRatio = static_cast<std::uint8_t>(Height - 1u);
    constexpr auto kComPins = static_cast<std::uint8_t>(Height == 64u ? 0x12u : 0x02u);

    const auto seq = std::array<std::byte, 26>{
        std::byte{kCtrlCommand}, std::byte{0xaeu},  // Display OFF
        std::byte{0xd5u},                           // Set display clock divide ratio / osc freq
        std::byte{0x80u},        std::byte{0xa8u},  // Set multiplex ratio
        std::byte{kMuxRatio},    std::byte{0xd3u},  // Set display offset
        std::byte{0x00u},        std::byte{0x40u},  // Set display start line = 0
        std::byte{0x8du},                           // Charge pump setting
        std::byte{0x14u},                           // Enable charge pump
        std::byte{0x20u},                           // Memory addressing mode
        std::byte{0x00u},                           // Horizontal addressing mode
        std::byte{0xa1u},                           // Segment re-map (col 127 -> SEG0)
        std::byte{0xc8u},                           // COM output scan direction (remapped)
        std::byte{0xdau},                           // COM pins hardware config
        std::byte{kComPins},     std::byte{0x81u},  // Contrast control
        std::byte{0xcfu},        std::byte{0xd9u},  // Pre-charge period
        std::byte{0xf1u},        std::byte{0xdbu},  // VCOMH deselect level
        std::byte{0x40u},        std::byte{0xa4u},  // Entire display ON: resume to RAM content
        std::byte{0xa6u},                           // Normal display (not inverted)
        std::byte{0x2eu},                           // Deactivate scroll
    };

    if (const auto res = detail::i2c_write_all(bus_, addr_, seq); !res.has_value()) {
      return res;
    }
    return set_display_on(true);
  }

  [[nodiscard]] std::expected<void, BusError> set_contrast(std::uint8_t contrast) noexcept {
    const auto cmd = std::array<std::byte, 3>{std::byte{kCtrlCommand}, std::byte{0x81u}, std::byte{contrast}};
    return detail::i2c_write_all(bus_, addr_, cmd);
  }

  [[nodiscard]] std::expected<void, BusError> invert(bool inverted) noexcept {
    const auto cmd = std::array<std::byte, 2>{std::byte{kCtrlCommand}, inverted ? std::byte{0xa7u} : std::byte{0xa6u}};
    return detail::i2c_write_all(bus_, addr_, cmd);
  }

  [[nodiscard]] std::expected<void, BusError> set_display_on(bool on) noexcept {
    const auto cmd = std::array<std::byte, 2>{std::byte{kCtrlCommand}, on ? std::byte{0xafu} : std::byte{0xaeu}};
    return detail::i2c_write_all(bus_, addr_, cmd);
  }

  void clear(bool color = false) noexcept { buffer_.fill(color ? 0xffu : 0x00u); }

  void set_pixel(int x, int y, bool on = true) noexcept {
    if (x < 0 || y < 0 || x >= static_cast<int>(Width) || y >= static_cast<int>(Height)) {
      return;
    }
    const auto page = static_cast<std::size_t>(y) / 8u;
    const auto bit = static_cast<std::uint8_t>(1u << (static_cast<unsigned>(y) & 7u));
    const auto idx = page * Width + static_cast<std::size_t>(x);
    if (on) {
      buffer_[idx] = static_cast<std::uint8_t>(buffer_[idx] | bit);
    } else {
      buffer_[idx] = static_cast<std::uint8_t>(buffer_[idx] & static_cast<std::uint8_t>(~bit));
    }
  }

  [[nodiscard]] bool get_pixel(int x, int y) const noexcept {
    if (x < 0 || y < 0 || x >= static_cast<int>(Width) || y >= static_cast<int>(Height)) {
      return false;
    }
    const auto page = static_cast<std::size_t>(y) / 8u;
    const auto bit = static_cast<std::uint8_t>(1u << (static_cast<unsigned>(y) & 7u));
    const auto idx = page * Width + static_cast<std::size_t>(x);
    return (buffer_[idx] & bit) != 0u;
  }

  void draw_hline(int x, int y, int w, bool on = true) noexcept {
    if (w <= 0 || x >= static_cast<int>(Width) || y < 0 || y >= static_cast<int>(Height)) {
      return;
    }
    const auto end_x = static_cast<std::int64_t>(x) + static_cast<std::int64_t>(w);
    if (end_x <= 0) {
      return;
    }
    const auto x0 = static_cast<int>(std::max<std::int64_t>(0, x));
    const auto x1 = static_cast<int>(std::min<std::int64_t>(static_cast<std::int64_t>(Width), end_x));
    for (auto cx = x0; cx < x1; ++cx) {
      set_pixel(cx, y, on);
    }
  }

  void draw_vline(int x, int y, int h, bool on = true) noexcept {
    if (h <= 0 || y >= static_cast<int>(Height) || x < 0 || x >= static_cast<int>(Width)) {
      return;
    }
    const auto end_y = static_cast<std::int64_t>(y) + static_cast<std::int64_t>(h);
    if (end_y <= 0) {
      return;
    }
    const auto y0 = static_cast<int>(std::max<std::int64_t>(0, y));
    const auto y1 = static_cast<int>(std::min<std::int64_t>(static_cast<std::int64_t>(Height), end_y));
    for (auto cy = y0; cy < y1; ++cy) {
      set_pixel(x, cy, on);
    }
  }

  void fill_rect(int x, int y, int w, int h, bool on = true) noexcept {
    if (w <= 0 || h <= 0 || x >= static_cast<int>(Width) || y >= static_cast<int>(Height)) {
      return;
    }
    const auto end_x = static_cast<std::int64_t>(x) + static_cast<std::int64_t>(w);
    const auto end_y = static_cast<std::int64_t>(y) + static_cast<std::int64_t>(h);
    if (end_x <= 0 || end_y <= 0) {
      return;
    }
    const auto x0 = static_cast<int>(std::max<std::int64_t>(0, x));
    const auto x1 = static_cast<int>(std::min<std::int64_t>(static_cast<std::int64_t>(Width), end_x));
    const auto y0 = static_cast<int>(std::max<std::int64_t>(0, y));
    const auto y1 = static_cast<int>(std::min<std::int64_t>(static_cast<std::int64_t>(Height), end_y));
    for (auto cy = y0; cy < y1; ++cy) {
      for (auto cx = x0; cx < x1; ++cx) {
        set_pixel(cx, cy, on);
      }
    }
  }

  void draw_rect(int x, int y, int w, int h, bool on = true) noexcept {
    if (w <= 0 || h <= 0) {
      return;
    }
    draw_hline(x, y, w, on);
    if (h > 1) {
      const auto bottom = static_cast<std::int64_t>(y) + static_cast<std::int64_t>(h) - 1;
      if (bottom >= 0 && bottom < static_cast<std::int64_t>(Height)) {
        draw_hline(x, static_cast<int>(bottom), w, on);
      }
    }
    draw_vline(x, y, h, on);
    if (w > 1) {
      const auto right = static_cast<std::int64_t>(x) + static_cast<std::int64_t>(w) - 1;
      if (right >= 0 && right < static_cast<std::int64_t>(Width)) {
        draw_vline(static_cast<int>(right), y, h, on);
      }
    }
  }

  void draw_char(int x, int y, char c, bool on = true) noexcept {
    if (x <= -5 || x >= static_cast<int>(Width) || y <= -7 || y >= static_cast<int>(Height)) {
      return;
    }
    const auto& glyph = detail::font5x7_glyph(c);
    for (auto col = 0; col < 5; ++col) {
      const auto bits = glyph[static_cast<std::size_t>(col)];
      for (auto row = 0; row < 7; ++row) {
        if ((bits & static_cast<std::uint8_t>(1u << static_cast<unsigned>(row))) != 0u) {
          set_pixel(x + col, y + row, on);
        }
      }
    }
  }

  void draw_text(int x, int y, std::string_view text, bool on = true) noexcept {
    constexpr auto kMaxX = static_cast<std::int64_t>(Width);
    constexpr auto kMaxY = static_cast<std::int64_t>(Height);
    auto cx = static_cast<std::int64_t>(x);
    auto cy = static_cast<std::int64_t>(y);
    for (const auto ch : text) {
      if (ch == '\n') {
        cx = static_cast<std::int64_t>(x);
        if (cy < kMaxY) {
          cy += kFontCharHeight;
        }
        continue;
      }
      if (cx > -5 && cx < kMaxX && cy > -7 && cy < kMaxY) {
        draw_char(static_cast<int>(cx), static_cast<int>(cy), ch, on);
      }
      if (cx < kMaxX) {
        cx += kFontCharWidth;
      }
    }
  }

  [[nodiscard]] std::expected<void, BusError> flush() noexcept {
    const auto window_cmd = std::array<std::byte, 7>{
        std::byte{kCtrlCommand}, std::byte{0x21u},  // Set column address
        std::byte{0x00u},        std::byte{static_cast<std::uint8_t>(Width - 1u)},
        std::byte{0x22u},  // Set page address
        std::byte{0x00u},        std::byte{static_cast<std::uint8_t>(kPages - 1u)},
    };
    if (const auto res = detail::i2c_write_all(bus_, addr_, window_cmd); !res.has_value()) {
      return res;
    }

    auto chunk = std::array<std::byte, 1u + kFlushChunkBytes>{};
    chunk[0] = std::byte{kCtrlData};

    for (auto offset = std::size_t{0u}; offset < buffer_.size(); offset += kFlushChunkBytes) {
      const auto remaining = buffer_.size() - offset;
      const auto len = remaining < kFlushChunkBytes ? remaining : kFlushChunkBytes;
      for (auto i = std::size_t{0u}; i < len; ++i) {
        chunk[1u + i] = std::byte{buffer_[offset + i]};
      }
      const auto tx = std::span<const std::byte>{chunk.data(), 1u + len};
      if (const auto res = detail::i2c_write_all(bus_, addr_, tx); !res.has_value()) {
        return res;
      }
    }
    return {};
  }

  [[nodiscard]] std::span<const std::uint8_t> framebuffer() const noexcept { return buffer_; }
  [[nodiscard]] std::uint8_t address() const noexcept { return addr_; }

 private:
  static constexpr auto kCtrlCommand = std::uint8_t{0x00u};
  static constexpr auto kCtrlData = std::uint8_t{0x40u};
  static constexpr auto kFlushChunkBytes = std::size_t{16u};

  BusT& bus_;
  std::uint8_t addr_ = kDefaultAddr;
  std::array<std::uint8_t, kBufferSize> buffer_{};
};

}  // namespace drivers

#endif
