#ifndef CONSULATE_RP2040_BOOT_RELOCATE_HPP
#define CONSULATE_RP2040_BOOT_RELOCATE_HPP

#include <cstddef>
#include <cstdint>
#include <span>

#include "rp2040/boot/Bytes.hpp"
#include "rp2040/hal/Flash.hpp"

// Moving an application image to another slot (the .rpimg format, scripts/internal/rpimg.py).
//
// The image is linked for one flash address and carries the list of its words that hold absolute addresses. Installing
// it in a slot at a different address means adding (slot base - link base) to each of them. The bootloader does that to
// the 256-byte page buffer it already fills before programming flash, one page at a time, so it needs no memory beyond
// the page's own list of offsets. Everything else in the image (Thumb branches, literal-pool loads) is PC-relative and
// moves with it.

namespace rp2040::boot {

inline constexpr std::size_t kMaxPageRelocs = hal::kFlashPageSize / 4u;

// Adds `delta` to the word at each of `offsets` (byte offsets inside `page`, word aligned). Nothing is changed unless
// all offsets are valid.
[[nodiscard]] constexpr bool relocate_page(std::span<std::uint8_t> page, std::span<const std::uint16_t> offsets,
                                           std::uint32_t delta) noexcept {
  for (const auto offset : offsets) {
    if ((offset & 3u) != 0u || static_cast<std::size_t>(offset) + 4u > page.size()) {
      return false;
    }
  }
  for (const auto offset : offsets) {
    write_u32_le(&page[offset], read_u32_le(&page[offset]) + delta);
  }
  return true;
}

}  // namespace rp2040::boot

#endif
