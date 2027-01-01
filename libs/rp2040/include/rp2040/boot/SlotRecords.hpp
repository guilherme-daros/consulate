#ifndef CONSULATE_RP2040_BOOT_SLOT_RECORDS_HPP
#define CONSULATE_RP2040_BOOT_SLOT_RECORDS_HPP

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "rp2040/boot/Bytes.hpp"
#include "rp2040/boot/SignatureCheck.hpp"
#include "rp2040/boot/SlotTable.hpp"
#include "rp2040/boot/UartBootFrame.hpp"

// What the commands of the UART bootloader change in the slot table.

namespace rp2040::boot {

[[nodiscard]] constexpr Status to_status(TableError err) noexcept {
  switch (err) {
    case TableError::None:
      return Status::Ok;
    case TableError::BadSlot:
      return Status::OutOfBounds;
    case TableError::Busy:
      return Status::SlotBusy;
    case TableError::BadState:
      return Status::BadState;
    case TableError::NoFallback:
      return Status::NoFallback;
  }
  return Status::BadState;
}

// The slot table as the host's commands change it. Without a table there is nothing to record, and nothing that stands
// in the way of an install.
template <typename FlashBackend>
class SlotRecords {
 public:
  explicit SlotRecords(SlotTableStore<FlashBackend>* table = nullptr) noexcept : table_{table} {}

  [[nodiscard]] bool has_table() const noexcept { return table_ != nullptr; }

  // Programming over a slot that holds an image would AND the new bits into it while the table still calls it
  // Written / Confirmed: the slot becomes Empty first (a normal install erases first, so this is already so).
  [[nodiscard]] Status empty(std::size_t slot, bool force) noexcept {
    if (table_ == nullptr) {
      return Status::Ok;
    }
    auto next = table_->record();
    return commit(next, begin_rewrite(next, static_cast<std::uint8_t>(slot), force));
  }

  // Records the image in the slot. `signed_version` is the version in its signed header, if it has one. False if the
  // table could not be written.
  [[nodiscard]] bool remember_written(std::size_t slot, const VerifyRequest& image,
                                      std::optional<std::uint32_t> signed_version) noexcept {
    if (table_ == nullptr) {
      return true;
    }
    auto next = table_->record();
    // Verifying an image that is Written already does not make it another one.
    const auto& now = next.slots[slot];
    const auto same = now.state == SlotState::Written && now.image_size == image.size && now.image_crc == image.crc;
    const auto version = signed_version.value_or(same ? now.app_version : 0u);
    const auto marked = mark_written(next, static_cast<std::uint8_t>(slot), image.size, image.crc, image.link_base,
                                     image.build_id, version);
    return marked != TableError::None || commit(next, marked) == Status::Ok;
  }

  // Only a slot the table calls installed (Verify makes it Written, and only after a good signature): a half written
  // one is Empty, whatever its vector table looks like.
  [[nodiscard]] bool is_installed(std::size_t slot) const noexcept {
    return table_ != nullptr && table_->record().slots[slot].state != SlotState::Empty &&
           table_->record().slots[slot].state != SlotState::Bad;
  }

  // Whether no newer version has been confirmed.
  [[nodiscard]] bool accepts_version(std::uint32_t app_version) const noexcept {
    return table_ == nullptr || is_new_enough(table_->record(), app_version);
  }

  // Booting the active Trial slot by hand spends a trial boot like a power-up would.
  void spend_trial_boot(std::size_t slot) noexcept {
    if (table_ == nullptr) {
      return;
    }
    auto next = table_->record();
    auto& entry = next.slots[slot];
    if (slot == next.active && entry.state == SlotState::Trial && entry.boots_left > 0u) {
      --entry.boots_left;
      (void)table_->commit(next);
    }
  }

  // The rest needs a table.

  [[nodiscard]] Status activate_slot(std::uint8_t slot, bool trial) noexcept {
    auto next = table_->record();
    return commit(next, activate(next, slot, trial));
  }

  [[nodiscard]] Status confirm_active() noexcept {
    auto next = table_->record();
    return commit(next, confirm(next));
  }

  [[nodiscard]] Status roll_back() noexcept {
    auto next = table_->record();
    return commit(next, rollback(next));
  }

  // The reply to Command::Table, in `reply`. Returns its size.
  [[nodiscard]] std::size_t write_reply(std::span<std::uint8_t, kTableReplyBytes> reply,
                                        bool with_versions) const noexcept {
    const auto& rec = table_->record();
    reply[0] = rec.active;
    reply[1] = rec.fallback;
    reply[2] = rec.slot_count;
    reply[3] = 0u;
    write_u32_le(&reply[4], rec.seq);
    for (auto i = std::size_t{0u}; i < rec.slot_count; ++i) {
      auto* p = &reply[kTableReplyHeaderBytes + i * kTableReplyEntryBytes];
      const auto& slot = rec.slots[i];
      p[0] = static_cast<std::uint8_t>(slot.state);
      p[1] = slot.boots_left;
      p[2] = 0u;
      p[3] = 0u;
      write_u32_le(p + 4, slot.offset);
      write_u32_le(p + 8, slot.size);
      write_u32_le(p + 12, slot.image_size);
      write_u32_le(p + 16, slot.image_crc);
      write_u32_le(p + 20, slot.link_base);
      write_u32_le(p + 24, slot.build_id);
    }
    auto size = kTableReplyHeaderBytes + rec.slot_count * kTableReplyEntryBytes;
    if (with_versions) {
      for (auto i = std::size_t{0u}; i < rec.slot_count; ++i, size += kTableReplyVersionBytes) {
        write_u32_le(&reply[size], rec.slots[i].app_version);
      }
      write_u32_le(&reply[size], rec.min_version);
      size += kTableReplyVersionBytes;
    }
    return size;
  }

 private:
  // Writes `next`, which a change that ended in `err` made, unless it failed or changed nothing.
  [[nodiscard]] Status commit(const TableRecord& next, TableError err) noexcept {
    if (err != TableError::None) {
      return to_status(err);
    }
    return next == table_->record() || table_->commit(next) ? Status::Ok : Status::TableFailed;
  }

  SlotTableStore<FlashBackend>* table_;
};

}  // namespace rp2040::boot

#endif
