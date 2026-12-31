#ifndef CONSULATE_RP2040_BOOT_APP_SLOT_HPP
#define CONSULATE_RP2040_BOOT_APP_SLOT_HPP

#include <cstdint>
#include <optional>

#include "rp2040/boot/SlotTable.hpp"
#include "rp2040/hal/Flash.hpp"
#include "rp2040/regs/svd/Nvic.hpp"

// What a running application can do with the slot table: look at it, confirm itself after an update, or give the update
// up. The bootloader owns everything else (writing slots, activating one).
//
//   if (self_test_passed) { rp2040::boot::confirm(); }   // Trial -> Confirmed; otherwise the bootloader rolls back
//
// These write flash through hal::Flash: interrupts are masked for the few milliseconds of an erase / program, and
// the second core must not be running code from flash meanwhile: hold it with hal::CoreLockout first. A confirm that
// changes nothing (already Confirmed) writes nothing.
//
// Every function takes the flash and an address inside the running image as parameters (host-testable); the
// overloads without them use the real flash and the address of this very code. (Not SCB.VTOR: the startup code moves
// the vector table to SRAM so handlers can be installed, so VTOR no longer points into the slot.)

namespace rp2040::boot {

// The slot that contains `address` (an XIP address; any byte of the image will do), if any.
[[nodiscard]] constexpr std::optional<std::uint8_t> slot_containing(const TableRecord& rec,
                                                                    std::uint32_t address) noexcept {
  if (address < hal::kFlashXipBase) {
    return std::nullopt;
  }
  const auto offset = address - static_cast<std::uint32_t>(hal::kFlashXipBase);
  for (auto i = std::uint8_t{0u}; i < rec.slot_count; ++i) {
    if (offset >= rec.slots[i].offset && offset - rec.slots[i].offset < rec.slots[i].size) {
      return i;
    }
  }
  return std::nullopt;
}

// The current table, or nothing if the device has no valid one (e.g. the app was flashed without a bootloader).
template <typename FlashBackend>
[[nodiscard]] std::optional<TableRecord> read_table(FlashBackend& flash) noexcept {
  auto store = SlotTableStore<FlashBackend>{flash};
  if (!store.load()) {
    return std::nullopt;
  }
  return store.record();
}

// Marks the running application healthy. False if there is no table, the running image is not the active slot (for
// example it was started by the GP15 override), or the slot cannot be confirmed (it is Bad or Empty).
template <typename FlashBackend>
[[nodiscard]] bool confirm(FlashBackend& flash, std::uint32_t image_address) noexcept {
  auto store = SlotTableStore<FlashBackend>{flash};
  if (!store.load()) {
    return false;
  }
  auto next = store.record();
  const auto running = slot_containing(next, image_address);
  if (!running.has_value() || *running != next.active || boot::confirm(next) != TableError::None) {
    return false;
  }
  return next == store.record() || store.commit(next);
}

// Gives the running (trial) application up: the previous Confirmed slot becomes active again. The caller reboots.
template <typename FlashBackend>
[[nodiscard]] bool rollback(FlashBackend& flash, std::uint32_t image_address) noexcept {
  auto store = SlotTableStore<FlashBackend>{flash};
  if (!store.load()) {
    return false;
  }
  auto next = store.record();
  const auto running = slot_containing(next, image_address);
  if (!running.has_value() || *running != next.active || boot::rollback(next) != TableError::None) {
    return false;
  }
  return store.commit(next);
}

extern "C" const std::uint8_t __flash_image_start[];  // of the linker scripts

// Whether the spare flash (Layout.hpp) is there for this program. Only an application that a bootloader starts has it:
// a program that is linked for the start of the flash may have its own code in that place.
[[nodiscard]] inline bool has_spare_flash() noexcept {
  return reinterpret_cast<std::uintptr_t>(&__flash_image_start[0]) >= hal::kFlashXipBase + kFirstSlotOffset;
}

// An address inside the running image: where this function itself lives in flash. It identifies the slot the code was
// started from, whatever SCB.VTOR points at (the startup code relocates the vector table to SRAM).
[[nodiscard]] inline std::uint32_t running_image_address() noexcept {
  return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&running_image_address));
}

[[nodiscard]] inline std::optional<TableRecord> read_table() noexcept {
  auto flash = hal::Flash{};
  return read_table(flash);
}
[[nodiscard]] inline bool confirm() noexcept {
  auto flash = hal::Flash{};
  return confirm(flash, running_image_address());
}
[[nodiscard]] inline bool rollback() noexcept {
  auto flash = hal::Flash{};
  return rollback(flash, running_image_address());
}

}  // namespace rp2040::boot

#endif
