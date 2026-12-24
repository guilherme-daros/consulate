#include <cstdint>

#include "UsbDescriptorCommon.hpp"
#include "rp2040/usb/HidProtocol.hpp"

// Composite USB 2.0 Full-Speed CDC-ACM + HID (Keyboard + Mouse + Consumer Control) descriptors
// for bare-metal RP2040 TinyUSB (VID/PID from rp2040/usb/UsbIds.hpp: development placeholders).

namespace {

namespace ids = rp2040::usb::ids;
namespace common = rp2040::usb::descriptors;

inline constexpr std::uint16_t kUsbPid = ids::kHidProductId;

enum ItfNum : std::uint8_t {
  kItfHid = common::kItfAfterCdc,
  kItfTotal = 3u,
};

inline constexpr std::uint8_t kEpHidIn = 0x83u;

const std::uint8_t kHidReportDescriptor[] = {
    TUD_HID_REPORT_DESC_KEYBOARD(HID_REPORT_ID(static_cast<std::uint8_t>(rp2040::usb::HidReportId::Keyboard))),
    TUD_HID_REPORT_DESC_MOUSE(HID_REPORT_ID(static_cast<std::uint8_t>(rp2040::usb::HidReportId::Mouse))),
    TUD_HID_REPORT_DESC_CONSUMER(HID_REPORT_ID(static_cast<std::uint8_t>(rp2040::usb::HidReportId::Consumer))),
};

inline constexpr std::uint16_t kConfigTotalLen = TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN + TUD_HID_DESC_LEN;

const tusb_desc_device_t kDeviceDescriptor = common::device_descriptor(kUsbPid);

const std::uint8_t kConfigDescriptor[] = {
    CONSULATE_USB_CONFIG_DESCRIPTOR(kItfTotal, kConfigTotalLen),

    // CDC-ACM console interface.
    CONSULATE_USB_CDC_DESCRIPTOR,

    // HID Keyboard + Mouse + Consumer Control interface (5 ms polling interval).
    TUD_HID_DESCRIPTOR(kItfHid, 5, HID_ITF_PROTOCOL_NONE, sizeof(kHidReportDescriptor), kEpHidIn,
                       CFG_TUD_HID_EP_BUFSIZE, 5),
};
static_assert(sizeof(kConfigDescriptor) == kConfigTotalLen, "wTotalLength must match the descriptor");

const char* const kStringDescriptors[] = {
    nullptr,                         // 0: supported language (0x0409 English US)
    common::kManufacturerName,       // 1: Manufacturer
    "Consulate RP2040 HID",          // 2: Product
    common::g_serial_number.data(),  // 3: Serial number
    common::kCdcInterfaceName,       // 4: CDC Interface
    "Consulate HID Keyboard",        // 5: HID Interface
};

std::uint16_t g_desc_str[32]{};

}  // namespace

extern "C" {

uint8_t const* tud_descriptor_device_cb(void) { return reinterpret_cast<uint8_t const*>(&kDeviceDescriptor); }

uint8_t const* tud_descriptor_configuration_cb(uint8_t index) {
  (void)index;
  return kConfigDescriptor;
}

uint8_t const* tud_hid_descriptor_report_cb(uint8_t instance) {
  (void)instance;
  return kHidReportDescriptor;
}

uint16_t const* tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
  (void)langid;
  return common::string_descriptor(kStringDescriptors, index, g_desc_str);
}

}  // extern "C"
