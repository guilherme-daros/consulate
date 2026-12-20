#include <cstddef>
#include <cstdint>

#include "rp2040/usb/UsbIds.hpp"

extern "C" {
#include "tusb.h"
}

// Standard USB 2.0 Full-Speed CDC-ACM descriptors for bare-metal RP2040 TinyUSB.
// Host OS drivers (Linux cdc_acm, Windows usbser.sys via IAD) bind by class, and scripts/attach-serial recognizes the
// device by its Consulate VID/PID (rp2040/usb/UsbIds.hpp: placeholders, replace them in a product).
//
// Built twice from this one file: rp2040_usb_cdc (cafe:1001) and rp2040_usb_cdc_bootloader (cafe:1011, compiled with
// CONSULATE_USB_BOOTLOADER) so a host can tell the bootloader from an application by its USB ID alone.

namespace {

inline constexpr std::uint16_t kUsbVid = rp2040::usb::ids::kVendorId;
#ifdef CONSULATE_USB_BOOTLOADER
inline constexpr std::uint16_t kUsbPid = rp2040::usb::ids::kBootloaderProductId;
inline constexpr const char* kProductName = "Consulate RP2040 Bootloader";
#else
inline constexpr std::uint16_t kUsbPid = rp2040::usb::ids::kSerialProductId;
inline constexpr const char* kProductName = "Consulate RP2040 Serial";
#endif

enum ItfNum : std::uint8_t {
  kItfCdc = 0u,
  kItfCdcData = 1u,
  kItfTotal = 2u,
};

inline constexpr std::uint8_t kEpCdcNotif = 0x81u;
inline constexpr std::uint8_t kEpCdcOut = 0x02u;
inline constexpr std::uint8_t kEpCdcIn = 0x82u;

inline constexpr std::uint16_t kConfigTotalLen = TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN;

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

    // Interface number, string index, EP notification address and size, EP data OUT & IN address and size.
    TUD_CDC_DESCRIPTOR(kItfCdc, 4, kEpCdcNotif, 8, kEpCdcOut, kEpCdcIn, 64),
};

const char* const kStringDescriptors[] = {
    nullptr,                  // 0: supported language (0x0409 English US)
    "Consulate",              // 1: Manufacturer
    kProductName,             // 2: Product
    "CONSULATE-RP2040-0001",  // 3: Serial number
    "Consulate CDC-ACM",      // 4: CDC Interface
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

  std::size_t chr_count = 0u;
  if (index == 0u) {
    g_desc_str[1] = 0x0409u;  // English (US)
    chr_count = 1u;
  } else {
    if (index >= kStringDescCount) {
      return nullptr;
    }
    const char* str = kStringDescriptors[index];
    if (str == nullptr) {
      return nullptr;
    }
    constexpr std::size_t kMaxChars = (sizeof(g_desc_str) / sizeof(g_desc_str[0])) - 1u;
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
