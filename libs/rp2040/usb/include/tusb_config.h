#ifndef CONSULATE_RP2040_USB_TUSB_CONFIG_H
#define CONSULATE_RP2040_USB_TUSB_CONFIG_H

#ifdef __cplusplus
extern "C" {
#endif

// Target MCU & bare-metal OSAL (zero pico-sdk dependency).
#define CFG_TUSB_MCU OPT_MCU_RP2040
#define CFG_TUSB_OS OPT_OS_NONE

// Full-Speed USB Device on Root Hub Port 0.
#define CFG_TUSB_RHPORT0_MODE (OPT_MODE_DEVICE | OPT_MODE_FULL_SPEED)

// Endpoint 0 max packet size (64 bytes for USB 2.0 Full Speed).
#define CFG_TUD_ENDPOINT0_SIZE 64

// USB device classes: 1 CDC-ACM virtual serial port.
#define CFG_TUD_CDC 1
#define CFG_TUD_MSC 0
#define CFG_TUD_HID 0
#define CFG_TUD_MIDI 0
#define CFG_TUD_VENDOR 0

// CDC-ACM ring buffer & endpoint sizes.
#define CFG_TUD_CDC_RX_BUFSIZE 256
#define CFG_TUD_CDC_TX_BUFSIZE 256
#define CFG_TUD_CDC_EP_BUFSIZE 64

#ifdef __cplusplus
}
#endif

#endif
