#ifndef CONSULATE_RP2040_HAL_USB_HOST_ENDPOINT_HPP
#define CONSULATE_RP2040_HAL_USB_HOST_ENDPOINT_HPP

#include <cstddef>
#include <cstdint>

#include "rp2040/hal/UsbDevice.hpp"
#include "rp2040/hal/UsbHostTypes.hpp"

namespace rp2040::hal {

struct UsbHostEndpointState {
  bool configured = false;
  bool active = false;
  bool rx = false;             // true for Host IN (device -> host), false for Host OUT (host -> device)
  bool sending_setup = false;  // true while an 8-byte SETUP packet is in flight on EPX
  std::uint8_t dev_addr = 0u;
  std::uint8_t ep_addr = 0u;
  std::uint8_t next_pid = 0u;
  std::uint8_t interrupt_num = 0u;  // 0..14 for hardware interrupt/async slots
  UsbTransferType transfer_type = UsbTransferType::Control;
  std::uint16_t max_packet_size = 0u;
  std::uint16_t remaining_len = 0u;
  std::uint16_t xferred_len = 0u;
  volatile std::uint32_t* endpoint_control = nullptr;
  volatile std::uint32_t* buffer_control = nullptr;
  std::uint8_t* hw_data_buf = nullptr;
  std::uint8_t* user_buf = nullptr;
};

// An endpoint with the transfer that runs on it: cuts the transfer into packets and moves them through the endpoint's
// DPRAM buffers and buffer control word. The same for EPX and for the interrupt slots.
struct UsbHostEndpoint : UsbHostEndpointState {
  // Hands the first packet(s) to the hardware.
  void start_transfer(std::uint8_t* buffer, std::uint16_t total_len) noexcept {
    remaining_len = total_len;
    xferred_len = 0u;
    active = true;
    user_buf = buffer;
    start_next_buffer();
  }

  // Takes what the finished buffer(s) moved and starts the next. True when the transfer is complete.
  bool continue_transfer() noexcept {
    if (!active) {
      return false;
    }

    const auto buf0_bytes = sync_buffer(0u);
    if (endpoint_control != nullptr && ((*endpoint_control & usb_bits::kEpCtrlDoubleBuffered) != 0u)) {
      if (buf0_bytes == max_packet_size) {
        (void)sync_buffer(1u);
      }
    }

    if (remaining_len == 0u) {
      return true;
    }

    start_next_buffer();
    return false;
  }

  void reset_transfer() noexcept {
    active = false;
    sending_setup = false;
    remaining_len = 0u;
    xferred_len = 0u;
    user_buf = nullptr;
  }

  // Ends the transfer and reports it.
  template <typename EventSink>
  void complete_transfer(EventSink& sink, UsbHostXferResult result) noexcept {
    const auto xferred = xferred_len;
    reset_transfer();
    sink.on_xfer_complete(dev_addr, ep_addr, xferred, result);
  }

  [[nodiscard]] bool is_buffer_armed() const noexcept {
    if (buffer_control == nullptr) {
      return false;
    }
    return (*buffer_control & (usb_bits::kBufCtrlAvail | (usb_bits::kBufCtrlAvail << 16u))) != 0u;
  }

  // Takes a buffer away from the hardware. EP_ABORT / EP_ABORT_DONE are device-mode only (the SVD says so), so in host
  // mode there is nothing to wait for and nothing that could spin forever: EPX is stopped with SIE_CTRL.STOP_TRANS
  // first, an interrupt slot is disabled in INT_EP_CTRL first (both done by the callers), and then the buffer control
  // word is rewritten without AVAILABLE.
  void abort_buffer_hardware(std::uint32_t post_abort_buf_ctrl) noexcept {
    if (buffer_control == nullptr) {
      return;
    }
    *buffer_control = post_abort_buf_ctrl;
  }

