#ifndef CONSULATE_RP2040_HAL_USB_HOST_CONTROL_ENDPOINT_HPP
#define CONSULATE_RP2040_HAL_USB_HOST_CONTROL_ENDPOINT_HPP

#include <array>
#include <cstddef>
#include <cstdint>

#include "rp2040/hal/UsbDevice.hpp"
#include "rp2040/hal/UsbHostEndpoint.hpp"
#include "rp2040/hal/UsbHostErrorDeadline.hpp"
#include "rp2040/hal/UsbHostSie.hpp"
#include "rp2040/hal/UsbHostTypes.hpp"
#include "rp2040/regs/svd/Usb.hpp"

namespace rp2040::hal {

// EP0's max packet size is the device's own (8 until its descriptor says otherwise): a hub and a keyboard on the same
// host need different values for the same EPX.
class UsbHostEp0PacketSizes {
 public:
  void set(std::uint8_t dev_addr, std::uint16_t max_packet_size) noexcept {
    sizes_[dev_addr & 0x7fu] = static_cast<std::uint8_t>(max_packet_size);
  }

  void forget(std::uint8_t dev_addr) noexcept { sizes_[dev_addr & 0x7fu] = 0u; }

  [[nodiscard]] std::uint16_t of(std::uint8_t dev_addr) const noexcept {
    const auto mps = sizes_[dev_addr & 0x7fu];
    return mps != 0u ? std::uint16_t{mps} : std::uint16_t{8u};
  }

 private:
  std::array<std::uint8_t, 128> sizes_{};  // per device address, 0 = not known yet
};

// EPX, the one endpoint that carries the control transfers of every device: its SETUP, DATA and STATUS stages, each
// device's EP0 packet size, and the deadline of an error that may not be its own.
template <typename AtomicOps>
class UsbHostControlEndpoint {
 public:
  using UsbRegs = regs::svd::Usb<AtomicOps>;

  static constexpr std::uint32_t kBuffMask = 0x3u;  // its bits in BUFF_STATUS

  UsbHostControlEndpoint(UsbRegs& usb_regs, UsbHostDpram& dpram, UsbHostSie<AtomicOps>& sie) noexcept
      : usb_(usb_regs), dpram_(dpram), sie_(sie), error_deadline_(usb_regs, sie) {}

  void init() noexcept {
    epx_ = {};
    ep0_mps_ = {};
    error_deadline_.reset();
  }

  void deinit() noexcept {
    dpram_.epx_ctrl = 0u;
    dpram_.epx_buf_ctrl = 0u;
    epx_ = {};
    error_deadline_.reset();
  }

  [[nodiscard]] const UsbHostEndpointState& state() const noexcept { return epx_; }

  bool open(std::uint8_t dev_addr, std::uint8_t ep_addr, std::uint16_t max_packet_size, UsbTransferType type) noexcept {
    if (type != UsbTransferType::Control) {
      return false;
    }
    ep0_mps_.set(dev_addr, max_packet_size);
    if (!epx_.active) {  // opening EP0 of another device must not disturb a control transfer that is in flight
      configure(dev_addr, ep_addr, max_packet_size);
    }
    return true;
  }

  bool send_setup(std::uint8_t dev_addr, const std::uint8_t (&setup_packet)[8], bool need_preamble) noexcept {
    if (epx_.active) {
      return false;
    }

    for (auto i = std::size_t{0u}; i < 8u; ++i) {
      dpram_.setup_packet[i] = setup_packet[i];
    }

    configure(dev_addr, 0x00u, ep0_mps_.of(dev_addr));
    epx_.remaining_len = 8u;
    epx_.xferred_len = 0u;
    epx_.user_buf = nullptr;
    error_deadline_.clear();
    epx_.active = true;
    epx_.sending_setup = true;
    dpram_.epx_buf_ctrl = 0u;

    // Masked, here and in the transfers: these follow what the device sent, and a bad packet must not trap.
    usb_.addr_endp.write(UsbRegs::AddrEndp::Address::value(dev_addr & 0x7fu), UsbRegs::AddrEndp::Endpoint::value(0u));
    sie_.start_transaction(UsbRegs::SieCtrl::SendSetup::shifted_mask, need_preamble);
    return true;
  }

