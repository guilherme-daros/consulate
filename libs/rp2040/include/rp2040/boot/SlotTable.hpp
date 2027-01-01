#ifndef CONSULATE_RP2040_BOOT_SLOT_TABLE_HPP
#define CONSULATE_RP2040_BOOT_SLOT_TABLE_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "rp2040/boot/Bytes.hpp"
#include "rp2040/boot/Layout.hpp"
#include "rp2040/hal/Flash.hpp"

// The slot table: which application slot is active, in which state each slot is, and the rules that make an update
// roll back by itself. Pure logic plus a small flash journal; the bootloader and the applications share this header.
//
// Slot states
//   Empty      no image (erased, or never written)
//   Written    a complete image whose CRC was verified, not activated
//   Trial      activated but not yet confirmed by the application; it has `boots_left` boot attempts
//   Confirmed  the application reported itself healthy (or was activated without a trial)
//   Bad        failed its trial or its image is invalid
//
// Update:   write and verify the inactive slot -> activate(trial) -> reboot -> the app calls confirm().
// Rollback: a trial slot that is not confirmed within `boots_left` boots, or whose image is invalid, is marked Bad and
//           the previous Confirmed slot (`fallback`) becomes active again. Nothing is copied: both images stay in
//           place, flipping `active` is a single table record.
// Versions: the highest version that was ever Confirmed is kept (`min_version`), so that an old image with a known
//           hole cannot be brought back with its good signature. OtaUpdater refuses signed images below it, and so does
//           a bootloader that requires signatures; the functions here only keep the number. Rollback is not checked:
//           the way back from an update is an older image.
//
// The table is a journal of 128-byte records in two 4 KB sectors. The newest record with a valid CRC wins. A record is
// appended in the next blank 128-byte cell; when a sector is full the other one is erased and continues the journal.
// A power cut therefore leaves either the previous record or the new one, never a mixture.

namespace rp2040::boot {

enum class SlotState : std::uint8_t {
  Empty = 0u,
  Written = 1u,
  Trial = 2u,
  Confirmed = 3u,
  Bad = 4u,
};

inline constexpr std::uint8_t kNoSlot = 0xFFu;
inline constexpr std::size_t kTableMaxSlots = 3u;
inline constexpr std::uint8_t kDefaultTrialBoots = 3u;

inline constexpr std::uint32_t kRecordSize = 128u;
inline constexpr std::uint32_t kRecordsPerSector = kTableSectorSize / kRecordSize;
inline constexpr std::uint32_t kRecordMagic = 0x42544C53u;  // "SLTB"
inline constexpr std::uint8_t kRecordVersion = 1u;

struct SlotEntry {
  std::uint32_t offset = 0u;  // from the XIP base
  std::uint32_t size = 0u;
  std::uint32_t image_size = 0u;  // bytes of the verified image (0 while Empty)
  std::uint32_t image_crc = 0u;   // CRC32 of those bytes as they sit in flash
  std::uint32_t link_base = 0u;   // address the image was linked for (0 until images are relocatable)
  std::uint32_t build_id = 0u;
  SlotState state = SlotState::Empty;
  std::uint8_t boots_left = 0u;    // remaining boot attempts while Trial
  std::uint32_t app_version = 0u;  // of the signed header; 0 for an unsigned image

  [[nodiscard]] constexpr bool operator==(const SlotEntry&) const noexcept = default;
};

struct TableRecord {
  std::uint32_t seq = 0u;  // grows by one per record; the newest valid record wins
  std::uint8_t slot_count = 0u;
  std::uint8_t active = 0u;         // the slot the bootloader boots
  std::uint8_t fallback = kNoSlot;  // a Confirmed slot to return to, or kNoSlot
  std::array<SlotEntry, kTableMaxSlots> slots{};
  std::uint32_t min_version = 0u;  // the highest version that was ever Confirmed

