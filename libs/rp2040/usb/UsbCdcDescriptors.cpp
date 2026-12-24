#include <cstdint>

#include "UsbDescriptorCommon.hpp"

// Standard USB 2.0 Full-Speed CDC-ACM descriptors for bare-metal RP2040 TinyUSB.
// Host OS drivers (Linux cdc_acm, Windows usbser.sys via IAD) bind by class, and scripts/attach-serial recognizes the
// device by its Consulate VID/PID (rp2040/usb/UsbIds.hpp: placeholders, replace them in a product).
//
// Built twice from this one file: rp2040_usb_cdc (cafe:1001) and rp2040_usb_cdc_bootloader (cafe:1011, compiled with
// CONSULATE_USB_BOOTLOADER) so a host can tell the bootloader from an application by its USB ID alone.

namespace {

namespace ids = rp2040::usb::ids;
namespace common = rp2040::usb::descriptors;

#ifdef CONSULATE_USB_BOOTLOADER
inline constexpr std::uint16_t kUsbPid = ids::kBootloaderProductId;
inline constexpr const char* kProductName = "Consulate RP2040 Bootloader";
#else
inline constexpr std::uint16_t kUsbPid = ids::kSerialProductId;
inline constexpr const char* kProductName = "Consulate RP2040 Serial";
#endif

inline constexpr std::uint16_t kConfigTotalLen = TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN;

const tusb_desc_device_t kDeviceDescriptor = common::device_descriptor(kUsbPid);

const std::uint8_t kConfigDescriptor[] = {
    CONSULATE_USB_CONFIG_DESCRIPTOR(common::kItfAfterCdc, kConfigTotalLen),

    // CDC-ACM console interface.
    CONSULATE_USB_CDC_DESCRIPTOR,
};
static_assert(sizeof(kConfigDescriptor) == kConfigTotalLen, "wTotalLength must match the descriptor");

const char* const kStringDescriptors[] = {
    nullptr,                         // 0: supported language (0x0409 English US)
    common::kManufacturerName,       // 1: Manufacturer
    kProductName,                    // 2: Product
    common::g_serial_number.data(),  // 3: Serial number
    common::kCdcInterfaceName,       // 4: CDC Interface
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
