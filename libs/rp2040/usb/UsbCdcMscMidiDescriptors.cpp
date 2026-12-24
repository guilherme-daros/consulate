#include <cstdint>

#include "UsbDescriptorCommon.hpp"

// Composite USB 2.0 Full-Speed CDC-ACM + Mass Storage (MSC BOT) + USB-MIDI 1.0 descriptors
// for bare-metal RP2040 TinyUSB (VID/PID from rp2040/usb/UsbIds.hpp: development placeholders).
//
// RP2040 Endpoint & DPRAM budget:
//   CDC  : EP1 IN (Int 8B -> 64B), EP2 OUT (Bulk 64B -> 128B), EP2 IN (Bulk 64B -> 128B) = 320 B
//   MSC  : EP3 OUT (Bulk 64B -> 128B), EP3 IN (Bulk 64B -> 128B)                         = 256 B
//   MIDI : EP4 OUT (Bulk 64B -> 128B), EP4 IN (Bulk 64B -> 128B)                         = 256 B
//   Total: 832 B / 3,712 B DPRAM (endpoints 1..4 / 15).

namespace {

namespace ids = rp2040::usb::ids;
namespace common = rp2040::usb::descriptors;

inline constexpr std::uint16_t kUsbPid = ids::kMscMidiProductId;

enum ItfNum : std::uint8_t {
  kItfMsc = common::kItfAfterCdc,
  kItfMidi = 3u,
  kItfMidiStreaming = 4u,
  kItfTotal = 5u,
};

inline constexpr std::uint8_t kEpMscOut = 0x03u;
inline constexpr std::uint8_t kEpMscIn = 0x83u;
inline constexpr std::uint8_t kEpMidiOut = 0x04u;
inline constexpr std::uint8_t kEpMidiIn = 0x84u;

inline constexpr std::uint16_t kAssociationLen = 8u;  // one interface association descriptor
inline constexpr std::uint16_t kConfigTotalLen =
    TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN + TUD_MSC_DESC_LEN + kAssociationLen + TUD_MIDI_DESC_LEN;

const tusb_desc_device_t kDeviceDescriptor = common::device_descriptor(kUsbPid);

const std::uint8_t kConfigDescriptor[] = {
    CONSULATE_USB_CONFIG_DESCRIPTOR(kItfTotal, kConfigTotalLen),

    // CDC-ACM console interface.
    CONSULATE_USB_CDC_DESCRIPTOR,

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
static_assert(sizeof(kConfigDescriptor) == kConfigTotalLen, "wTotalLength must match the descriptor");

const char* const kStringDescriptors[] = {
    nullptr,                         // 0: supported language (0x0409 English US)
    common::kManufacturerName,       // 1: Manufacturer
    "Consulate RP2040 MSC+MIDI",     // 2: Product
    common::g_serial_number.data(),  // 3: Serial number
    common::kCdcInterfaceName,       // 4: CDC Interface
    "Consulate RAM Disk",            // 5: MSC Interface
    "Consulate USB-MIDI",            // 6: MIDI Interface
};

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
  return common::string_descriptor(kStringDescriptors, index, g_desc_str);
}

}  // extern "C"
