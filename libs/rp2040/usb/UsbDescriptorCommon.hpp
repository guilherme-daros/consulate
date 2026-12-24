#ifndef CONSULATE_RP2040_USB_DESCRIPTOR_COMMON_HPP
#define CONSULATE_RP2040_USB_DESCRIPTOR_COMMON_HPP

#include <cstddef>
#include <cstdint>
#include <span>

#include "rp2040/hal/Flash.hpp"
#include "rp2040/usb/SerialNumber.hpp"
#include "rp2040/usb/UsbIds.hpp"

extern "C" {
#include "tusb.h"
}

// What every Consulate device composition shares. Internal to libs/rp2040/usb: each Usb*Descriptors.cpp includes it and
// states only what is specific to its composition (interfaces, endpoints, strings, product ID).
//
// Every composition starts with the CDC-ACM console: interfaces 0 and 1, endpoints 0x81, 0x02 and 0x82, interface name
// in string 4. Its own interfaces and strings follow.

// Initialiser lists, for use inside a configuration descriptor array (TinyUSB's descriptors are macros).
// Config number, interface count, string index, total length, attribute, power in mA.
#define CONSULATE_USB_CONFIG_DESCRIPTOR(itf_total, total_len) \
  TUD_CONFIG_DESCRIPTOR(1, itf_total, 0, total_len, 0x00, 100)
// Interface number, string index, EP notification address and size, EP data OUT & IN address and size.
#define CONSULATE_USB_CDC_DESCRIPTOR                                                                \
  TUD_CDC_DESCRIPTOR(rp2040::usb::descriptors::kItfCdc, rp2040::usb::descriptors::kStrCdc,          \
                     rp2040::usb::descriptors::kEpCdcNotif, 8, rp2040::usb::descriptors::kEpCdcOut, \
                     rp2040::usb::descriptors::kEpCdcIn, 64)

namespace rp2040::usb::descriptors {

inline constexpr std::uint8_t kItfCdc = 0u;
inline constexpr std::uint8_t kItfCdcData = 1u;
inline constexpr std::uint8_t kItfAfterCdc = kItfCdcData + 1u;  // first interface number free for a composition

inline constexpr std::uint8_t kEpCdcNotif = 0x81u;
inline constexpr std::uint8_t kEpCdcOut = 0x02u;
inline constexpr std::uint8_t kEpCdcIn = 0x82u;

inline constexpr std::uint8_t kStrCdc = 4u;
inline constexpr const char* kManufacturerName = "Consulate";
inline constexpr const char* kCdcInterfaceName = "Consulate CDC-ACM";

// The flash chip's unique ID; all zeroes if the boot ROM routines cannot be found. A flash chip without command 0x4B
// still counts as read and gives a meaningless value.
[[nodiscard]] inline auto read_serial_number() noexcept -> SerialNumber {
  const auto id = rp2040::hal::Flash{}.read_unique_id().value_or(rp2040::hal::FlashUniqueId{});
  return format_serial_number(id);
}

// Every composition's serial number, so a host can tell boards apart. Read by a global constructor, before main():
// reading the ID stops XIP, which is only safe while core 1 is not yet running from flash.
inline const SerialNumber g_serial_number = read_serial_number();

// A composite device (interface association descriptors) with one configuration; strings 1, 2 and 3 are the
// manufacturer, product and serial number.
[[nodiscard]] constexpr auto device_descriptor(std::uint16_t product_id) noexcept -> tusb_desc_device_t {
  return {
      .bLength = sizeof(tusb_desc_device_t),
      .bDescriptorType = TUSB_DESC_DEVICE,
      .bcdUSB = 0x0200u,
      .bDeviceClass = TUSB_CLASS_MISC,
      .bDeviceSubClass = MISC_SUBCLASS_COMMON,
      .bDeviceProtocol = MISC_PROTOCOL_IAD,
      .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
      .idVendor = ids::kVendorId,
      .idProduct = product_id,
      .bcdDevice = 0x0100u,
      .iManufacturer = 0x01u,
      .iProduct = 0x02u,
      .iSerialNumber = 0x03u,
      .bNumConfigurations = 0x01u,
  };
}

// Writes string `index` of `strings` into `buffer` as a USB string descriptor (truncated to fit) and returns it, or
// nullptr if there is no such string. Index 0 is the language list: English (US). `buffer` must stay valid until the
// transfer is done, so callers pass static storage. It holds a header word and up to 126 characters (the descriptor's
// length is one byte).
template <std::size_t N>
[[nodiscard]] auto string_descriptor(std::span<const char* const> strings, std::uint8_t index,
                                     std::uint16_t (&buffer)[N]) noexcept -> const std::uint16_t* {
  static_assert(N >= 2u && N <= 127u, "a string descriptor buffer holds 2 to 127 words");
  auto chr_count = std::size_t{0u};
  if (index == 0u) {
    buffer[1] = 0x0409u;
    chr_count = 1u;
  } else {
    if (index >= strings.size()) {
      return nullptr;
    }
    const auto* str = strings[index];
    if (str == nullptr) {
      return nullptr;
    }
    constexpr auto max_chars = N - 1u;
    while (chr_count < max_chars && str[chr_count] != '\0') {
      buffer[1u + chr_count] = static_cast<std::uint16_t>(static_cast<std::uint8_t>(str[chr_count]));
      ++chr_count;
    }
  }

  buffer[0] = static_cast<std::uint16_t>((static_cast<std::uint16_t>(TUSB_DESC_STRING) << 8u) |
                                         static_cast<std::uint16_t>(2u * chr_count + 2u));
  return buffer;
}

}  // namespace rp2040::usb::descriptors

#endif  // CONSULATE_RP2040_USB_DESCRIPTOR_COMMON_HPP
