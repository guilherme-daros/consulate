#ifndef CONSULATE_BLE_BONDSTORAGE_HPP
#define CONSULATE_BLE_BONDSTORAGE_HPP

#include <cstddef>
#include <cstdint>
#include <span>

namespace ble {

inline constexpr std::size_t kMaxBonds = 4u;

// Where the bonds are while the board is off: a place for one block of bytes. Peripheral and Central fill it, and know
// what is in it. The bytes hold the keys: whoever can read them can listen in, and pass for either side.
// All of it is called from the main loop only: load() by start(), the others by poll().
struct BondStorage {
  static constexpr std::size_t kBytesPerBond = 40u;
  static constexpr std::size_t kSize = 1u + kMaxBonds * kBytesPerBond;

  // Gives what save() was given last. False if there is nothing, or it is damaged.
  bool (*load)(std::span<std::uint8_t, kSize> bytes) noexcept;
  // If it fails, the bonds are gone after a reset, and the devices have to pair again.
  void (*save)(std::span<const std::uint8_t, kSize> bytes) noexcept;
  // Leaves nothing that could be read, of earlier saves either.
  void (*erase)() noexcept;
};

}  // namespace ble

#endif
