#ifndef CONSULATE_RP2040_USB_ASYNCUSBSERIAL_HPP
#define CONSULATE_RP2040_USB_ASYNCUSBSERIAL_HPP

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "consulate/async/ByteStream.hpp"
#include "rp2040/usb/UsbSerial.hpp"

namespace rp2040::usb {

// UsbSerial's static CDC calls as a consulate::async::ByteStreamBackend.
struct UsbCdcBackend {
  [[nodiscard]] std::optional<std::uint8_t> read_byte() const noexcept { return UsbSerial::read_byte(); }
  [[nodiscard]] std::size_t write(std::span<const std::byte> data) const noexcept { return UsbSerial::write(data); }
  void flush() const noexcept { UsbSerial::flush(); }
  [[nodiscard]] bool connected() const noexcept { return UsbSerial::connected(); }
};

static_assert(consulate::async::ByteStreamBackend<UsbCdcBackend>);

using UsbByteStream = consulate::async::ByteStream<UsbCdcBackend>;

// The one process-wide stream. It is fed by the TinyUSB callbacks defined next to it in AsyncUsbSerial.cpp:
//   tud_event_hook_cb        (ISR)     -> on_event(): something happened, run tud_task()
//   tud_cdc_rx_cb            (tud_task) -> on_readable()
//   tud_cdc_tx_complete_cb   (tud_task) -> on_writable()
//   tud_cdc_line_state_cb, tud_umount_cb, tud_suspend_cb -> on_connection_changed()
// Only firmware that references usb_stream() links those callbacks; other USB demos keep TinyUSB's weak defaults.
// The UsbSerial object must exist (it initializes TinyUSB) and tud_task() must be driven by usb_service_task().
[[nodiscard]] UsbByteStream& usb_stream() noexcept;

// Task that runs TinyUSB's service routine whenever the USB interrupt queued something; it sleeps in between:
//   executor.spawn(rp2040::usb::usb_service_task<Runtime::Task>());
template <typename Task>
Task usb_service_task() {
  auto& stream = usb_stream();
  while (true) {
    co_await stream.events();
    UsbSerial::poll();
  }
}

}  // namespace rp2040::usb

#endif
