#ifndef CONSULATE_RP2040_BOOT_LAYOUT_HPP
#define CONSULATE_RP2040_BOOT_LAYOUT_HPP

#include <array>
#include <cstddef>
#include <cstdint>

// Flash layout shared by the bootloader, the applications and the host tools (2 MB Pico flash). Changing any of these
// means reflashing the bootloader and every application, so they are decided once, here.
//
//   0x10000000 .. 0x1000BFFF  (48 KB)   bootloader (boot2 + vectors + code; headroom for CRC / signature code)
//   0x1000C000 .. 0x1000DFFF  (8 KB)    slot table journal: two 4 KB sectors (rp2040/boot/SlotTable.hpp)
//   0x1000E000 .. 0x1000FFFF  (8 KB)    spare: an application's own data, which updates leave alone
//                                       (only under the bootloader: has_spare_flash() in AppSlot.hpp)
//   0x10010000 .. 0x10107FFF  (992 KB)  application slot A
//   0x10108000 .. 0x101FFFFF  (992 KB)  application slot B
//
// Slot geometry is also stored in the slot table (data, not constants), so a later layout can differ per device without
// a new bootloader; these are the defaults a blank table is formatted with.

namespace rp2040::boot {

// An application slot: where it starts in flash (offset from the XIP base) and how much room it has. Apps run in place
// from flash and are not position-independent, so an image is linked for exactly one slot (see rp2040_app.ld).
struct Slot {
  std::uint32_t offset = 0u;
  std::uint32_t size = 0u;
};

inline constexpr std::uint32_t kBootloaderSlotSize = 48u * 1024u;   // everything below the slot table
inline constexpr std::uint32_t kTableOffset = kBootloaderSlotSize;  // 0x0000C000
inline constexpr std::uint32_t kTableSectors = 2u;
inline constexpr std::uint32_t kTableSectorSize = 4096u;
inline constexpr std::uint32_t kSpareOffset = kTableOffset + kTableSectors * kTableSectorSize;  // 0x0000E000
inline constexpr std::uint32_t kFirstSlotOffset = 64u * 1024u;                                  // 0x00010000
inline constexpr std::uint32_t kSpareSize = kFirstSlotOffset - kSpareOffset;
inline constexpr std::uint32_t kAppFlashOffset = kFirstSlotOffset;

inline constexpr Slot kSlotA{kFirstSlotOffset, 992u * 1024u};             // 0x10010000 .. 0x10107FFF
inline constexpr Slot kSlotB{kSlotA.offset + kSlotA.size, 992u * 1024u};  // 0x10108000 .. 0x101FFFFF
inline constexpr std::array<Slot, 2> kDefaultSlots{kSlotA, kSlotB};
inline constexpr std::size_t kMaxSlots = 4u;

static_assert(kSpareOffset < kFirstSlotOffset);
static_assert(kSlotB.offset + kSlotB.size == 2u * 1024u * 1024u);
static_assert((kSlotA.offset % 4096u) == 0u && (kSlotB.offset % 4096u) == 0u);

}  // namespace rp2040::boot

#endif
