#ifndef CONSULATE_RP2040_BOOT_OTA_SLOTS_HPP
#define CONSULATE_RP2040_BOOT_OTA_SLOTS_HPP

#include <algorithm>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>

#include "rp2040/boot/AppSlot.hpp"
#include "rp2040/boot/Bytes.hpp"
#include "rp2040/boot/OtaStatus.hpp"
#include "rp2040/boot/Signing.hpp"
#include "rp2040/boot/SlotTable.hpp"
#include "rp2040/hal/Flash.hpp"

// The slot table's side of an update from inside the running application (see OtaUpdate.hpp): which slot it goes to,
// and what the table says about that slot before and after.

namespace rp2040::boot {

// What the slot table knows about an image, by its build id.
enum class Known : std::uint8_t { No, Running, Failed };

namespace detail {

inline constexpr std::uint32_t kOtaSramBase = 0x20000000u;
inline constexpr std::uint32_t kOtaSramEnd = 0x20042000u;

// See OtaUpdater::inactive_slot().
[[nodiscard]] constexpr std::optional<std::uint8_t> find_inactive_slot(const TableRecord& rec,
                                                                       std::uint32_t address) noexcept {
  const auto running = slot_containing(rec, address);
  const auto avoid = running.has_value() ? *running : rec.active;
  auto first = std::optional<std::uint8_t>{};
  for (auto i = std::uint8_t{0u}; i < rec.slot_count; ++i) {
    if (i == avoid) {
      continue;
    }
    if (!is_protected(rec, i)) {
      return i;  // a slot that can be rewritten
    }
    if (!first.has_value()) {
      first = i;  // otherwise the first other one, so that begin() reports SlotBusy
    }
  }
  return first;
}

// The image starts with a stack pointer in RAM, and the address of its first instruction, which is in the image.
template <typename FlashBackend>
[[nodiscard]] bool has_sane_vectors(FlashBackend& flash, std::uint32_t slot_offset, std::uint32_t image_size) noexcept {
  const auto vectors = flash.read_view(slot_offset, 8u);
  const auto sp = read_u32_le(&vectors[0]);
  const auto reset = read_u32_le(&vectors[4]);
  const auto entry = reset & ~std::uint32_t{1u};
  const auto base = static_cast<std::uint32_t>(hal::kFlashXipBase + slot_offset);
  return sp >= kOtaSramBase && sp <= kOtaSramEnd && (sp & 7u) == 0u && (reset & 1u) != 0u && entry >= base &&
         entry < base + image_size;
}

// Written, and the one to boot.
[[nodiscard]] constexpr bool mark_bootable(TableRecord& rec, std::uint8_t slot, const SignedHeader& header,
                                           std::uint32_t crc, bool trial) noexcept {
  return mark_written(rec, slot, header.image_size, crc, header.link_base, header.build_id, header.app_version) ==
             TableError::None &&
         activate(rec, slot, trial) == TableError::None;
}

template <typename FlashBackend>
class OtaSlots {
 public:
  OtaSlots(FlashBackend& flash, std::uint32_t running_address) noexcept
      : flash_{flash}, store_{flash}, running_address_{running_address} {}

  // See OtaUpdater::known().
  [[nodiscard]] Known known(const SignedHeader& header) noexcept {
    if (!store_.load()) {
      return Known::No;
    }
    const auto& table = store_.record();
    const auto running = slot_containing(table, running_address_);
    if (running && table.slots[*running].build_id == header.build_id) {
      return Known::Running;
    }
    const auto slots = std::span{table.slots}.first(table.slot_count);
    const auto has_failed = std::ranges::any_of(slots, [&](const SlotEntry& slot) {
      return slot.state == SlotState::Bad && slot.build_id == header.build_id;
    });
    return has_failed ? Known::Failed : Known::No;
  }

  // The slot for the image, by the table as it is in the flash now.
  [[nodiscard]] std::expected<std::uint8_t, OtaStatus> find_target(const SignedHeader& header) noexcept {
    if (!store_.load()) {
      return std::unexpected(OtaStatus::NoTable);
    }
    if (!is_new_enough(store_.record(), header.app_version)) {
      return std::unexpected(OtaStatus::TooOld);
    }
    // Running a slot that is not the active one (the GP15 override) is not a state to update from.
    const auto running = slot_containing(store_.record(), running_address_);
    if (running.has_value() && *running != store_.record().active) {
      return std::unexpected(OtaStatus::BadState);
    }
    const auto target = find_inactive_slot(store_.record(), running_address_);
    if (!target.has_value()) {
      return std::unexpected(OtaStatus::NoSlot);
    }
    if (header.image_size > store_.record().slots[*target].size) {
      return std::unexpected(OtaStatus::TooLarge);
    }
    return *target;
  }

  // Where a slot that find_target() gave starts in the flash.
  [[nodiscard]] std::uint32_t offset_of(std::uint8_t slot) const noexcept { return store_.record().slots[slot].offset; }

  // The table calls the slot Empty before its first sector is erased.
  [[nodiscard]] OtaStatus clear(std::uint8_t slot, std::uint32_t slot_offset, std::uint32_t image_size) noexcept {
    auto next = store_.record();
    if (begin_rewrite(next, slot, false) != TableError::None) {
      return OtaStatus::SlotBusy;
    }
    if (!(next == store_.record()) && !store_.commit(next)) {
      return OtaStatus::TableFailed;
    }
    const auto sectors = (image_size + hal::kFlashSectorSize - 1u) / hal::kFlashSectorSize;
    return flash_.erase(slot_offset, sectors * hal::kFlashSectorSize) ? OtaStatus::Ok : OtaStatus::FlashFailed;
  }

  // The signature is good: checks the vector table, then Written + active in one table commit.
  [[nodiscard]] OtaStatus install(std::uint8_t slot, std::uint32_t slot_offset, const SignedHeader& header,
                                  bool trial) noexcept {
    if (!has_sane_vectors(flash_, slot_offset, header.image_size)) {
      return OtaStatus::BadImage;
    }
    // The table may have moved on during a long download (the app confirmed itself, say): look again.
    if (!store_.load()) {
      return OtaStatus::NoTable;
    }
    auto next = store_.record();
    if (slot >= next.slot_count || next.slots[slot].state != SlotState::Empty) {
      return OtaStatus::BadState;
    }
    if (!is_new_enough(next, header.app_version)) {
      return OtaStatus::TooOld;
    }
    const auto crc = crc32(flash_.read_view(slot_offset, header.image_size));
    if (!mark_bootable(next, slot, header, crc, trial)) {
      return OtaStatus::BadState;
    }
    return store_.commit(next) ? OtaStatus::Ok : OtaStatus::TableFailed;
  }

 private:
  FlashBackend& flash_;
  SlotTableStore<FlashBackend> store_;
  std::uint32_t running_address_;
};

}  // namespace detail

}  // namespace rp2040::boot

#endif