  // Clears the stall bit and makes `pid` the next data toggle (0 = DATA0, 1 = DATA1).
  void clear_stall(std::uint8_t pid) noexcept {
    next_pid = pid;
    if (buffer_control != nullptr) {
      const auto current = *buffer_control;
      constexpr auto kClearMask =
          usb_bits::kBufCtrlStall | usb_bits::kBufCtrlData1Pid | (usb_bits::kBufCtrlData1Pid << 16u);
      *buffer_control = (current & ~kClearMask) | usb_bits::kBufCtrlSel;
    }
  }

 private:
  void write_buf_ctrl(std::uint32_t value) noexcept {
    if ((value & (usb_bits::kBufCtrlAvail | (usb_bits::kBufCtrlAvail << 16u))) != 0u) {
      *buffer_control = value & ~(usb_bits::kBufCtrlAvail | (usb_bits::kBufCtrlAvail << 16u));
      detail::usb_buf_ctrl_delay();
    }
    *buffer_control = value;
  }

  std::uint32_t prepare_buffer(std::uint8_t buf_id) noexcept {
    const auto buf_len = (remaining_len < max_packet_size) ? remaining_len : max_packet_size;
    remaining_len = static_cast<std::uint16_t>(remaining_len - buf_len);

    auto buf_ctrl = static_cast<std::uint32_t>(buf_len) | usb_bits::kBufCtrlAvail;
    if (next_pid != 0u) {
      buf_ctrl |= usb_bits::kBufCtrlData1Pid;
    }
    next_pid ^= 1u;

    if (!rx) {
      if (buf_len > 0u && user_buf != nullptr) {
        detail::usb_byte_copy(hw_data_buf + static_cast<std::size_t>(buf_id) * 64u, user_buf, buf_len);
        user_buf += buf_len;
      }
      buf_ctrl |= usb_bits::kBufCtrlFull;
    }

    if (remaining_len == 0u) {
      buf_ctrl |= usb_bits::kBufCtrlLast;
    }

    if (buf_id != 0u) {
      buf_ctrl <<= 16u;
    }
    return buf_ctrl;
  }

  void start_next_buffer() noexcept {
    auto buf_ctrl = prepare_buffer(0u) | usb_bits::kBufCtrlSel;

    // Double-buffer only EPX Host OUT transfers; keep Host IN single-buffered so short packets
    // never leave buffer 1 stranded, and keep interrupt slots single-buffered per RP2040 hardware.
    // Control is EPX: it carries nothing else, and no slot is opened for it.
    const auto allow_double_buf = transfer_type == UsbTransferType::Control && !rx;

    if (endpoint_control != nullptr) {
      auto ep_ctrl = *endpoint_control;
      if (remaining_len > 0u && allow_double_buf) {
        buf_ctrl |= prepare_buffer(1u);
        ep_ctrl &= ~usb_bits::kEpCtrlInterruptPerBuf;
        ep_ctrl |= usb_bits::kEpCtrlDoubleBuffered | usb_bits::kEpCtrlInterruptPerDoubleBuf;
      } else {
        ep_ctrl &= ~(usb_bits::kEpCtrlDoubleBuffered | usb_bits::kEpCtrlInterruptPerDoubleBuf);
        ep_ctrl |= usb_bits::kEpCtrlInterruptPerBuf;
      }
      *endpoint_control = ep_ctrl;
    }

    write_buf_ctrl(buf_ctrl);
  }

  std::uint16_t sync_buffer(std::uint8_t buf_id) noexcept {
    auto buf_ctrl = *buffer_control;
    if (buf_id != 0u) {
      buf_ctrl >>= 16u;
    }
    const auto xferred = static_cast<std::uint16_t>(buf_ctrl & usb_bits::kBufCtrlLenMask);

    if (!rx) {
      xferred_len = static_cast<std::uint16_t>(xferred_len + xferred);
    } else {
      if (xferred > 0u && user_buf != nullptr) {
        detail::usb_byte_copy(user_buf, hw_data_buf + static_cast<std::size_t>(buf_id) * 64u, xferred);
        user_buf += xferred;
      }
      xferred_len = static_cast<std::uint16_t>(xferred_len + xferred);
    }

    if (xferred < max_packet_size) {
      remaining_len = 0u;  // Short packet terminates transfer early.
    }
    return xferred;
  }
};

}  // namespace rp2040::hal

#endif
