#include <cstdint>

#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/UsbDevice.hpp"

extern "C" {
#include "device/dcd.h"
#include "tusb.h"
}

// TinyUSB Device Controller Driver (DCD) C ABI bridge backed by our pure C++23
// rp2040::hal::UsbDeviceController and rp2040::hal::Nvic (zero pico-sdk).

namespace {

rp2040::hal::UsbDeviceController<>& controller() noexcept {
  static rp2040::hal::UsbDeviceController<> instance;
  return instance;
}

struct TinyUsbEventSink {
  void on_bus_reset() noexcept { dcd_event_bus_reset(0u, TUSB_SPEED_FULL, true); }

  void on_setup_received(const std::uint8_t (&setup)[8]) noexcept { dcd_event_setup_received(0u, setup, true); }

  void on_xfer_complete(std::uint8_t ep_addr, std::uint32_t xferred_bytes) noexcept {
    dcd_event_xfer_complete(0u, ep_addr, xferred_bytes, XFER_RESULT_SUCCESS, true);
  }

  void on_sof(std::uint32_t frame_count) noexcept { dcd_event_sof(0u, frame_count, true); }

  void on_suspend() noexcept { dcd_event_bus_signal(0u, DCD_EVENT_SUSPEND, true); }

  void on_resume() noexcept { dcd_event_bus_signal(0u, DCD_EVENT_RESUME, true); }
};

void usbctrl_irq_trampoline() { tud_int_handler(0u); }

[[nodiscard]] rp2040::hal::UsbTransferType to_transfer_type(std::uint8_t bm_xfer) noexcept {
  switch (bm_xfer) {
    case TUSB_XFER_CONTROL:
      return rp2040::hal::UsbTransferType::Control;
    case TUSB_XFER_ISOCHRONOUS:
      return rp2040::hal::UsbTransferType::Isochronous;
    case TUSB_XFER_BULK:
      return rp2040::hal::UsbTransferType::Bulk;
    default:
      return rp2040::hal::UsbTransferType::Interrupt;
  }
}

}  // namespace

extern "C" {

bool dcd_init(uint8_t rhport, const tusb_rhport_init_t* rh_init) {
  (void)rh_init;
  if (rhport != 0u) {
    return false;
  }

  controller().init();

  rp2040::hal::Nvic<> nvic;
  nvic.set_handler<rp2040::hal::Irq::UsbCtrl>(usbctrl_irq_trampoline);
  nvic.set_priority<rp2040::hal::Irq::UsbCtrl>(rp2040::hal::IrqPriority::High);
  return true;
}

bool dcd_deinit(uint8_t rhport) {
  if (rhport != 0u) {
    return false;
  }
  rp2040::hal::Nvic<> nvic;
  nvic.disable<rp2040::hal::Irq::UsbCtrl>();
  controller().deinit();
  return true;
}

void dcd_int_handler(uint8_t rhport) {
  (void)rhport;
  TinyUsbEventSink sink;
  controller().handle_irq(sink);
}

void dcd_int_enable(uint8_t rhport) {
  (void)rhport;
  rp2040::hal::Nvic<> nvic;
  nvic.enable<rp2040::hal::Irq::UsbCtrl>();
}

void dcd_int_disable(uint8_t rhport) {
  (void)rhport;
  rp2040::hal::Nvic<> nvic;
  nvic.disable<rp2040::hal::Irq::UsbCtrl>();
}

void dcd_set_address(uint8_t rhport, uint8_t dev_addr) {
  (void)rhport;
  (void)dev_addr;
  controller().set_address();
}

void dcd_remote_wakeup(uint8_t rhport) {
  (void)rhport;
  controller().remote_wakeup();
}

void dcd_connect(uint8_t rhport) {
  (void)rhport;
  controller().connect();
}

void dcd_disconnect(uint8_t rhport) {
  (void)rhport;
  controller().disconnect();
}

void dcd_sof_enable(uint8_t rhport, bool en) {
  (void)rhport;
  controller().set_sof_enabled(en);
}

void dcd_edpt0_status_complete(uint8_t rhport, tusb_control_request_t const* request) {
  (void)rhport;
  if (request->bmRequestType_bit.recipient == TUSB_REQ_RCPT_DEVICE &&
      request->bmRequestType_bit.type == TUSB_REQ_TYPE_STANDARD && request->bRequest == TUSB_REQ_SET_ADDRESS) {
    controller().apply_device_address(static_cast<std::uint8_t>(request->wValue));
  }
}

bool dcd_edpt_open(uint8_t rhport, tusb_desc_endpoint_t const* desc_edpt) {
  (void)rhport;
  if (desc_edpt->bmAttributes.xfer == TUSB_XFER_ISOCHRONOUS) {
    return false;
  }
  return controller().open_endpoint(desc_edpt->bEndpointAddress, tu_edpt_packet_size(desc_edpt),
                                    to_transfer_type(desc_edpt->bmAttributes.xfer));
}

bool dcd_edpt_iso_alloc(uint8_t rhport, uint8_t ep_addr, uint16_t largest_packet_size) {
  (void)rhport;
  return controller().alloc_iso_endpoint(ep_addr, largest_packet_size);
}

bool dcd_edpt_iso_activate(uint8_t rhport, tusb_desc_endpoint_t const* desc_ep) {
  (void)rhport;
  return controller().activate_iso_endpoint(desc_ep->bEndpointAddress, tu_edpt_packet_size(desc_ep));
}

void dcd_edpt_close_all(uint8_t rhport) {
  (void)rhport;
  controller().close_all_non_control_endpoints();
}

bool dcd_edpt_xfer(uint8_t rhport, uint8_t ep_addr, uint8_t* buffer, uint16_t total_bytes) {
  (void)rhport;
  return controller().start_transfer(ep_addr, buffer, total_bytes);
}

void dcd_edpt_stall(uint8_t rhport, uint8_t ep_addr) {
  (void)rhport;
  controller().stall_endpoint(ep_addr);
}

void dcd_edpt_clear_stall(uint8_t rhport, uint8_t ep_addr) {
  (void)rhport;
  controller().clear_stall(ep_addr);
}

}  // extern "C"
