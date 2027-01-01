#ifndef CONSULATE_RP2040_BOOT_BOOT_SLOTS_HPP
#define CONSULATE_RP2040_BOOT_BOOT_SLOTS_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "rp2040/boot/Bytes.hpp"
#include "rp2040/boot/Layout.hpp"
#include "rp2040/boot/SlotTable.hpp"
#include "rp2040/hal/Flash.hpp"

// Which slot the bootloader works on, and which one it boots.

namespace rp2040::boot {

inline constexpr std::uintptr_t kAppXipBase = hal::kFlashXipBase + kAppFlashOffset;
inline constexpr std::uint32_t kAppMaxSize = hal::kFlashSizeBytes - kAppFlashOffset;

inline constexpr std::uintptr_t kSramBase = 0x20000000u;
inline constexpr std::uintptr_t kSramEnd = 0x20042000u;

// Validates the Cortex-M0+ initial vector table entries [MSP, Reset_Handler] of an app slot.
[[nodiscard]] constexpr bool is_valid_app_header(std::uint32_t initial_sp, std::uint32_t reset_handler,
                                                 std::uintptr_t app_xip_base = kAppXipBase,
                                                 std::uint32_t app_max_size = kAppMaxSize) noexcept {
  if (initial_sp < kSramBase || initial_sp > kSramEnd || (initial_sp & 0x7u) != 0u) {
    return false;
  }
  if ((reset_handler & 1u) == 0u) {
    return false;  // Cortex-M0+ requires Thumb bit set.
  }
  const std::uintptr_t entry = reset_handler & ~std::uintptr_t{1u};
  return (entry >= app_xip_base) && (entry < (app_xip_base + app_max_size));
}

// The application slots: which one the host talks to, and which one boots at power-up.
template <typename FlashBackend>
class BootSlots {
 public:
  // One slot.
  BootSlots(const FlashBackend& flash, Slot slot) noexcept : flash_{flash} { slots_[0] = slot; }

  // At most kMaxSlots, ignoring the rest. An `initial` past the last slot falls back to slot 0.
  BootSlots(const FlashBackend& flash, std::span<const Slot> slots, std::size_t initial) noexcept
      : flash_{flash}, count_{std::min(slots.size(), kMaxSlots)} {
    std::copy_n(slots.begin(), count_, slots_.begin());
    select(initial < count_ ? initial : 0u);
  }

  // The slots of a slot table, and what it says should boot (see plan_boot). `boot_other`: see select_other().
  BootSlots(const FlashBackend& flash, SlotTableStore<FlashBackend>& table, bool boot_other) noexcept
      : flash_{flash}, table_{&table}, count_{std::min<std::size_t>(table.record().slot_count, kMaxSlots)} {
    const auto& rec = table.record();
    for (auto i = std::size_t{0u}; i < count_; ++i) {
      slots_[i] = Slot{rec.slots[i].offset, rec.slots[i].size};
    }
    select(rec.active);
    if (boot_other && select_other()) {
      return;
    }
    plan_ = plan_boot(rec, [this](std::size_t index) noexcept {
      return has_image(index);
    });
    plan_applies_ = true;
    auto_ready_ = plan_.slot != kNoSlot;
    if (auto_ready_) {
      select(plan_.slot);
    }
  }

  [[nodiscard]] std::size_t count() const noexcept { return count_; }

  // The slot the host's commands are about.
  [[nodiscard]] std::size_t target() const noexcept { return target_; }
  [[nodiscard]] const Slot& target_slot() const noexcept { return slots_[target_]; }
  [[nodiscard]] std::uintptr_t target_base() const noexcept { return hal::kFlashXipBase + slots_[target_].offset; }

  void select(std::size_t index) noexcept { target_ = index; }

  // The slot that is not active becomes the one that boots, once, without touching the table. False, and no effect,
  // without a table or a second slot.
  bool select_other() noexcept {
    if (table_ == nullptr || count_ < 2u) {
      return false;
    }
    select((static_cast<std::size_t>(table_->record().active) + 1u) % count_);
    plan_applies_ = false;
    auto_ready_ = has_image(target_);
    other_selected_ = true;
    return true;
  }

  [[nodiscard]] bool other_selected() const noexcept { return other_selected_; }

  // Whether slot `index` starts with a sane vector table (initial SP in SRAM, Thumb reset vector inside the slot).
  [[nodiscard]] bool has_image(std::size_t index) const noexcept {
    if (index >= count_) {
      return false;
    }
    const auto& slot = slots_[index];
    const auto hdr = flash_.read_view(slot.offset, 8u);
    if (hdr.size() < 8u) {
      return false;
    }
    return is_valid_app_header(read_u32_le(&hdr[0]), read_u32_le(&hdr[4]), hal::kFlashXipBase + slot.offset, slot.size);
  }

  // Whether power-up should boot on its own: the table's choice has a bootable image (without a table: the target slot
  // has one).
  [[nodiscard]] bool auto_boot_ready() const noexcept { return table_ != nullptr ? auto_ready_ : has_image(target_); }

  // Applies the table's decision for an automatic boot: spends a trial boot, or records a rollback.
  void commit_auto_boot() noexcept {
    if (table_ != nullptr && plan_applies_ && plan_.changed) {
      // If the record cannot be written the boot goes ahead anyway: refusing would turn a flash fault into a brick.
      (void)table_->commit(plan_.next);
      plan_.changed = false;
    }
  }

 private:
  const FlashBackend& flash_;
  SlotTableStore<FlashBackend>* table_ = nullptr;
  std::array<Slot, kMaxSlots> slots_{};
  std::size_t count_ = 1u;
  std::size_t target_ = 0u;
  BootPlan plan_{};
  bool plan_applies_ = false;  // `plan_` is the table's decision for an automatic boot (not the GP15 override)
  bool auto_ready_ = false;
  bool other_selected_ = false;  // the GP15 override is in effect
};

}  // namespace rp2040::boot

#endif
