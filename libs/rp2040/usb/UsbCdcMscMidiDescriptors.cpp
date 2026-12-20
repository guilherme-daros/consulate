#include <cstddef>
#include <cstdint>

#include "rp2040/usb/UsbIds.hpp"

extern "C" {
#include "tusb.h"
}

// Composite USB 2.0 Full-Speed CDC-ACM + Mass Storage (MSC BOT) + USB-MIDI 1.0 descriptors
// for bare-metal RP2040 TinyUSB (VID/PID from rp2040/usb/UsbIds.hpp: development placeholders).
//
// RP2040 Endpoint & DPRAM budget:
//   CDC  : EP1 IN (Int 8B -> 64B), EP2 OUT (Bulk 64B -> 128B), EP2 IN (Bulk 64B -> 128B) = 320 B
//   MSC  : EP3 OUT (Bulk 64B -> 128B), EP3 IN (Bulk 64B -> 128B)                         = 256 B
//   MIDI : EP4 OUT (Bulk 64B -> 128B), EP4 IN (Bulk 64B -> 128B)                         = 256 B
//   Total: 832 B / 3,712 B DPRAM (endpoints 1..4 / 15).

namespace {

inline constexpr std::uint16_t kUsbVid = rp2040::usb::ids::kVendorId;
inline constexpr std::uint16_t kUsbPid = rp2040::usb::ids::kMscMidiProductId;

enum ItfNum : std::uint8_t {
  kItfCdc = 0u,
  kItfCdcData = 1u,
  kItfMsc = 2u,
  kItfMidi = 3u,
  kItfMidiStreaming = 4u,
  kItfTotal = 5u,
};

inline constexpr std::uint8_t kEpCdcNotif = 0x81u;
inline constexpr std::uint8_t kEpCdcOut = 0x02u;
inline constexpr std::uint8_t kEpCdcIn = 0x82u;
inline constexpr std::uint8_t kEpMscOut = 0x03u;
inline constexpr std::uint8_t kEpMscIn = 0x83u;
inline constexpr std::uint8_t kEpMidiOut = 0x04u;
inline constexpr std::uint8_t kEpMidiIn = 0x84u;

inline constexpr std::uint16_t kAssociationLen = 8u;  // one interface association descriptor
inline constexpr std::uint16_t kConfigTotalLen =
    TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN + TUD_MSC_DESC_LEN + kAssociationLen + TUD_MIDI_DESC_LEN;

const tusb_desc_device_t kDeviceDescriptor = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200u,
    .bDeviceClass = TUSB_CLASS_MISC,
    .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = kUsbVid,
    .idProduct = kUsbPid,
    .bcdDevice = 0x0100u,
    .iManufacturer = 0x01u,
    .iProduct = 0x02u,
    .iSerialNumber = 0x03u,
    .bNumConfigurations = 0x01u,
};

const std::uint8_t kConfigDescriptor[] = {
    // Config number, interface count, string index, total length, attribute, power in mA.
    TUD_CONFIG_DESCRIPTOR(1, kItfTotal, 0, kConfigTotalLen, 0x00, 100),

    // CDC-ACM console interface.
    TUD_CDC_DESCRIPTOR(kItfCdc, 4, kEpCdcNotif, 8, kEpCdcOut, kEpCdcIn, 64),

    // Mass Storage Class Bulk-Only Transport interface.
    TUD_MSC_DESCRIPTOR(kItfMsc, 5, kEpMscOut, kEpMscIn, 64),

    // The two MIDI interfaces (Audio Control + MIDI Streaming) form one function: associate them explicitly so a host
    // does not have to guess (TUD_MIDI_DESCRIPTOR does not emit the association itself).
    8,
    TUSB_DESC_INTERFACE_ASSOCIATION,
    kItfMidi,
    2,
    TUSB_CLASS_AUDIO,
    0x00,
    0x00,
    0,

    // USB-MIDI 1.0 Audio Control + MIDI Streaming interfaces.
    TUD_MIDI_DESCRIPTOR(kItfMidi, 6, kEpMidiOut, kEpMidiIn, 64),
};

const char* const kStringDescriptors[] = {
    nullptr,                      // 0: supported language (0x0409 English US)
    "Consulate",                  // 1: Manufacturer
    "Consulate RP2040 MSC+MIDI",  // 2: Product
    "CONSULATE-RP2040-MM01",      // 3: Serial number
    "Consulate CDC-ACM",          // 4: CDC Interface
    "Consulate RAM Disk",         // 5: MSC Interface
    "Consulate USB-MIDI",         // 6: MIDI Interface
};

inline constexpr std::size_t kStringDescCount = sizeof(kStringDescriptors) / sizeof(kStringDescriptors[0]);

std::uint16_t g_desc_str[32]{};

}  // namespace

extern "C" {

uint8_t const* tud_descriptor_device_cb(void) { return reinterpret_cast<uint8_t const*>(&kDeviceDescriptor); }

uint8_t const* tud_descriptor_configuration_cb(uint8_t index) {
  (void)index;
  return kConfigDescriptor;
}

uint16_t const* tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
  (void)langid;

  auto chr_count = std::size_t{0u};
  if (index == 0u) {
    g_desc_str[1] = 0x0409u;  // English (US)
    chr_count = 1u;
  } else {
    if (index >= kStringDescCount) {
      return nullptr;
    }
    const auto* str = kStringDescriptors[index];
    if (str == nullptr) {
      return nullptr;
    }
    constexpr auto kMaxChars = (sizeof(g_desc_str) / sizeof(g_desc_str[0])) - 1u;
    while (chr_count < kMaxChars && str[chr_count] != '\0') {
      g_desc_str[1u + chr_count] = static_cast<std::uint16_t>(static_cast<std::uint8_t>(str[chr_count]));
      ++chr_count;
    }
  }

  g_desc_str[0] = static_cast<std::uint16_t>((static_cast<std::uint16_t>(TUSB_DESC_STRING) << 8u) |
                                             static_cast<std::uint16_t>(2u * chr_count + 2u));
  return g_desc_str;
}

}  // extern "C"
