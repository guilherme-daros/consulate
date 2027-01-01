#ifndef CONSULATE_RP2040_BOOT_SIGNATURE_CHECK_HPP
#define CONSULATE_RP2040_BOOT_SIGNATURE_CHECK_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>

#include "rp2040/boot/Bytes.hpp"
#include "rp2040/boot/Ed25519.hpp"
#include "rp2040/boot/Relocate.hpp"
#include "rp2040/boot/Sha256.hpp"
#include "rp2040/boot/Signing.hpp"
#include "rp2040/boot/UartBootFrame.hpp"
#include "rp2040/hal/Flash.hpp"

// The signed side of an install over the UART (see Command::SignedBegin): the key, what has been hashed so far, and
// whether the signature was good. It touches neither the flash nor the slot table.

namespace rp2040::boot {

// The relocation list of one page (see Command::Relocs).
struct PageRelocs {
  std::uint32_t link_base = 0u;
  std::size_t count = 0u;
  std::array<std::uint16_t, kMaxPageRelocs> offsets{};

  [[nodiscard]] std::span<const std::uint16_t> span() const noexcept { return {offsets.data(), count}; }
};

// What a Verify says about the image: [size, crc] and optionally [link_base, build_id], which the slot table remembers
// for the image.
struct VerifyRequest {
  std::uint32_t size;
  std::uint32_t crc;
  std::uint32_t link_base;
  std::uint32_t build_id;
  bool is_long;
};

class SignatureCheck {
 public:
  // The key is copied. With `require_signed` nothing else may be installed.
  void set_key(std::span<const std::uint8_t, ed25519::kPublicKeyBytes> key, bool require_signed) noexcept {
    std::copy(key.begin(), key.end(), key_.begin());
    key_id_ = key_id_of(key);
    has_key_ = true;
    is_required_ = require_signed;
  }

  [[nodiscard]] bool has_key() const noexcept { return has_key_; }
  [[nodiscard]] bool is_required() const noexcept { return is_required_; }

  // Whether the pages that arrive are being hashed.
  [[nodiscard]] bool is_hashing() const noexcept { return state_ == State::Hashing; }

  // The version in the header of the image whose signature was good, if one was and nothing happened since.
  [[nodiscard]] std::optional<std::uint32_t> verified_version() const noexcept {
    return state_ == State::Verified ? std::optional{header_.app_version} : std::nullopt;
  }

  // Ends the signed install in progress, if there is one.
  void cancel() noexcept { state_ = State::None; }

  // The header in a SignedBegin: for this key, and for an image that fits the slot.
  [[nodiscard]] std::expected<SignedHeader, Status> read_header(std::span<const std::uint8_t> payload,
                                                                std::uint32_t max_size) const noexcept {
    if (payload.size() != kSignedPrefixBytes) {
      return std::unexpected(Status::InvalidLength);
    }
    const auto header = parse_signed_header(std::span<const std::uint8_t, kSignedPrefixBytes>{payload});
    if (!header.has_value() || header->key_id != key_id_) {
      return std::unexpected(Status::BadSignature);
    }
    if (!fits(*header, max_size)) {
      return std::unexpected(Status::OutOfBounds);
    }
    return *header;
  }

  // Starts hashing. Everything the device will hash and apply is pinned down by the header (size, relocation count,
  // link base, build id), so the pages that follow can be checked as they arrive.
  void begin(std::span<const std::uint8_t, kSignedPrefixBytes> prefix, const SignedHeader& header) noexcept {
    std::copy(prefix.begin(), prefix.end(), prefix_.begin());
    header_ = header;
    hashed_bytes_ = 0u;
    hashed_relocs_ = 0u;
    next_reloc_min_ = 0u;
    image_hash_ = Sha256{};
    reloc_hash_ = Sha256{};
    state_ = State::Hashing;
  }

  // Ok if a Write there may go ahead. `relocs` is null for a page without relocations.
  [[nodiscard]] Status admit_write(std::uint32_t rel_offset, std::size_t chunk_len, const PageRelocs* relocs) noexcept {
    if (is_required_ && state_ != State::Hashing) {
      cancel();
      return Status::NotSigned;
    }
    if (state_ == State::Verified) {
      cancel();  // more data after the signature was checked: it no longer vouches for the slot
    }
    if (state_ == State::Hashing && !is_next_page(rel_offset, chunk_len, relocs)) {
      cancel();
      return Status::BadState;
    }
    return Status::Ok;
  }

