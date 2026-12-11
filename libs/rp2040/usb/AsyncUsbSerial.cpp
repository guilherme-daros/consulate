#include "rp2040/usb/AsyncUsbSerial.hpp"

#include <cstdint>

#include "tusb.h"

namespace {

rp2040::usb::UsbCdcBackend g_backend;
rp2040::usb::UsbByteStream g_stream{g_backend};

}  // namespace

namespace rp2040::usb {

UsbByteStream& usb_stream() noexcept { return g_stream; }

}  // namespace rp2040::usb

// TinyUSB weak callbacks. TinyUSB calls them from the USB interrupt (event hook) or from inside tud_task() (the rest);
// ByteStream is built for exactly that split.
extern "C" {

void tud_event_hook_cb(std::uint8_t /*rhport*/, std::uint32_t /*eventid*/, bool /*in_isr*/) { g_stream.on_event(); }

void tud_cdc_rx_cb(std::uint8_t /*itf*/) { g_stream.on_readable(); }

// Called after every completed IN transfer, before TinyUSB flushes again: the moment to refill the TX FIFO.
void tud_cdc_tx_complete_cb(std::uint8_t /*itf*/) { g_stream.on_writable(); }

void tud_cdc_line_state_cb(std::uint8_t /*itf*/, bool /*dtr*/, bool /*rts*/) { g_stream.on_connection_changed(); }

// Cable pulled or bus reset: the terminal is gone even though no line-state request arrives.
void tud_umount_cb() { g_stream.on_connection_changed(); }

void tud_suspend_cb(bool /*remote_wakeup_en*/) { g_stream.on_connection_changed(); }

}  // extern "C"
