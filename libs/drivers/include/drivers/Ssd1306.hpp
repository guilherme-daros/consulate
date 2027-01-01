#ifndef CONSULATE_DRIVERS_SSD1306_HPP
#define CONSULATE_DRIVERS_SSD1306_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

#include "drivers/Concepts.hpp"
#include "drivers/MonoFrameBuffer.hpp"

// Portable, chip-agnostic Solomon Systech SSD1306 monochrome I2C OLED display driver.
// Uses an inline zero-heap page framebuffer and built-in constexpr 5x7 ASCII font.

namespace drivers {

template <I2cBus BusT, std::size_t Width = 128u, std::size_t Height = 64u>
class Ssd1306 {
  static_assert(Width == 128u && (Height == 64u || Height == 32u),
                "Ssd1306 supports standard 128x64 and 128x32 OLED panels");

 public:
  static constexpr auto kDefaultAddr = std::uint8_t{0x3cu};
  static constexpr auto kSecondaryAddr = std::uint8_t{0x3du};
  static constexpr auto kWidth = Width;
  static constexpr auto kHeight = Height;
  static constexpr auto kPages = MonoFrameBuffer<Width, Height>::kPages;
  static constexpr auto kBufferSize = MonoFrameBuffer<Width, Height>::kBufferSize;
  static constexpr auto kFontCharWidth = MonoFrameBuffer<Width, Height>::kFontCharWidth;
  static constexpr auto kFontCharHeight = MonoFrameBuffer<Width, Height>::kFontCharHeight;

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

  // Drawing only changes the frame buffer; flush() sends it to the display.
  void clear(bool color = false) noexcept { frame_.clear(color); }
  void set_pixel(int x, int y, bool on = true) noexcept { frame_.set_pixel(x, y, on); }
  [[nodiscard]] bool get_pixel(int x, int y) const noexcept { return frame_.get_pixel(x, y); }
  void draw_hline(int x, int y, int w, bool on = true) noexcept { frame_.draw_hline(x, y, w, on); }
  void draw_vline(int x, int y, int h, bool on = true) noexcept { frame_.draw_vline(x, y, h, on); }
  void fill_rect(int x, int y, int w, int h, bool on = true) noexcept { frame_.fill_rect(x, y, w, h, on); }
  void draw_rect(int x, int y, int w, int h, bool on = true) noexcept { frame_.draw_rect(x, y, w, h, on); }
  void draw_char(int x, int y, char c, bool on = true) noexcept { frame_.draw_char(x, y, c, on); }
  void draw_text(int x, int y, std::string_view text, bool on = true) noexcept { frame_.draw_text(x, y, text, on); }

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
    const auto& bytes = frame_.bytes();

    for (auto offset = std::size_t{0u}; offset < bytes.size(); offset += kFlushChunkBytes) {
      const auto remaining = bytes.size() - offset;
      const auto len = remaining < kFlushChunkBytes ? remaining : kFlushChunkBytes;
      for (auto i = std::size_t{0u}; i < len; ++i) {
        chunk[1u + i] = std::byte{bytes[offset + i]};
      }
      const auto tx = std::span<const std::byte>{chunk.data(), 1u + len};
      if (const auto res = detail::i2c_write_all(bus_, addr_, tx); !res.has_value()) {
        return res;
      }
    }
    return {};
  }

  [[nodiscard]] std::span<const std::uint8_t> framebuffer() const noexcept { return frame_.bytes(); }
  [[nodiscard]] std::uint8_t address() const noexcept { return addr_; }

 private:
  static constexpr auto kCtrlCommand = std::uint8_t{0x00u};
  static constexpr auto kCtrlData = std::uint8_t{0x40u};
  static constexpr auto kFlushChunkBytes = std::size_t{16u};

  BusT& bus_;
  std::uint8_t addr_ = kDefaultAddr;
  MonoFrameBuffer<Width, Height> frame_{};
};

}  // namespace drivers

#endif
