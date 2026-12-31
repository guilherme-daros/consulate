#ifndef CONSULATE_DEMO_SAVED_BONDS_HPP
#define CONSULATE_DEMO_SAVED_BONDS_HPP

// The Bluetooth bonds of the BLE demos, in the second sector of the spare flash: they share them, and an update leaves
// them alone. demo/ota_wifi has the first sector. NOT ENCRYPTED: whoever has the board can read the keys.

#include <cstdint>
#include <span>

#include "ble/BondStorage.hpp"
#include "rp2040/boot/Layout.hpp"
#include "rp2040/boot/SavedRecord.hpp"
#include "rp2040/hal/Flash.hpp"

namespace demo {

namespace saved_bonds_detail {

inline rp2040::hal::Flash g_flash{};

[[nodiscard]] inline auto record() noexcept {
  static_assert(rp2040::boot::kSpareSize >= 2u * rp2040::hal::kFlashSectorSize);
  static_assert(ble::BondStorage::kSize <= rp2040::boot::SavedRecord<rp2040::hal::Flash>::kMaxSize);
  constexpr auto kMagic = std::uint32_t{0x444e'4f42u};  // "BOND"
  return rp2040::boot::SavedRecord{g_flash, rp2040::boot::kSpareOffset + rp2040::hal::kFlashSectorSize, kMagic};
}

}  // namespace saved_bonds_detail

inline constexpr auto kSavedBonds = ble::BondStorage{
    .load =
        [](std::span<std::uint8_t, ble::BondStorage::kSize> bytes) noexcept {
          return saved_bonds_detail::record().load(bytes);
        },
    .save =
        [](std::span<const std::uint8_t, ble::BondStorage::kSize> bytes) noexcept {
          static_cast<void>(saved_bonds_detail::record().save(bytes));
        },
    .erase = []() noexcept { static_cast<void>(saved_bonds_detail::record().erase()); },
};

}  // namespace demo

#endif
