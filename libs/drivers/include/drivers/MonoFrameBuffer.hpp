#ifndef CONSULATE_DRIVERS_MONO_FRAME_BUFFER_HPP
#define CONSULATE_DRIVERS_MONO_FRAME_BUFFER_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "drivers/Font5x7.hpp"

namespace drivers {

namespace detail {

[[nodiscard]] constexpr bool within(std::int64_t pos, std::size_t limit) noexcept {
  return pos >= 0 && pos < static_cast<std::int64_t>(limit);
}

struct PixelSpan {
  int begin = 0;
  int end = 0;
};

// The part of [start, start + length) that lies in [0, limit). In 64 bits, as start + length can overflow an int.
[[nodiscard]] constexpr PixelSpan clip_pixels(int start, int length, std::size_t limit) noexcept {
  const auto end = static_cast<std::int64_t>(start) + static_cast<std::int64_t>(length);
  if (length <= 0 || start >= static_cast<int>(limit) || end <= 0) {
    return {};
  }
  return PixelSpan{.begin = std::max(0, start),
                   .end = static_cast<int>(std::min<std::int64_t>(static_cast<std::int64_t>(limit), end))};
}

}  // namespace detail

// One bit per pixel, in pages of eight rows with the top row in bit 0: the layout of an SSD1306's memory. Anything
// drawn outside is clipped.
template <std::size_t Width, std::size_t Height>
class MonoFrameBuffer {
  static_assert(Height % 8u == 0u, "A page is eight rows high");

 public:
  static constexpr auto kPages = Height / 8u;
  static constexpr auto kBufferSize = Width * kPages;
  static constexpr auto kFontCharWidth = 6;
  static constexpr auto kFontCharHeight = 8;

  [[nodiscard]] const std::array<std::uint8_t, kBufferSize>& bytes() const noexcept { return bytes_; }

  void clear(bool color) noexcept { bytes_.fill(color ? 0xffu : 0x00u); }

  void set_pixel(int x, int y, bool on) noexcept {
    if (!contains(x, y)) {
      return;
    }
    const auto idx = byte_index(x, y);
    const auto bit = bit_mask(y);
    if (on) {
      bytes_[idx] = static_cast<std::uint8_t>(bytes_[idx] | bit);
    } else {
      bytes_[idx] = static_cast<std::uint8_t>(bytes_[idx] & static_cast<std::uint8_t>(~bit));
    }
  }

  [[nodiscard]] bool get_pixel(int x, int y) const noexcept {
    if (!contains(x, y)) {
      return false;
    }
    return (bytes_[byte_index(x, y)] & bit_mask(y)) != 0u;
  }

  void draw_hline(int x, int y, int w, bool on) noexcept { fill_rect(x, y, w, 1, on); }
  void draw_vline(int x, int y, int h, bool on) noexcept { fill_rect(x, y, 1, h, on); }

  void fill_rect(int x, int y, int w, int h, bool on) noexcept {
    const auto columns = detail::clip_pixels(x, w, Width);
    const auto rows = detail::clip_pixels(y, h, Height);
    for (auto cy = rows.begin; cy < rows.end; ++cy) {
      for (auto cx = columns.begin; cx < columns.end; ++cx) {
        set_pixel(cx, cy, on);
      }
    }
  }

  void draw_rect(int x, int y, int w, int h, bool on) noexcept {
    if (w <= 0 || h <= 0) {
      return;
    }
    draw_hline(x, y, w, on);
    const auto bottom = static_cast<std::int64_t>(y) + static_cast<std::int64_t>(h) - 1;
    if (h > 1 && detail::within(bottom, Height)) {
      draw_hline(x, static_cast<int>(bottom), w, on);
    }
    draw_vline(x, y, h, on);
    const auto right = static_cast<std::int64_t>(x) + static_cast<std::int64_t>(w) - 1;
    if (w > 1 && detail::within(right, Width)) {
      draw_vline(static_cast<int>(right), y, h, on);
    }
  }

  void draw_char(int x, int y, char c, bool on) noexcept {
    if (!glyph_visible(x, y)) {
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

  void draw_text(int x, int y, std::string_view text, bool on) noexcept {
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
      if (glyph_visible(cx, cy)) {
        draw_char(static_cast<int>(cx), static_cast<int>(cy), ch, on);
      }
      if (cx < kMaxX) {
        cx += kFontCharWidth;
      }
    }
  }

 private:
  [[nodiscard]] static constexpr bool contains(int x, int y) noexcept {
    return x >= 0 && y >= 0 && x < static_cast<int>(Width) && y < static_cast<int>(Height);
  }

  // Whether any of a 5x7 glyph with its top left corner here is on the display.
  [[nodiscard]] static constexpr bool glyph_visible(std::int64_t x, std::int64_t y) noexcept {
    return x > -5 && x < static_cast<std::int64_t>(Width) && y > -7 && y < static_cast<std::int64_t>(Height);
  }

  // Both only for a pixel inside.
  [[nodiscard]] static constexpr std::size_t byte_index(int x, int y) noexcept {
    return static_cast<std::size_t>(y) / 8u * Width + static_cast<std::size_t>(x);
  }
  [[nodiscard]] static constexpr std::uint8_t bit_mask(int y) noexcept {
    return static_cast<std::uint8_t>(1u << (static_cast<unsigned>(y) & 7u));
  }

  std::array<std::uint8_t, kBufferSize> bytes_{};
};

}  // namespace drivers

#endif
