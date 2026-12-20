#ifndef CONSULATE_RP2040_USB_USB_IDS_HPP
#define CONSULATE_RP2040_USB_USB_IDS_HPP

#include <cstdint>

// USB identity of the Consulate demo firmware.
//
// DEVELOPMENT PLACEHOLDERS. 0xCAFE is not an ID we own; it is widely used as a placeholder (TinyUSB's examples use it
// too), so these IDs identify the demos on a developer's desk and nothing more. A product built on this framework must
// use its own vendor and product IDs: replace kVendorId and the product IDs below (see docs/usb-ids.md).
//
// The product ID is a class bitmask under kProductBase, so the number says what the device is:
//   CDC 0x01, MSC 0x02, HID 0x04, MIDI 0x08, and 0x10 for the UART bootloader (TinyUSB uses 0x10 for its vendor class;
//   a vendor-class product here would take 0x20).
// scripts/internal/wsl_usb.py keeps the same table (tests/scripts/test_attach_serial.py checks they agree).

namespace rp2040::usb::ids {

inline constexpr std::uint16_t kVendorId = 0xCAFEu;
inline constexpr std::uint16_t kProductBase = 0x1000u;

inline constexpr std::uint16_t kClassCdc = 0x01u;
inline constexpr std::uint16_t kClassMsc = 0x02u;
inline constexpr std::uint16_t kClassHid = 0x04u;
inline constexpr std::uint16_t kClassMidi = 0x08u;
inline constexpr std::uint16_t kRoleBootloader = 0x10u;

[[nodiscard]] constexpr auto product_id(std::uint16_t bits) noexcept -> std::uint16_t {
  return static_cast<std::uint16_t>(kProductBase | bits);
}

inline constexpr std::uint16_t kSerialProductId = product_id(kClassCdc);                            // cafe:1001
inline constexpr std::uint16_t kBootloaderProductId = product_id(kClassCdc | kRoleBootloader);      // cafe:1011
inline constexpr std::uint16_t kHidProductId = product_id(kClassCdc | kClassHid);                   // cafe:1005
inline constexpr std::uint16_t kMscMidiProductId = product_id(kClassCdc | kClassMsc | kClassMidi);  // cafe:100b

static_assert(kSerialProductId == 0x1001u && kBootloaderProductId == 0x1011u && kHidProductId == 0x1005u &&
                  kMscMidiProductId == 0x100Bu,
              "keep in step with CONSULATE_PRODUCTS in scripts/internal/wsl_usb.py and docs/usb-ids.md");

}  // namespace rp2040::usb::ids

#endif  // CONSULATE_RP2040_USB_USB_IDS_HPP