  // Starts a DATA or STATUS stage.
  bool start_transfer(std::uint8_t dev_addr, std::uint8_t ep_addr, std::uint8_t* buffer, std::uint16_t total_len,
                      bool need_preamble) noexcept {
    if (!epx_.configured || epx_.active) {
      return false;
    }

    turn(dev_addr, ep_addr);
    epx_.start_transfer(buffer, total_len);

    usb_.addr_endp.write(UsbRegs::AddrEndp::Address::value(dev_addr & 0x7fu),
                         UsbRegs::AddrEndp::Endpoint::value(detail::usb_ep_num(ep_addr) & 0x0fu));
    sie_.start_transaction(
        epx_.rx ? UsbRegs::SieCtrl::ReceiveData::shifted_mask : UsbRegs::SieCtrl::SendData::shifted_mask,
        need_preamble);
    return true;
  }

  // Returns false if no transfer is active.
  bool abort_transfer() noexcept {
    if (!epx_.active) {
      return false;
    }
    abort_hardware();
    return true;
  }

  bool clear_stall() noexcept {
    if (!epx_.configured) {
      return false;
    }
    (void)abort_transfer();
    epx_.clear_stall(1u);
    return true;
  }

  void close_device(std::uint8_t dev_addr) noexcept {
    if (epx_.active && epx_.dev_addr == dev_addr) {
      abort_hardware();
    }
    ep0_mps_.forget(dev_addr);  // the address may be given to another device
  }

  // The parts of handle_irq() that are EPX's. `completed_this_irq` keeps two of them from ending the same transfer.

  // A STALL on an interrupt endpoint is not reported: EP_STATUS_STALL_NAK exists in device mode only and the host
  // controller does not say which slot was stalled. Such a transfer stays pending (TinyUSB 0.18 has no timeout for
  // it either) until the endpoint is aborted, the device is closed, or it is unplugged.
  template <typename EventSink>
  void handle_stall(EventSink& sink, bool& completed_this_irq) noexcept {
    usb_.sie_status.template clear_flags<typename UsbRegs::SieStatus::StallRec>();
    if (!epx_.active) {
      return;
    }
    usb_.buff_status.clear_flags_mask(kBuffMask);
    usb_.sie_status.template clear_flags<typename UsbRegs::SieStatus::TransComplete>();
    dpram_.epx_buf_ctrl = 0u;
    completed_this_irq = true;
    complete_transfer(sink, UsbHostXferResult::Stalled);
  }

  template <typename EventSink>
  void handle_buff_status(EventSink& sink, std::uint32_t buff_status, bool& completed_this_irq) noexcept {
    const auto epx_bits = buff_status & kBuffMask;
    if (epx_bits == 0u) {
      return;
    }
    usb_.buff_status.clear_flags_mask(epx_bits);
    error_deadline_.clear();  // EPX moved: whatever timed out before was not it

    if (!completed_this_irq && epx_.continue_transfer()) {
      completed_this_irq = true;
      complete_transfer(sink, UsbHostXferResult::Success);
    }
  }

  template <typename EventSink>
  void handle_trans_complete(EventSink& sink, bool& completed_this_irq) noexcept {
    usb_.sie_status.template clear_flags<typename UsbRegs::SieStatus::TransComplete>();
    const auto send_setup_set = sie_.send_setup_is_set();
    if (!completed_this_irq && epx_.active && (epx_.sending_setup || send_setup_set)) {
      const auto dev_addr = epx_.dev_addr;
      error_deadline_.clear();
      epx_.reset_transfer();
      completed_this_irq = true;
      sink.on_xfer_complete(dev_addr, 0x00u, 8u, UsbHostXferResult::Success);
    }
  }

