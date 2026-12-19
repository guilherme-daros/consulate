#include <cstdint>

#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/UsbHost.hpp"

extern "C" {
#include "host/hcd.h"
#include "tusb.h"
}

// TinyUSB Host Controller Driver (HCD) C ABI bridge backed by our pure C++23
// rp2040::hal::UsbHostController, rp2040::hal::Nvic, and rp2040::hal::Timer (zero pico-sdk).

namespace {

auto& controller() noexcept {
  static auto instance = rp2040::hal::UsbHostController{};
  return instance;
}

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

[[nodiscard]] xfer_result_t to_tusb_result(rp2040::hal::UsbHostXferResult result) noexcept {
  switch (result) {
    case rp2040::hal::UsbHostXferResult::Success:
      return XFER_RESULT_SUCCESS;
    case rp2040::hal::UsbHostXferResult::Stalled:
      return XFER_RESULT_STALLED;
    case rp2040::hal::UsbHostXferResult::Timeout:
      return XFER_RESULT_TIMEOUT;
    default:
      return XFER_RESULT_FAILED;
  }
}

[[nodiscard]] tusb_speed_t to_tusb_speed(rp2040::hal::UsbHostSpeed speed) noexcept {
  switch (speed) {
    case rp2040::hal::UsbHostSpeed::Low:
      return TUSB_SPEED_LOW;
    case rp2040::hal::UsbHostSpeed::Full:
      return TUSB_SPEED_FULL;
    default:
      return TUSB_SPEED_INVALID;
  }
}

[[nodiscard]] bool need_preamble(std::uint8_t dev_addr) noexcept {
  // Enable USB 1.1 PRE token when talking to a Low-Speed device downstream of a Full-Speed hub.
  return (hcd_port_speed_get(0u) == TUSB_SPEED_FULL) && (tuh_speed_get(dev_addr) == TUSB_SPEED_LOW);
}

struct TinyUsbHostEventSink {
  bool in_isr = true;

  void on_device_attach(rp2040::hal::UsbHostSpeed) noexcept { hcd_event_device_attach(0u, in_isr); }

  void on_device_remove() noexcept { hcd_event_device_remove(0u, in_isr); }

  void on_xfer_complete(std::uint8_t dev_addr, std::uint8_t ep_addr, std::uint32_t xferred_bytes,
                        rp2040::hal::UsbHostXferResult result) noexcept {
    hcd_event_xfer_complete(dev_addr, ep_addr, xferred_bytes, to_tusb_result(result), in_isr);
  }

  void on_resume() noexcept {}
};

void usbctrl_irq_trampoline() { tuh_int_handler(0u, true); }

}  // namespace

extern "C" {

uint32_t tusb_time_millis_api(void) {
  auto timer = rp2040::hal::Timer{};
  return static_cast<uint32_t>(timer.now_us() / 1000u);
}

bool hcd_init(uint8_t rhport, const tusb_rhport_init_t* rh_init) {
  (void)rh_init;
  if (rhport != 0u) {
    return false;
  }

  controller().init(/*enable_vbus_out=*/true);

  auto nvic = rp2040::hal::Nvic{};
  nvic.set_handler<rp2040::hal::Irq::UsbCtrl>(usbctrl_irq_trampoline);
  nvic.set_priority<rp2040::hal::Irq::UsbCtrl>(rp2040::hal::IrqPriority::High);
  return true;
}

bool hcd_deinit(uint8_t rhport) {
  if (rhport != 0u) {
    return false;
  }

  auto nvic = rp2040::hal::Nvic{};
  nvic.disable<rp2040::hal::Irq::UsbCtrl>();
  controller().deinit();
  return true;
}

void hcd_int_handler(uint8_t rhport, bool in_isr) {
  (void)rhport;
  auto sink = TinyUsbHostEventSink{.in_isr = in_isr};
  controller().handle_irq(sink);
}

void hcd_int_enable(uint8_t rhport) {
  (void)rhport;
  auto nvic = rp2040::hal::Nvic{};
  nvic.enable<rp2040::hal::Irq::UsbCtrl>();
}

void hcd_int_disable(uint8_t rhport) {
  (void)rhport;
  auto nvic = rp2040::hal::Nvic{};
  nvic.disable<rp2040::hal::Irq::UsbCtrl>();
}

uint32_t hcd_frame_number(uint8_t rhport) {
  (void)rhport;
  return controller().frame_number();
}

bool hcd_port_connect_status(uint8_t rhport) {
  (void)rhport;
  return controller().port_connected();
}

void hcd_port_reset(uint8_t rhport) {
  (void)rhport;
  controller().port_reset_begin(/*drive_se0=*/false);
}

void hcd_port_reset_end(uint8_t rhport) {
  (void)rhport;
  controller().port_reset_end();
}

tusb_speed_t hcd_port_speed_get(uint8_t rhport) {
  (void)rhport;
  return to_tusb_speed(controller().port_speed());
}

void hcd_device_close(uint8_t rhport, uint8_t dev_addr) {
  (void)rhport;
  controller().close_device(dev_addr);
}

bool hcd_edpt_open(uint8_t rhport, uint8_t daddr, tusb_desc_endpoint_t const* ep_desc) {
  (void)rhport;
  if (ep_desc == nullptr) {
    return false;
  }
  return controller().open_endpoint(daddr, ep_desc->bEndpointAddress, tu_edpt_packet_size(ep_desc),
                                    to_transfer_type(ep_desc->bmAttributes.xfer), ep_desc->bInterval,
                                    need_preamble(daddr));
}

bool hcd_edpt_xfer(uint8_t rhport, uint8_t daddr, uint8_t ep_addr, uint8_t* buffer, uint16_t buflen) {
  (void)rhport;
  return controller().start_transfer(daddr, ep_addr, buffer, buflen, need_preamble(daddr));
}

bool hcd_edpt_abort_xfer(uint8_t rhport, uint8_t dev_addr, uint8_t ep_addr) {
  (void)rhport;
  return controller().abort_transfer(dev_addr, ep_addr);
}

bool hcd_setup_send(uint8_t rhport, uint8_t daddr, uint8_t const setup_packet[8]) {
  (void)rhport;
  if (setup_packet == nullptr) {
    return false;
  }
  std::uint8_t packet[8]{};
  for (auto i = std::size_t{0u}; i < 8u; ++i) {
    packet[i] = setup_packet[i];
  }
  return controller().send_setup(daddr, packet, need_preamble(daddr));
}

bool hcd_edpt_clear_stall(uint8_t rhport, uint8_t dev_addr, uint8_t ep_addr) {
  (void)rhport;
  return controller().clear_stall(dev_addr, ep_addr);
}

}  // extern "C"
