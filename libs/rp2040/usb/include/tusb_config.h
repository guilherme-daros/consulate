#ifndef CONSULATE_RP2040_USB_TUSB_CONFIG_H
#define CONSULATE_RP2040_USB_TUSB_CONFIG_H

#ifdef __cplusplus
extern "C" {
#endif

// Target MCU & bare-metal OSAL (zero pico-sdk dependency).
#ifndef CFG_TUSB_MCU
#define CFG_TUSB_MCU OPT_MCU_RP2040
#endif

#ifndef CFG_TUSB_OS
#define CFG_TUSB_OS OPT_OS_NONE
#endif

// Full-Speed USB Device on Root Hub Port 0 (override for Host mode in Phase 4).
#ifndef CFG_TUSB_RHPORT0_MODE
#define CFG_TUSB_RHPORT0_MODE (OPT_MODE_DEVICE | OPT_MODE_FULL_SPEED)
#endif

// Endpoint 0 max packet size (64 bytes for USB 2.0 Full Speed).
#ifndef CFG_TUD_ENDPOINT0_SIZE
#define CFG_TUD_ENDPOINT0_SIZE 64
#endif

// USB device classes (defaults preserve legacy rp2040_usb_cdc behavior).
#ifndef CFG_TUD_CDC
#define CFG_TUD_CDC 1
#endif

#ifndef CFG_TUD_MSC
#define CFG_TUD_MSC 0
#endif

#ifndef CFG_TUD_HID
#define CFG_TUD_HID 0
#endif

#ifndef CFG_TUD_MIDI
#define CFG_TUD_MIDI 0
#endif

#ifndef CFG_TUD_VENDOR
#define CFG_TUD_VENDOR 0
#endif

// CDC-ACM ring buffer & endpoint sizes.
#ifndef CFG_TUD_CDC_RX_BUFSIZE
#define CFG_TUD_CDC_RX_BUFSIZE 256
#endif

#ifndef CFG_TUD_CDC_TX_BUFSIZE
#define CFG_TUD_CDC_TX_BUFSIZE 256
#endif

#ifndef CFG_TUD_CDC_EP_BUFSIZE
#define CFG_TUD_CDC_EP_BUFSIZE 64
#endif

// HID endpoint buffer size.
#ifndef CFG_TUD_HID_EP_BUFSIZE
#define CFG_TUD_HID_EP_BUFSIZE 64
#endif

// MSC Bulk-Only Transport staging buffer size (1 sector = 512 bytes).
#ifndef CFG_TUD_MSC_EP_BUFSIZE
#define CFG_TUD_MSC_EP_BUFSIZE 512
#endif

// USB-MIDI ring buffer & endpoint sizes.
#ifndef CFG_TUD_MIDI_RX_BUFSIZE
#define CFG_TUD_MIDI_RX_BUFSIZE 64
#endif

#ifndef CFG_TUD_MIDI_TX_BUFSIZE
#define CFG_TUD_MIDI_TX_BUFSIZE 64
#endif

#ifndef CFG_TUD_MIDI_EP_BUFSIZE
#define CFG_TUD_MIDI_EP_BUFSIZE 64
#endif

// USB Host mode configuration (active when CFG_TUSB_RHPORT0_MODE includes OPT_MODE_HOST).
#if (CFG_TUSB_RHPORT0_MODE & OPT_MODE_HOST)

#ifndef CFG_TUH_ENUMERATION_BUFSIZE
#define CFG_TUH_ENUMERATION_BUFSIZE 256
#endif

#ifndef CFG_TUH_HUB
#define CFG_TUH_HUB 1
#endif

#ifndef CFG_TUH_DEVICE_MAX
#define CFG_TUH_DEVICE_MAX 4
#endif

#ifndef CFG_TUH_HID
#define CFG_TUH_HID 4
#endif

#ifndef CFG_TUH_CDC
#define CFG_TUH_CDC 0
#endif

#ifndef CFG_TUH_MSC
#define CFG_TUH_MSC 0
#endif

#ifndef CFG_TUH_VENDOR
#define CFG_TUH_VENDOR 0
#endif

#ifndef CFG_TUH_HID_EPIN_BUFSIZE
#define CFG_TUH_HID_EPIN_BUFSIZE 64
#endif

#ifndef CFG_TUH_HID_EPOUT_BUFSIZE
#define CFG_TUH_HID_EPOUT_BUFSIZE 64
#endif

#endif  // (CFG_TUSB_RHPORT0_MODE & OPT_MODE_HOST)

#ifdef __cplusplus
}
#endif

#endif
