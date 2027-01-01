#ifndef CONSULATE_RP2040_BOOT_SAVEDRECORD_HPP
#define CONSULATE_RP2040_BOOT_SAVEDRECORD_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "rp2040/boot/Bytes.hpp"
#include "rp2040/hal/Flash.hpp"

// A small block of an application's own data in one flash sector, for example in the spare flash (Layout.hpp), where an
// update of the application leaves it alone. That is only there if has_spare_flash() (AppSlot.hpp) says so: otherwise
// THE PROGRAM MAY BE IN THAT PLACE, and would erase itself. NOT ENCRYPTED: whoever has the board can read the data.
//
//   constexpr auto kMine = rp2040::boot::kSpareOffset;  // the demos have both sectors: see docs/slot-table.md
//   auto saved = rp2040::boot::SavedRecord{flash, kMine, 0x12345678u};
//   if (!saved.load(bytes)) { ... nothing there ... }
//   saved.save(bytes);
//
// Each save() takes the next of the sector's 16 pages, and the sector is erased when all are used: one erase (about
// 45 ms, with interrupts masked) for 16 saves. A power cut during a save leaves the one before it. A cut during that
// erase, or before the save after it is done, may leave nothing, or an older save. A second core must be held still, as
// for all flash writes.

namespace rp2040::boot {

template <typename Flash>
class SavedRecord {
 public:
  // One page: magic u32 | number of the save u32 | size u32 | data | CRC32 of all before it.
  static constexpr std::size_t kHeaderBytes = 12u;
  static constexpr std::size_t kMaxSize = hal::kFlashPageSize - kHeaderBytes - 4u;

  // `offset` is that of a sector. `magic` says whose data it is: another program's is not taken for it.
  SavedRecord(Flash& flash, std::uint32_t offset, std::uint32_t magic) noexcept
      : flash_{flash}, offset_{offset}, magic_{magic} {}

  // False, and `data` is as it was, if nothing is saved, or the newest save has another size.
  [[nodiscard]] bool load(std::span<std::uint8_t> data) const noexcept {
    const auto newest = find_newest();
    if (!newest || newest->data.size() != data.size()) {
      return false;
    }
    std::ranges::copy(newest->data, data.begin());
    return true;
  }

  // Writes nothing if the same is saved already. False if it is too long, or the flash did not take it.
  [[nodiscard]] bool save(std::span<const std::uint8_t> data) noexcept {
    if (data.size() > kMaxSize) {
      return false;
    }
    const auto newest = find_newest();
    if (newest && std::ranges::equal(newest->data, data)) {
      return true;
    }
    auto page = std::array<std::uint8_t, hal::kFlashPageSize>{};
    write_u32_le(&page[0], magic_);
    write_u32_le(&page[4], newest ? newest->number + 1u : 1u);
    write_u32_le(&page[8], static_cast<std::uint32_t>(data.size()));
    std::ranges::copy(data, page.begin() + kHeaderBytes);
    write_u32_le(&page[kCrcAt], crc32(std::span{page}.first(kCrcAt)));

    auto at = find_blank(newest ? newest->page + 1u : 0u);
    if (at == kPages) {
      at = 0u;
      if (!erase()) {
        return false;
      }
    }
    return flash_.program(page_offset(at), page).has_value() && std::ranges::equal(view(at), page);
  }

  // Leaves nothing of any save. False if the flash did not do it.
  [[nodiscard]] bool erase() noexcept {
    return is_sector_blank() || (flash_.erase(offset_, hal::kFlashSectorSize).has_value() && is_sector_blank());
  }

 private:
  static constexpr std::size_t kCrcAt = hal::kFlashPageSize - 4u;
  static constexpr std::uint32_t kPages = hal::kFlashSectorSize / hal::kFlashPageSize;

  struct Found {
    std::uint32_t page;
    std::uint32_t number;
    std::span<const std::uint8_t> data;
  };

  [[nodiscard]] std::uint32_t page_offset(std::uint32_t page) const noexcept {
    return offset_ + page * hal::kFlashPageSize;
  }
  [[nodiscard]] std::span<const std::uint8_t> view(std::uint32_t page) const noexcept {
    return flash_.read_view(page_offset(page), hal::kFlashPageSize);
  }
  [[nodiscard]] static bool is_blank(std::span<const std::uint8_t> bytes) noexcept {
    return std::ranges::all_of(bytes, [](std::uint8_t byte) {
      return byte == 0xffu;
    });
  }
  // From this page on; kPages if there is none. One that is not blank is a save that was cut off.
  [[nodiscard]] std::uint32_t find_blank(std::uint32_t page) const noexcept {
    while (page < kPages && !is_blank(view(page))) {
      ++page;
    }
    return page;
  }
  [[nodiscard]] bool is_sector_blank() const noexcept {
    return is_blank(flash_.read_view(offset_, hal::kFlashSectorSize));
  }

  [[nodiscard]] std::optional<Found> find_newest() const noexcept {
    auto newest = std::optional<Found>{};
    for (auto page = std::uint32_t{0u}; page < kPages; ++page) {
      const auto bytes = view(page);
      const auto size = read_u32_le(&bytes[8]);
      const auto number = read_u32_le(&bytes[4]);
      if (read_u32_le(&bytes[0]) == magic_ && size <= kMaxSize && (!newest || number > newest->number) &&
          read_u32_le(&bytes[kCrcAt]) == crc32(bytes.first(kCrcAt))) {
        newest = Found{.page = page, .number = number, .data = bytes.subspan(kHeaderBytes, size)};
      }
    }
    return newest;
  }

  Flash& flash_;
  std::uint32_t offset_;
  std::uint32_t magic_;
};

}  // namespace rp2040::boot

#endif