  [[nodiscard]] constexpr bool operator==(const TableRecord&) const noexcept = default;
};

enum class TableError : std::uint8_t {
  None = 0u,
  BadSlot,     // no such slot
  Busy,        // the slot is protected: it is the running image or the only rollback target
  BadState,    // the slot is not in a state that allows the operation
  NoFallback,  // nothing to roll back to
};

[[nodiscard]] constexpr bool is_runnable(SlotState state) noexcept {
  return state == SlotState::Trial || state == SlotState::Confirmed;
}

// ---- Record encoding ---------------------------------------------------------------------------------------------

// Layout (little-endian): magic u32 | seq u32 | version u8 | slot_count u8 | active u8 | fallback u8 |
// min_version u32 | slots (32 bytes each: offset, size, image_size, image_crc, link_base, build_id u32, state u8,
// boots_left u8, pad u16, app_version u32) | CRC32 of everything before it in the last four bytes.
// A bootloader or an application from before the versions writes zeros in their place. load() repairs what it can.
inline constexpr std::size_t kSlotEntryBytes = 32u;
inline constexpr std::size_t kSlotsOffset = 16u;
inline constexpr std::size_t kRecordCrcOffset = kRecordSize - 4u;
static_assert(kSlotsOffset + kTableMaxSlots * kSlotEntryBytes <= kRecordCrcOffset);

[[nodiscard]] constexpr std::array<std::uint8_t, kRecordSize> encode_record(const TableRecord& rec) noexcept {
  auto out = std::array<std::uint8_t, kRecordSize>{};
  write_u32_le(&out[0], kRecordMagic);
  write_u32_le(&out[4], rec.seq);
  out[8] = kRecordVersion;
  out[9] = rec.slot_count;
  out[10] = rec.active;
  out[11] = rec.fallback;
  write_u32_le(&out[12], rec.min_version);
  for (auto i = std::size_t{0u}; i < kTableMaxSlots; ++i) {
    const auto& slot = rec.slots[i];
    auto* p = &out[kSlotsOffset + i * kSlotEntryBytes];
    write_u32_le(p + 0, slot.offset);
    write_u32_le(p + 4, slot.size);
    write_u32_le(p + 8, slot.image_size);
    write_u32_le(p + 12, slot.image_crc);
    write_u32_le(p + 16, slot.link_base);
    write_u32_le(p + 20, slot.build_id);
    p[24] = static_cast<std::uint8_t>(slot.state);
    p[25] = slot.boots_left;
    write_u32_le(p + 28, slot.app_version);
  }
  write_u32_le(&out[kRecordCrcOffset], crc32({out.data(), kRecordCrcOffset}));
  return out;
}

// nullopt if the state is none that there is; the rest is not checked.
[[nodiscard]] constexpr std::optional<SlotEntry> decode_slot(
    std::span<const std::uint8_t, kSlotEntryBytes> bytes) noexcept {
  if (bytes[24] > static_cast<std::uint8_t>(SlotState::Bad)) {
    return std::nullopt;
  }
  auto slot = SlotEntry{};
  slot.offset = read_u32_le(&bytes[0]);
  slot.size = read_u32_le(&bytes[4]);
  slot.image_size = read_u32_le(&bytes[8]);
  slot.image_crc = read_u32_le(&bytes[12]);
  slot.link_base = read_u32_le(&bytes[16]);
  slot.build_id = read_u32_le(&bytes[20]);
  slot.state = static_cast<SlotState>(bytes[24]);
  slot.boots_left = bytes[25];
  slot.app_version = read_u32_le(&bytes[28]);
  return slot;
}

[[nodiscard]] constexpr bool fits_flash(const SlotEntry& slot, std::uint32_t flash_size) noexcept {
  return slot.offset >= kFirstSlotOffset && (slot.offset % hal::kFlashSectorSize) == 0u && slot.size != 0u &&
         (slot.size % hal::kFlashSectorSize) == 0u && slot.offset <= flash_size &&
         slot.size <= flash_size - slot.offset && slot.image_size <= slot.size;
}

[[nodiscard]] constexpr bool overlaps_any(const SlotEntry& slot, std::span<const SlotEntry> others) noexcept {
  for (const auto& other : others) {
    if (slot.offset < other.offset + other.size && other.offset < slot.offset + slot.size) {
      return true;
    }
  }
  return false;
}

// By its size, magic, version and CRC.
[[nodiscard]] constexpr bool is_record(std::span<const std::uint8_t> bytes) noexcept {
  return bytes.size() == kRecordSize && read_u32_le(&bytes[0]) == kRecordMagic && bytes[8] == kRecordVersion &&
         read_u32_le(&bytes[kRecordCrcOffset]) == crc32({bytes.data(), kRecordCrcOffset});
}

[[nodiscard]] constexpr bool indices_are_valid(const TableRecord& rec) noexcept {
  if (rec.slot_count == 0u || rec.slot_count > kTableMaxSlots || rec.active >= rec.slot_count) {
    return false;
  }
  return rec.fallback == kNoSlot || (rec.fallback < rec.slot_count && rec.fallback != rec.active);
}

// Decodes and validates one 128-byte cell. Anything that could make the bootloader pick or write a wrong place is
// rejected: bad magic/version/CRC, an out-of-range or unaligned slot, overlapping slots, slots that start below the
// first slot offset (inside the bootloader or the table), a bad state.
[[nodiscard]] constexpr std::optional<TableRecord> decode_record(std::span<const std::uint8_t> bytes,
                                                                 std::uint32_t flash_size) noexcept {
  if (!is_record(bytes)) {
    return std::nullopt;
  }
  auto rec = TableRecord{};
  rec.seq = read_u32_le(&bytes[4]);
  rec.slot_count = bytes[9];
  rec.active = bytes[10];
  rec.fallback = bytes[11];
  rec.min_version = read_u32_le(&bytes[12]);
  if (!indices_are_valid(rec)) {
    return std::nullopt;
  }
  for (auto i = std::size_t{0u}; i < rec.slot_count; ++i) {
    const auto slot = decode_slot(bytes.subspan(kSlotsOffset + i * kSlotEntryBytes).first<kSlotEntryBytes>());
    if (!slot.has_value() || !fits_flash(*slot, flash_size) || overlaps_any(*slot, std::span{rec.slots}.first(i))) {
      return std::nullopt;
    }
    rec.slots[i] = *slot;
  }
  return rec;
}

// A freshly formatted record: slot 0 active, every slot Empty.
[[nodiscard]] constexpr TableRecord make_default_record(std::span<const Slot> geometry) noexcept {
  auto rec = TableRecord{};
  rec.seq = 1u;
  rec.slot_count = static_cast<std::uint8_t>(geometry.size() < kTableMaxSlots ? geometry.size() : kTableMaxSlots);
  for (auto i = std::size_t{0u}; i < rec.slot_count; ++i) {
    rec.slots[i].offset = geometry[i].offset;
    rec.slots[i].size = geometry[i].size;
  }
  return rec;
}

// ---- State machine -----------------------------------------------------------------------------------------------
// Pure transitions on a record. Each returns TableError::None and changes the record, or returns an error and leaves it
// untouched. Nothing here touches flash.

// A slot may not be erased or written while it is the running image, or while it is the only way back from a trial.
[[nodiscard]] constexpr bool is_protected(const TableRecord& rec, std::uint8_t slot) noexcept {
  if (slot >= rec.slot_count) {
    return false;
  }
  if (slot == rec.active && is_runnable(rec.slots[slot].state)) {
    return true;
  }
  // The fallback is what plan_boot falls back to whenever the active slot is not a Confirmed image (a trial, or a
  // running slot that was force-erased), so it is the only bootable image then.
  return slot == rec.fallback && rec.slots[rec.active].state != SlotState::Confirmed;
}

// The slot is about to be rewritten: its old image is gone, so it becomes Empty (and stops being a rollback target).
[[nodiscard]] constexpr TableError begin_rewrite(TableRecord& rec, std::uint8_t slot, bool force) noexcept {
  if (slot >= rec.slot_count) {
    return TableError::BadSlot;
  }
  if (is_protected(rec, slot) && !force) {
    return TableError::Busy;
  }
  auto& entry = rec.slots[slot];
  entry.state = SlotState::Empty;
  entry.boots_left = 0u;
  entry.image_size = 0u;
  entry.image_crc = 0u;
  entry.link_base = 0u;
  entry.build_id = 0u;
  entry.app_version = 0u;
  if (rec.fallback == slot) {
    rec.fallback = kNoSlot;
  }
  return TableError::None;
}

// The image in `slot` was written and its CRC verified. Only a slot that is not running changes (a runnable slot keeps
// its state: verifying it again must not demote it).
[[nodiscard]] constexpr TableError mark_written(TableRecord& rec, std::uint8_t slot, std::uint32_t image_size,
                                                std::uint32_t image_crc, std::uint32_t link_base = 0u,
                                                std::uint32_t build_id = 0u, std::uint32_t app_version = 0u) noexcept {
  if (slot >= rec.slot_count) {
    return TableError::BadSlot;
  }
  auto& entry = rec.slots[slot];
  if (is_runnable(entry.state)) {
    return TableError::None;
  }
  if (image_size == 0u || image_size > entry.size) {
    return TableError::BadState;
  }
  entry.state = SlotState::Written;
  entry.image_size = image_size;
  entry.image_crc = image_crc;
  entry.link_base = link_base;
  entry.build_id = build_id;
  entry.app_version = app_version;
  entry.boots_left = 0u;
  return TableError::None;
}

// An image of this version may be installed. The same one again is fine.
[[nodiscard]] constexpr bool is_new_enough(const TableRecord& rec, std::uint32_t app_version) noexcept {
  return app_version >= rec.min_version;
}

namespace detail {
constexpr void set_confirmed(TableRecord& rec, SlotEntry& entry) noexcept {
  entry.state = SlotState::Confirmed;
  entry.boots_left = 0u;
  if (entry.app_version > rec.min_version) {
    rec.min_version = entry.app_version;
  }
}

// A trial needs a boot to spend. One of the one good image would leave nothing to fall back to.
[[nodiscard]] constexpr bool may_try(const TableRecord& rec, std::uint8_t slot, std::uint8_t boots) noexcept {
  return boots != 0u && !(slot == rec.active && rec.slots[slot].state == SlotState::Confirmed);
}

constexpr void make_active(TableRecord& rec, std::uint8_t slot) noexcept {
  auto& old = rec.slots[rec.active];
  if (old.state == SlotState::Confirmed) {
    rec.fallback = rec.active;  // the image we are leaving is the way back
  } else if (old.state == SlotState::Trial) {
    old.state = SlotState::Written;  // never confirmed, but a complete image; the earlier fallback stays
    old.boots_left = 0u;
  }
  rec.active = slot;
  if (rec.fallback == slot) {
    rec.fallback = kNoSlot;
  }
}

[[nodiscard]] constexpr bool has_fallback(const TableRecord& rec) noexcept {
  return rec.fallback != kNoSlot && rec.fallback < rec.slot_count &&
         rec.slots[rec.fallback].state == SlotState::Confirmed;
}
}  // namespace detail

// Makes `slot` the one to boot. `trial`: it must confirm itself within `boots` boots or the previous Confirmed slot
// takes over again; without `trial` the slot is Confirmed straight away (development flashing).
[[nodiscard]] constexpr TableError activate(TableRecord& rec, std::uint8_t slot, bool trial,
                                            std::uint8_t boots = kDefaultTrialBoots) noexcept {
  if (slot >= rec.slot_count) {
    return TableError::BadSlot;
  }
  auto& target = rec.slots[slot];
  if (target.state != SlotState::Written && target.state != SlotState::Confirmed) {
    return TableError::BadState;
  }
  if (trial && !detail::may_try(rec, slot, boots)) {
    return TableError::BadState;
  }
  if (slot != rec.active) {
    detail::make_active(rec, slot);
  }
  if (trial) {
    target.state = SlotState::Trial;
    target.boots_left = boots;
  } else {
    detail::set_confirmed(rec, target);
  }
  return TableError::None;
}

// The running application reports itself healthy.
[[nodiscard]] constexpr TableError confirm(TableRecord& rec) noexcept {
  auto& entry = rec.slots[rec.active];
  if (entry.state == SlotState::Confirmed) {
    return TableError::None;
  }
  if (entry.state != SlotState::Trial) {
    return TableError::BadState;
  }
  detail::set_confirmed(rec, entry);
  return TableError::None;
}

// Switch back to the fallback slot. A trial that never confirmed is marked Bad; a confirmed slot stays Confirmed and
// becomes the new fallback, so rolling back twice returns to where it started.
[[nodiscard]] constexpr TableError rollback(TableRecord& rec) noexcept {
  if (!detail::has_fallback(rec)) {
    return TableError::NoFallback;
  }
  auto& leaving = rec.slots[rec.active];
  const auto leaving_index = rec.active;
  if (leaving.state == SlotState::Trial) {
    leaving.state = SlotState::Bad;
    leaving.boots_left = 0u;
  }
  rec.active = rec.fallback;
  rec.fallback = (leaving.state == SlotState::Confirmed) ? leaving_index : kNoSlot;
  return TableError::None;
}

// What the bootloader does at power-up.
struct BootPlan {
  std::uint8_t slot = kNoSlot;  // the slot to boot, or kNoSlot: nothing bootable, stay in the bootloader
  TableRecord next{};           // the record after this boot attempt (trial boot used, or a rollback)
  bool changed = false;         // `next` differs from the record and must be committed before booting
};

// `bootable(slot)` tells whether the image in the slot has a sane vector table. The active slot boots if it is
// runnable; a Trial slot spends one of its boots_left. A Trial slot out of boots, or a runnable slot with a bad image,
// is marked Bad and the Confirmed fallback takes over (that one is committed too, so the decision is stable across
// reboots).
template <typename Bootable>
[[nodiscard]] constexpr BootPlan plan_boot(const TableRecord& rec, Bootable&& bootable) noexcept {
  auto plan = BootPlan{.slot = kNoSlot, .next = rec, .changed = false};
  auto& active = plan.next.slots[rec.active];

  if (is_runnable(active.state)) {
    const auto exhausted = active.state == SlotState::Trial && active.boots_left == 0u;
    if (!exhausted && bootable(rec.active)) {
      if (active.state == SlotState::Trial) {
        --active.boots_left;
        plan.changed = true;
      }
      plan.slot = rec.active;
      return plan;
    }
    active.state = SlotState::Bad;
    active.boots_left = 0u;
    plan.changed = true;
  }

  const auto fallback = rec.fallback;
  if (detail::has_fallback(rec) && bootable(fallback)) {
    plan.next.active = fallback;
    plan.next.fallback = kNoSlot;
    plan.changed = true;
    plan.slot = fallback;
  }
  return plan;
}

// ---- Flash journal -----------------------------------------------------------------------------------------------

// Stores the table in two sectors of `FlashBackend` (erase / program / read_view like hal::Flash). Single-threaded: the
// caller must make sure nothing else is writing flash (on the device, IRQs are masked by the flash HAL and the second
// core must be held still, see hal::CoreLockout).
template <typename FlashBackend>
class SlotTableStore {
 public:
  explicit SlotTableStore(FlashBackend& flash, std::uint32_t offset = kTableOffset) noexcept
      : flash_(flash), offset_(offset) {}