  // The flags are SIE-wide: they do not say which endpoint they belong to (see UsbHostErrorDeadline).
  template <typename EventSink>
  void handle_errors(EventSink& sink, std::uint32_t status, bool slot_active, bool& completed_this_irq) noexcept {
    const auto rx_timeout = (status & UsbRegs::Ints::ErrorRxTimeout::shifted_mask) != 0u;
    const auto data_seq = (status & UsbRegs::Ints::ErrorDataSeq::shifted_mask) != 0u;
    if (rx_timeout) {
      usb_.sie_status.template clear_flags<typename UsbRegs::SieStatus::RxTimeout>();
    }
    if (data_seq) {
      usb_.sie_status.template clear_flags<typename UsbRegs::SieStatus::DataSeqError>();
    }
    const auto has_error = (rx_timeout || data_seq) && !completed_this_irq && epx_.active;
    if (has_failed(status, has_error, slot_active, completed_this_irq)) {
      const auto dev_addr = epx_.dev_addr;
      const auto ep_addr = epx_.ep_addr;
      const auto xferred = epx_.xferred_len;
      abort_hardware();
      completed_this_irq = true;
      sink.on_xfer_complete(dev_addr, ep_addr, xferred,
                            (rx_timeout || !data_seq) ? UsbHostXferResult::Timeout : UsbHostXferResult::Failed);
    }
  }

 private:
  void configure(std::uint8_t dev_addr, std::uint8_t ep_addr, std::uint16_t max_packet_size) noexcept {
    const auto dir = detail::usb_ep_dir(ep_addr);
    epx_.configured = true;
    epx_.active = false;
    epx_.rx = (dir == UsbDirection::In);
    epx_.sending_setup = false;
    epx_.dev_addr = dev_addr;
    epx_.ep_addr = ep_addr;
    epx_.next_pid = 1u;  // EP0 DATA and STATUS stages both start on DATA1.
    epx_.interrupt_num = 0u;
    epx_.transfer_type = UsbTransferType::Control;
    epx_.max_packet_size = max_packet_size;
    epx_.remaining_len = 0u;
    epx_.xferred_len = 0u;
    epx_.user_buf = nullptr;
    epx_.endpoint_control = &dpram_.epx_ctrl;
    epx_.buffer_control = &dpram_.epx_buf_ctrl;
    epx_.hw_data_buf = &dpram_.epx_data[0];

    const auto type_bits = static_cast<std::uint32_t>(UsbTransferType::Control) << usb_bits::kEpCtrlBufferTypeShift;
    dpram_.epx_ctrl = usb_bits::kEpCtrlEnable | usb_bits::kEpCtrlInterruptPerBuf | type_bits |
                      detail::usb_host_dpram_offset(dpram_, epx_.hw_data_buf);
  }

  // Readies EPX for a DATA or STATUS transfer. Control endpoint EP0 flips direction between SETUP (0x00), DATA
  // (0x00/0x80), and STATUS (0x80/0x00). Per USB 2.0 §8.5.3, each direction flip resets the expected data toggle to
  // DATA1.
  void turn(std::uint8_t dev_addr, std::uint8_t ep_addr) noexcept {
    if (ep_addr != epx_.ep_addr || dev_addr != epx_.dev_addr) {
      configure(dev_addr, ep_addr, ep0_mps_.of(dev_addr));
    }
    epx_.sending_setup = false;
    error_deadline_.clear();
  }

  void abort_hardware() noexcept {
    sie_.stop_transaction();
    epx_.abort_buffer_hardware(usb_bits::kBufCtrlSel);
    error_deadline_.clear();
    usb_.buff_status.clear_flags_mask(kBuffMask);
    epx_.reset_transfer();
  }

  template <typename EventSink>
  void complete_transfer(EventSink& sink, UsbHostXferResult result) noexcept {
    error_deadline_.clear();  // EPX is done: nothing waits for its deadline any more
    epx_.complete_transfer(sink, result);
  }

  // Both are always asked: the first may start the deadline that the second looks at.
  [[nodiscard]] bool has_failed(std::uint32_t status, bool has_error, bool slot_active,
                                bool completed_this_irq) noexcept {
    auto failed = has_error && error_deadline_.error_is_epxs(slot_active);
    if (error_deadline_.needs_check(status) && error_deadline_.passed(epx_.active) && !completed_this_irq) {
      failed = true;
    }
    return failed;
  }

  UsbRegs& usb_;
  UsbHostDpram& dpram_;
  UsbHostSie<AtomicOps>& sie_;

  UsbHostEndpoint epx_{};
  UsbHostErrorDeadline<AtomicOps> error_deadline_;
  UsbHostEp0PacketSizes ep0_mps_{};
};

}  // namespace rp2040::hal

#endif
