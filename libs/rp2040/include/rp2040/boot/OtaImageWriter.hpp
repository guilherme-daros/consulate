#ifndef CONSULATE_RP2040_BOOT_OTA_IMAGE_WRITER_HPP
#define CONSULATE_RP2040_BOOT_OTA_IMAGE_WRITER_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "rp2040/boot/Bytes.hpp"
#include "rp2040/boot/OtaStatus.hpp"
#include "rp2040/boot/Relocate.hpp"
#include "rp2040/boot/Sha256.hpp"
#include "rp2040/boot/Signing.hpp"
#include "rp2040/hal/Flash.hpp"

// The flash side of an update from inside the running application (see OtaUpdate.hpp): the image goes into an erased
// slot page by page, relocated, and is hashed on the way together with the relocation offsets.

namespace rp2040::boot::detail {

// The caller's list of relocation offsets, used up page by page.
class OtaRelocs {
 public:
  void begin(std::span<const std::uint32_t> relocs, std::uint32_t image_size) noexcept {
    relocs_ = relocs;
    image_size_ = image_size;
    hash_ = Sha256{};
    next_min_ = 0u;
    next_ = 0u;
  }

  // Takes the offsets that fall inside the page at `page_start` off the list, and hashes them. Returns how many, or
  // nothing if it is not the list that begin() saw.
  [[nodiscard]] std::optional<std::size_t> take_page(std::uint32_t page_start,
                                                     std::span<std::uint16_t> in_page) noexcept {
    auto count = std::size_t{0u};
    while (next_ < relocs_.size()) {
      const auto offset = relocs_[next_];  // read once: the list is the caller's
      if (offset >= page_start + hal::kFlashPageSize) {
        break;
      }
      if (offset < page_start || count == in_page.size() || !is_next(offset)) {
        return std::nullopt;
      }
      auto word = std::array<std::uint8_t, 4>{};
      write_u32_le(word.data(), offset);
      hash_.update(word);
      next_min_ = offset + 1u;
      in_page[count++] = static_cast<std::uint16_t>(offset - page_start);
      ++next_;
    }
    return count;
  }

  [[nodiscard]] bool all_taken() const noexcept { return next_ == relocs_.size(); }
  // Of the offsets as they were applied, not as they were announced. Once.
  [[nodiscard]] Sha256::Digest finish_hash() noexcept { return hash_.finish(); }

 private:
  // Word aligned, after the one before it, and inside the image.
  [[nodiscard]] bool is_next(std::uint32_t offset) const noexcept {
    return offset >= next_min_ && (offset & 3u) == 0u && static_cast<std::uint64_t>(offset) + 4u <= image_size_;
  }

  std::span<const std::uint32_t> relocs_{};
  std::uint32_t image_size_ = 0u;
  Sha256 hash_{};
  std::uint32_t next_min_ = 0u;
  std::size_t next_ = 0u;
};

template <typename FlashBackend>
class OtaImageWriter {
 public:
  explicit OtaImageWriter(FlashBackend& flash) noexcept : flash_{flash} {}

  // The slot has been erased.
  void begin(std::uint32_t slot_offset, const SignedHeader& header, std::span<const std::uint32_t> relocs) noexcept {
    relocs_.begin(relocs, header.image_size);
    image_hash_ = Sha256{};
    slot_offset_ = slot_offset;
    delta_ = static_cast<std::uint32_t>(hal::kFlashXipBase + slot_offset) - header.link_base;
    programmed_ = 0u;
    fill_ = 0u;
  }

  [[nodiscard]] std::uint32_t slot_offset() const noexcept { return slot_offset_; }

  // The next bytes of the image. The caller has checked that they are not too many.
  [[nodiscard]] OtaStatus write(std::span<const std::uint8_t> data) noexcept {
    image_hash_.update(data);
    while (!data.empty()) {
      const auto room = page_.size() - fill_;
      const auto take = std::min(room, data.size());
      std::copy_n(data.begin(), take, page_.begin() + static_cast<std::ptrdiff_t>(fill_));
      fill_ += take;
      data = data.subspan(take);
      if (fill_ == page_.size()) {
        if (const auto status = flush(); status != OtaStatus::Ok) {
          return status;
        }
      }
    }
    return OtaStatus::Ok;
  }

  // All of the image has been through write(): programs what is left of it.
  [[nodiscard]] OtaStatus finish() noexcept {
    if (fill_ > 0u) {
      if (const auto status = flush(); status != OtaStatus::Ok) {
        return status;
      }
    }
    // Otherwise there are offsets that never fell inside a page that was written.
    return relocs_.all_taken() ? OtaStatus::Ok : OtaStatus::BadRelocs;
  }

  // What the signature is for: the header prefix, the image, and its relocation offsets. Once, after finish().
  [[nodiscard]] Sha256::Digest signed_digest(std::span<const std::uint8_t, kSignedPrefixBytes> prefix) noexcept {
    auto outer = Sha256{};
    outer.update(prefix);
    outer.update(image_hash_.finish());
    outer.update(relocs_.finish_hash());
    return outer.finish();
  }

 private:
  // Programs the buffered page (fill_ bytes, padded with 0xFF), relocated, and reads it back.
  [[nodiscard]] OtaStatus flush() noexcept {
    auto page = std::array<std::uint8_t, hal::kFlashPageSize>{};
    page.fill(0xFFu);
    std::copy_n(page_.begin(), fill_, page.begin());
    auto in_page = std::array<std::uint16_t, kMaxPageRelocs>{};
    const auto count = relocs_.take_page(programmed_, in_page);
    if (!count) {
      return OtaStatus::BadRelocs;
    }
    if (!relocate_page(std::span{page}.first(fill_), {in_page.data(), *count}, delta_)) {
      return OtaStatus::BadRelocs;
    }
    if (!flash_.program(slot_offset_ + programmed_, page)) {
      return OtaStatus::FlashFailed;
    }
    const auto stored = flash_.read_view(slot_offset_ + programmed_, static_cast<std::uint32_t>(fill_));
    if (stored.size() != fill_ || !std::equal(stored.begin(), stored.end(), page.begin())) {
      return OtaStatus::FlashFailed;
    }
    programmed_ += static_cast<std::uint32_t>(fill_);
    fill_ = 0u;
    return OtaStatus::Ok;
  }

  FlashBackend& flash_;
  OtaRelocs relocs_{};
  Sha256 image_hash_{};
  std::uint32_t slot_offset_ = 0u;
  std::uint32_t delta_ = 0u;
  std::uint32_t programmed_ = 0u;
  std::array<std::uint8_t, hal::kFlashPageSize> page_{};
  std::size_t fill_ = 0u;
};

}  // namespace rp2040::boot::detail

#endif