  // Reads the newest valid record. False if there is none (blank or damaged table). The highest version is the highest
  // of all records that are still there: an older program that wrote the newest one did not know about it.
  [[nodiscard]] bool load() noexcept {
    valid_ = false;
    last_seq_ = 0u;
    auto min_version = std::uint32_t{0u};
    auto best_sector = std::uint32_t{0u};
    auto best_index = std::uint32_t{0u};
    for (auto sector = std::uint32_t{0u}; sector < kTableSectors; ++sector) {
      for (auto index = std::uint32_t{0u}; index < kRecordsPerSector; ++index) {
        const auto decoded = decode_record(cell(sector, index), FlashBackend::kTotalSize);
        if (!decoded.has_value()) {
          continue;
        }
        if (!valid_ || decoded->seq > record_.seq) {
          record_ = *decoded;
          best_sector = sector;
          best_index = index;
          valid_ = true;
        }
        last_seq_ = std::max(last_seq_, decoded->seq);
        min_version = std::max(min_version, decoded->min_version);
      }
    }
    if (!valid_) {
      return false;
    }
    record_.min_version = min_version;
    // Continue after the newest record, skipping a torn cell if there is one.
    sector_ = best_sector;
    next_ = first_blank_cell(best_index + 1u);
    return true;
  }

