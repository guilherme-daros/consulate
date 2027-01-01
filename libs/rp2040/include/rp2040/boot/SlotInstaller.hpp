#ifndef CONSULATE_RP2040_BOOT_SLOT_INSTALLER_HPP
#define CONSULATE_RP2040_BOOT_SLOT_INSTALLER_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "rp2040/boot/BootSlots.hpp"
#include "rp2040/boot/Bytes.hpp"
#include "rp2040/boot/Relocate.hpp"
#include "rp2040/boot/SignatureCheck.hpp"
#include "rp2040/boot/SlotRecords.hpp"
#include "rp2040/boot/UartBootFrame.hpp"
#include "rp2040/hal/Flash.hpp"

// How an image gets into a slot over the UART.

namespace rp2040::boot {

[[nodiscard]] constexpr Status to_status(hal::FlashError err) noexcept {
  switch (err) {
    case hal::FlashError::UnalignedOffset:
    case hal::FlashError::UnalignedSize:
      return Status::InvalidAlignment;
    case hal::FlashError::OutOfBounds:
      return Status::OutOfBounds;
    case hal::FlashError::RomLookupFailed:
      return Status::FlashFailed;
  }
  return Status::FlashFailed;
}

// Installs an image into the target slot: Erase, Relocs, Write and Verify, and for a signed one SignedBegin and
// Signature.
template <typename FlashBackend>
class SlotInstaller {
 public:
  struct VerifyResult {
    Status status;
    std::optional<std::uint32_t> crc;  // of what the slot holds, if it was worked out and matters to the host
  };

  SlotInstaller(FlashBackend& flash, const BootSlots<FlashBackend>& slots, SlotRecords<FlashBackend>& records) noexcept
      : flash_{flash}, slots_{slots}, records_{records} {}

  [[nodiscard]] SignatureCheck& signature() noexcept { return signature_; }
  [[nodiscard]] const SignatureCheck& signature() const noexcept { return signature_; }

  // A relocation list belongs to the Write that follows it, nothing else.
  void drop_relocs() noexcept { has_relocs_ = false; }

  // `before_erase` runs once the request is known to be good.
  template <typename Fn>
  [[nodiscard]] Status erase(std::span<const std::uint8_t> payload, Fn&& before_erase) noexcept {
    signature_.cancel();
    if (payload.size() != 8u && payload.size() != 9u) {
      return Status::InvalidLength;
    }
    const auto& slot = slots_.target_slot();
    const auto rel_offset = read_u32_le(&payload[0]);
    const auto size = read_u32_le(&payload[4]);
    const auto force = payload.size() == 9u && (payload[8] & 0x01u) != 0u;
    if (rel_offset > slot.size || size > (slot.size - rel_offset)) {
      return Status::OutOfBounds;
    }
    // The slot stops being a valid image before its first sector is erased, so a power cut mid-erase never leaves a
    // Written / Confirmed slot with half an image.
    if (const auto status = records_.empty(slots_.target(), force); status != Status::Ok) {
      return status;
    }
    before_erase();
    const auto res = flash_.erase(slot.offset + rel_offset, size);
    return res ? Status::Ok : to_status(res.error());
  }

  [[nodiscard]] Status take_relocs(std::span<const std::uint8_t> payload) noexcept {
    has_relocs_ = false;
    if (payload.size() < 4u || (payload.size() - 4u) % 2u != 0u || (payload.size() - 4u) / 2u > kMaxPageRelocs) {
      return Status::InvalidLength;
    }
    const auto link_base = read_u32_le(&payload[0]);
    if ((link_base % hal::kFlashSectorSize) != 0u) {
      return Status::InvalidAlignment;
    }
    relocs_.link_base = link_base;
    relocs_.count = (payload.size() - 4u) / 2u;
    for (auto i = std::size_t{0u}; i < relocs_.count; ++i) {
      relocs_.offsets[i] = read_u16_le(&payload[4u + 2u * i]);
    }
    has_relocs_ = true;
    return Status::Ok;
  }

  // `payload` is the first 64 bytes of the .rpimg header.
  [[nodiscard]] Status begin_signed(std::span<const std::uint8_t> payload) noexcept {
    signature_.cancel();
    const auto header = signature_.read_header(payload, slots_.target_slot().size);
    if (!header.has_value()) {
      return header.error();
    }
    // Without require_signed anything can be installed unsigned, so refusing an old image would protect nothing.
    if (signature_.is_required() && !records_.accepts_version(header->app_version)) {
      return Status::TooOld;
    }
    signature_.begin(std::span<const std::uint8_t, kSignedPrefixBytes>{payload}, *header);
    return Status::Ok;
  }

