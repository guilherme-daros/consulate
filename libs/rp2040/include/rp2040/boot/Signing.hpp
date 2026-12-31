#ifndef CONSULATE_RP2040_BOOT_SIGNING_HPP
#define CONSULATE_RP2040_BOOT_SIGNING_HPP

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "rp2040/boot/Bytes.hpp"
#include "rp2040/boot/Sha256.hpp"

// What the bootloader and an application-side updater both need to know about a signed .rpimg (format:
// scripts/internal/rpimg.py): the first 64 bytes of its header, which the digest covers, and the key id.

namespace rp2040::boot {

inline constexpr std::size_t kSignedPrefixBytes = 64u;

// The key id an image names: the first four bytes of SHA-256(public key), little-endian.
[[nodiscard]] inline std::uint32_t key_id_of(std::span<const std::uint8_t> public_key) noexcept {
  const auto digest = Sha256::hash(public_key);
  return read_u32_le(digest.data());
}

struct SignedHeader {
  std::uint32_t key_id = 0u;
  std::uint32_t image_size = 0u;
  std::uint32_t link_base = 0u;
  std::uint32_t reloc_count = 0u;
  std::uint32_t app_version = 0u;
  std::uint32_t build_id = 0u;
};

// The fields of a header prefix, or nothing if it is not a version 1 header for a SHA-256 / Ed25519 signed image with
// its reserved bytes and flags zero.
[[nodiscard]] constexpr std::optional<SignedHeader> parse_signed_header(
    std::span<const std::uint8_t, kSignedPrefixBytes> prefix) noexcept {
  for (auto i = std::size_t{32u}; i < kSignedPrefixBytes; ++i) {
    if (prefix[i] != 0u) {
      return std::nullopt;
    }
  }
  const auto magic = read_u32_le(&prefix[0]) == 0x4D495052u;  // "RPIM"
  if (!magic || read_u16_le(&prefix[4]) != 1u || prefix[6] != 1u || prefix[7] != 1u) {
    return std::nullopt;
  }
  return SignedHeader{read_u32_le(&prefix[8]),  read_u32_le(&prefix[12]), read_u32_le(&prefix[16]),
                      read_u32_le(&prefix[20]), read_u32_le(&prefix[24]), read_u32_le(&prefix[28])};
}

}  // namespace rp2040::boot

#endif