  // Erases both sectors and writes a record with every slot Empty and the first slot active.
  [[nodiscard]] bool format(std::span<const Slot> geometry) noexcept {
    valid_ = false;
    for (auto sector = std::uint32_t{0u}; sector < kTableSectors; ++sector) {
      if (!flash_.erase(offset_ + sector * kTableSectorSize, kTableSectorSize)) {
        return false;
      }
    }
    const auto rec = make_default_record(geometry);
    if (!write_cell(0u, 0u, rec)) {
      return false;
    }
    record_ = rec;
    last_seq_ = rec.seq;
    sector_ = 0u;
    next_ = 1u;
    valid_ = true;
    return true;
  }

  // Loads the table, formatting a blank or damaged one.
  [[nodiscard]] bool load_or_format(std::span<const Slot> geometry) noexcept { return load() || format(geometry); }

  // Appends `next` (its seq is set here) as the new current record. On failure the current record is unchanged.
  [[nodiscard]] bool commit(TableRecord next) noexcept {
    if (!valid_) {
      return false;
    }
    next.seq = ++last_seq_;  // grows on every attempt: a cell that failed to write must never share a seq
    auto sector = sector_;
    auto index = next_;
    if (index >= kRecordsPerSector) {
      // Sector full: the other one is erased first. The newest record stays valid in this sector until the new one is
      // written, so a power cut in between loses nothing.
      sector = (sector_ + 1u) % kTableSectors;
      if (!flash_.erase(offset_ + sector * kTableSectorSize, kTableSectorSize)) {
        return false;
      }
      index = 0u;
      sector_ = sector;  // the erase destroyed what was there; the cursor must follow
      next_ = 0u;
    }
    next_ = index + 1u;  // even a failed write may leave the cell dirty
    if (!write_cell(sector, index, next)) {
      return false;
    }
    record_ = next;
    return true;
  }