  // Hashes a page as it was sent.
  void hash_page(std::uint32_t rel_offset, std::span<const std::uint8_t> chunk, const PageRelocs* relocs) noexcept {
    image_hash_.update(chunk);
    hashed_bytes_ += static_cast<std::uint32_t>(chunk.size());
    if (relocs == nullptr) {
      return;
    }
    for (const auto reloc : relocs->span()) {
      auto word = std::array<std::uint8_t, 4>{};
      const auto offset = rel_offset + reloc;
      write_u32_le(word.data(), offset);
      reloc_hash_.update(word);
      next_reloc_min_ = offset + 1u;
    }
    hashed_relocs_ += static_cast<std::uint32_t>(relocs->count);
  }

  // The whole image has arrived: checks the signature over what was hashed on the way.
  [[nodiscard]] Status check(std::span<const std::uint8_t> signature) noexcept {
    if (signature.size() != ed25519::kSignatureBytes) {
      return Status::InvalidLength;
    }
    if (state_ != State::Hashing || hashed_bytes_ != header_.image_size || hashed_relocs_ != header_.reloc_count) {
      cancel();
      return Status::NotSigned;  // out of sequence, or not all of the image was sent
    }
    auto outer = Sha256{};
    outer.update(prefix_);
    outer.update(image_hash_.finish());
    outer.update(reloc_hash_.finish());
    const auto digest = outer.finish();
    const auto good = ed25519::verify(key_, digest, std::span<const std::uint8_t, ed25519::kSignatureBytes>{signature});
    state_ = good ? State::Verified : State::None;
    return good ? Status::Ok : Status::BadSignature;
  }

  // Ok if the signature, where there has to be one or was one, is for the image the host names.
  [[nodiscard]] Status admit_verify(const VerifyRequest& request) const noexcept {
    if (is_required_ && state_ != State::Verified) {
      return Status::NotSigned;
    }
    if (state_ == State::Verified && !is_signed_image(request)) {
      return Status::BadState;
    }
    return Status::Ok;
  }

 private:
  enum class State : std::uint8_t { None, Hashing, Verified };

  [[nodiscard]] static bool fits(const SignedHeader& header, std::uint32_t max_size) noexcept {
    return header.image_size != 0u && header.image_size <= max_size && header.reloc_count <= header.image_size / 4u &&
           (header.link_base % hal::kFlashSectorSize) == 0u;
  }

  // Whether a Write is the next page in order, whole unless it is the last, and its relocations (if any) are for the
  // link base the header names and ascend across the whole image.
  [[nodiscard]] bool is_next_page(std::uint32_t rel_offset, std::size_t chunk_len,
                                  const PageRelocs* relocs) const noexcept {
    if (rel_offset != hashed_bytes_ || chunk_len > header_.image_size - rel_offset) {
      return false;
    }
    if (chunk_len != hal::kFlashPageSize && chunk_len != header_.image_size - rel_offset) {
      return false;  // only the last page may be short
    }
    return relocs == nullptr || are_next_relocs(rel_offset, *relocs);
  }

  [[nodiscard]] bool are_next_relocs(std::uint32_t rel_offset, const PageRelocs& relocs) const noexcept {
    if (relocs.link_base != header_.link_base || relocs.count > header_.reloc_count - hashed_relocs_) {
      return false;
    }
    auto minimum = static_cast<std::uint64_t>(next_reloc_min_);
    for (const auto reloc : relocs.span()) {
      const auto offset = static_cast<std::uint64_t>(rel_offset) + reloc;
      if (offset < minimum) {
        return false;
      }
      minimum = offset + 1u;
    }
    return true;
  }

  [[nodiscard]] bool is_signed_image(const VerifyRequest& request) const noexcept {
    return request.is_long && request.size == header_.image_size && request.link_base == header_.link_base &&
           request.build_id == header_.build_id;
  }

  bool has_key_ = false;
  bool is_required_ = false;
  State state_ = State::None;
  std::uint32_t key_id_ = 0u;
  std::array<std::uint8_t, ed25519::kPublicKeyBytes> key_{};
  std::array<std::uint8_t, kSignedPrefixBytes> prefix_{};  // the header bytes the digest covers
  SignedHeader header_{};
  std::uint32_t hashed_bytes_ = 0u;
  std::uint32_t hashed_relocs_ = 0u;
  std::uint32_t next_reloc_min_ = 0u;  // the next relocation offset must be at least this (strictly ascending)
  Sha256 image_hash_{};
  Sha256 reloc_hash_{};
};

}  // namespace rp2040::boot

#endif
