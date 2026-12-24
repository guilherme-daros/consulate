#ifndef CONSULATE_RP2040_USB_SERIAL_NUMBER_HPP
#define CONSULATE_RP2040_USB_SERIAL_NUMBER_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace rp2040::usb {

// A 64-bit board ID as 16 uppercase hex digits and a NUL, first byte first: the USB serial number string.
using SerialNumber = std::array<char, 17>;

[[nodiscard]] constexpr auto format_serial_number(std::span<const std::uint8_t, 8> id) noexcept -> SerialNumber {
  constexpr char kHex[] = "0123456789ABCDEF";
  auto text = SerialNumber{};
  for (auto i = std::size_t{0u}; i < id.size(); ++i) {
    text[2u * i] = kHex[id[i] >> 4u];
    text[2u * i + 1u] = kHex[id[i] & 0x0Fu];
  }
  return text;
}

}  // namespace rp2040::usb

#endif  // CONSULATE_RP2040_USB_SERIAL_NUMBER_HPP
