#ifndef CONSULATE_RP2040_BOOT_BYTES_HPP
#define CONSULATE_RP2040_BOOT_BYTES_HPP

#include <cstdint>
#include <span>

// Little-endian byte helpers and the CRC32 shared by the bootloader protocol and the slot table.

namespace rp2040::boot {

// Standard IEEE 802.3 CRC32 (matches Python zlib.crc32 & Ethernet/ZIP).
[[nodiscard]] constexpr std::uint32_t crc32_update(std::uint32_t crc, std::span<const std::uint8_t> data) noexcept {
  crc = ~crc;
  for (const std::uint8_t byte : data) {
    crc ^= static_cast<std::uint32_t>(byte);
    for (int bit = 0; bit < 8; ++bit) {
      const std::uint32_t mask = -(crc & 1u);
      crc = (crc >> 1u) ^ (0xEDB88320u & mask);
    }
  }
  return ~crc;
}

[[nodiscard]] constexpr std::uint32_t crc32(std::span<const std::uint8_t> data) noexcept {
  return crc32_update(0u, data);
}

[[nodiscard]] constexpr std::uint16_t read_u16_le(const std::uint8_t* p) noexcept {
  return static_cast<std::uint16_t>(p[0]) | (static_cast<std::uint16_t>(p[1]) << 8u);
}

[[nodiscard]] constexpr std::uint32_t read_u32_le(const std::uint8_t* p) noexcept {
  return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8u) |
         (static_cast<std::uint32_t>(p[2]) << 16u) | (static_cast<std::uint32_t>(p[3]) << 24u);
}

constexpr void write_u16_le(std::uint8_t* p, std::uint16_t v) noexcept {
  p[0] = static_cast<std::uint8_t>(v & 0xffu);
  p[1] = static_cast<std::uint8_t>((v >> 8u) & 0xffu);
}

constexpr void write_u32_le(std::uint8_t* p, std::uint32_t v) noexcept {
  p[0] = static_cast<std::uint8_t>(v & 0xffu);
  p[1] = static_cast<std::uint8_t>((v >> 8u) & 0xffu);
  p[2] = static_cast<std::uint8_t>((v >> 16u) & 0xffu);
  p[3] = static_cast<std::uint8_t>((v >> 24u) & 0xffu);
}

}  // namespace rp2040::boot

#endif