  [[nodiscard]] bool valid() const noexcept { return valid_; }
  [[nodiscard]] const TableRecord& record() const noexcept { return record_; }

 private:
  // In the current sector, from `index` on; kRecordsPerSector if there is none.
  [[nodiscard]] std::uint32_t first_blank_cell(std::uint32_t index) const noexcept {
    while (index < kRecordsPerSector && !is_blank(cell(sector_, index))) {
      ++index;
    }
    return index;
  }

  [[nodiscard]] std::span<const std::uint8_t> cell(std::uint32_t sector, std::uint32_t index) const noexcept {
    return flash_.read_view(offset_ + sector * kTableSectorSize + index * kRecordSize, kRecordSize);
  }

  [[nodiscard]] static bool is_blank(std::span<const std::uint8_t> bytes) noexcept {
    if (bytes.empty()) {
      return false;
    }
    for (const auto byte : bytes) {
      if (byte != 0xFFu) {
        return false;
      }
    }
    return true;
  }

  // Programs one cell. Flash programs whole 256-byte pages, but writing 0xFF leaves a cell unchanged, so the
  // neighbouring cell in the page is not disturbed. The result is read back and compared.
  [[nodiscard]] bool write_cell(std::uint32_t sector, std::uint32_t index, const TableRecord& rec) noexcept {
    constexpr auto kCellsPerPage = hal::kFlashPageSize / kRecordSize;
    auto page = std::array<std::uint8_t, hal::kFlashPageSize>{};
    page.fill(0xFFu);
    const auto bytes = encode_record(rec);
    const auto within = (index % kCellsPerPage) * kRecordSize;
    for (auto i = std::size_t{0u}; i < kRecordSize; ++i) {
      page[within + i] = bytes[i];
    }
    const auto page_offset = offset_ + sector * kTableSectorSize + (index / kCellsPerPage) * hal::kFlashPageSize;
    if (!flash_.program(page_offset, page)) {
      return false;
    }
    const auto back = decode_record(cell(sector, index), FlashBackend::kTotalSize);
    return back.has_value() && *back == rec;
  }

  FlashBackend& flash_;
  std::uint32_t offset_;
  TableRecord record_{};
  std::uint32_t last_seq_ = 0u;  // highest seq ever seen or attempted
  bool valid_ = false;
  std::uint32_t sector_ = 0u;  // sector holding the newest record
  std::uint32_t next_ = 0u;    // next blank cell in that sector (kRecordsPerSector: full)
};

}  // namespace rp2040::boot

#endif