  [[nodiscard]] Status write(std::span<const std::uint8_t> payload) noexcept {
    const auto* relocs = has_relocs_ ? &relocs_ : nullptr;
    has_relocs_ = false;  // the list belongs to this Write, whether or not it succeeds
    if (payload.size() < 5u || payload.size() > (4u + hal::kFlashPageSize)) {
      return Status::InvalidLength;
    }
    const auto rel_offset = read_u32_le(&payload[0]);
    const auto data = payload.subspan(4u);
    if (const auto status = admit_write(rel_offset, data.size(), relocs); status != Status::Ok) {
      return status;
    }
    const auto status = program_page(rel_offset, data, relocs);
    if (status != Status::Ok) {
      signature_.cancel();
    }
    return status;
  }

  [[nodiscard]] VerifyResult verify(std::span<const std::uint8_t> payload) noexcept {
    if (payload.size() != 8u && payload.size() != 16u) {
      return {Status::InvalidLength, std::nullopt};
    }
    const auto request = read_verify_request(payload);
    if (const auto status = admit_verify(request); status != Status::Ok) {
      return {status, std::nullopt};
    }
    const auto actual_crc = crc32(flash_.read_view(slots_.target_slot().offset, request.size));
    if (actual_crc != request.crc) {
      return {Status::CrcMismatch, actual_crc};
    }
    if (!records_.remember_written(slots_.target(), request, signature_.verified_version())) {
      return {Status::TableFailed, std::nullopt};
    }
    return {Status::Ok, actual_crc};
  }

 private:
  // Ok if a Write there can go ahead: inside the slot, part of a signed install if it has to be, and the slot Empty.
  [[nodiscard]] Status admit_write(std::uint32_t rel_offset, std::size_t chunk_len, const PageRelocs* relocs) noexcept {
    if ((rel_offset & (hal::kFlashPageSize - 1u)) != 0u) {
      return Status::InvalidAlignment;
    }
    const auto max_size = slots_.target_slot().size;
    if (rel_offset > max_size || hal::kFlashPageSize > (max_size - rel_offset)) {
      return Status::OutOfBounds;
    }
    if (const auto status = signature_.admit_write(rel_offset, chunk_len, relocs); status != Status::Ok) {
      return status;
    }
    return records_.empty(slots_.target(), false);
  }

  [[nodiscard]] Status program_page(std::uint32_t rel_offset, std::span<const std::uint8_t> data,
                                    const PageRelocs* relocs) noexcept {
    // Copy into an SRAM page buffer padded with 0xFF (unprogrammed NOR flash state).
    auto page = std::array<std::uint8_t, hal::kFlashPageSize>{};
    page.fill(0xFFu);
    std::copy(data.begin(), data.end(), page.begin());

    if (relocs != nullptr) {
      const auto delta = static_cast<std::uint32_t>(slots_.target_base()) - relocs->link_base;
      if (!relocate_page(std::span{page}.first(data.size()), relocs->span(), delta)) {
        return Status::InvalidAlignment;
      }
    }
    if (signature_.is_hashing()) {
      signature_.hash_page(rel_offset, data, relocs);
    }

    const auto offset = slots_.target_slot().offset + rel_offset;
    if (const auto res = flash_.program(offset, page); !res) {
      return to_status(res.error());
    }
    if (signature_.is_hashing()) {
      // Programming only clears bits: over a page that was not erased the flash holds (old AND new), which is not what
      // was signed. Read the page back so the slot provably holds exactly the signed (relocated) bytes.
      const auto stored = flash_.read_view(offset, data.size());
      if (stored.size() != data.size() || !std::equal(stored.begin(), stored.end(), page.begin())) {
        return Status::FlashFailed;
      }
    }
    return Status::Ok;
  }

  [[nodiscard]] static VerifyRequest read_verify_request(std::span<const std::uint8_t> payload) noexcept {
    const auto is_long = payload.size() == 16u;
    return {.size = read_u32_le(&payload[0]),
            .crc = read_u32_le(&payload[4]),
            .link_base = is_long ? read_u32_le(&payload[8]) : 0u,
            .build_id = is_long ? read_u32_le(&payload[12]) : 0u,
            .is_long = is_long};
  }

  // Ok if the image may be taken, should its CRC be right.
  [[nodiscard]] Status admit_verify(const VerifyRequest& request) const noexcept {
    if (request.size == 0u || request.size > slots_.target_slot().size) {
      return Status::OutOfBounds;
    }
    if (const auto status = signature_.admit_verify(request); status != Status::Ok) {
      return status;
    }
    // Checked again: a Confirm or an Activate since SignedBegin may have raised min_version.
    if (signature_.is_required() && !records_.accepts_version(signature_.verified_version().value_or(0u))) {
      return Status::TooOld;
    }
    return Status::Ok;
  }

  FlashBackend& flash_;
  const BootSlots<FlashBackend>& slots_;
  SlotRecords<FlashBackend>& records_;
  SignatureCheck signature_{};
  bool has_relocs_ = false;  // `relocs_` is for the next Write
  PageRelocs relocs_{};
};

}  // namespace rp2040::boot

#endif
