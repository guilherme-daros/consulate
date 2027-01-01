#ifndef CONSULATE_RP2040_HAL_USB_HOST_INTERRUPT_SLOTS_HPP
#define CONSULATE_RP2040_HAL_USB_HOST_INTERRUPT_SLOTS_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

#include "rp2040/hal/UsbDevice.hpp"
#include "rp2040/hal/UsbHostEndpoint.hpp"
#include "rp2040/hal/UsbHostSlotRegisters.hpp"
#include "rp2040/hal/UsbHostTypes.hpp"
#include "rp2040/regs/svd/Usb.hpp"

namespace rp2040::hal {

using UsbHostSlotArray = std::array<UsbHostEndpoint, kUsbHostInterruptEndpoints>;

namespace detail {

// The slot of (dev_addr, ep_addr); kUsbHostInterruptEndpoints if there is none.
[[nodiscard]] inline std::size_t usb_host_find_slot(const UsbHostSlotArray& slots, std::uint8_t dev_addr,
                                                    std::uint8_t ep_addr) noexcept {
  for (auto i = std::size_t{0u}; i < kUsbHostInterruptEndpoints; ++i) {
    if (slots[i].configured && slots[i].dev_addr == dev_addr && slots[i].ep_addr == ep_addr) {
      return i;
    }
  }
  return kUsbHostInterruptEndpoints;
}

// The slot of (dev_addr, ep_addr), else the first free one; kUsbHostInterruptEndpoints if there is none.
[[nodiscard]] inline std::size_t usb_host_find_or_choose_slot(const UsbHostSlotArray& slots, std::uint8_t dev_addr,
                                                              std::uint8_t ep_addr) noexcept {
  const auto known = usb_host_find_slot(slots, dev_addr, ep_addr);
  if (known != kUsbHostInterruptEndpoints) {
    return known;
  }
  auto free = std::size_t{0u};
  while (free < kUsbHostInterruptEndpoints && slots[free].configured) {
    ++free;
  }
  return free;
}

}  // namespace detail

// The 15 interrupt/async endpoint slots that the hardware polls by itself: which endpoint has which, and the
// transfers that run on them.
template <typename AtomicOps>
class UsbHostInterruptSlots {
 public:
  using UsbRegs = regs::svd::Usb<AtomicOps>;

  UsbHostInterruptSlots(UsbRegs& usb_regs, UsbHostDpram& dpram) noexcept : regs_(usb_regs, dpram) {}

  // The DPRAM was zeroed before, so its control words need no write.
  void init() noexcept {
    for (auto i = std::size_t{0u}; i < kUsbHostInterruptEndpoints; ++i) {
      slots_[i] = {};
      regs_.clear_address(i);
    }
  }

  void deinit() noexcept {
    for (auto i = std::size_t{0u}; i < kUsbHostInterruptEndpoints; ++i) {
      slots_[i] = {};
      regs_.clear_control_words(i);
    }
  }

  [[nodiscard]] const UsbHostEndpointState& state(std::size_t slot_idx) const noexcept { return slots_[slot_idx]; }

  [[nodiscard]] std::size_t configured_count() const noexcept {
    auto count = std::size_t{0u};
    for (const auto& slot : slots_) {
      if (slot.configured) {
        ++count;
      }
    }
    return count;
  }

  // True while any slot has a transfer running.
  [[nodiscard]] bool any_active() const noexcept {
    auto active = false;
    for (const auto& slot : slots_) {
      active = active || (slot.configured && slot.active);
    }
    return active;
  }

  bool open(std::uint8_t dev_addr, std::uint8_t ep_addr, std::uint16_t max_packet_size, UsbTransferType type,
            std::uint8_t interval_ms, bool need_preamble) noexcept {
    // Reuse an existing slot for (dev_addr, ep_addr) or allocate the first free interrupt slot.
    const auto slot_idx = detail::usb_host_find_or_choose_slot(slots_, dev_addr, ep_addr);
    if (slot_idx == kUsbHostInterruptEndpoints) {
      return false;
    }

    auto& slot = slots_[slot_idx];
    if (slot.configured && slot.active) {
      abort_slot(slot_idx);
    }
    slot.configured = true;
    slot.active = false;
    slot.rx = (detail::usb_ep_dir(ep_addr) == UsbDirection::In);
    slot.sending_setup = false;
    slot.dev_addr = dev_addr;
    slot.ep_addr = ep_addr;
    slot.next_pid = 0u;
    slot.interrupt_num = static_cast<std::uint8_t>(slot_idx);
    slot.transfer_type = type;
    slot.max_packet_size = max_packet_size;
    slot.remaining_len = 0u;
    slot.xferred_len = 0u;
    slot.user_buf = nullptr;
    regs_.attach(slot, slot_idx);

    const auto interval_bits = (interval_ms > 0u) ? ((std::min<std::uint32_t>(interval_ms, 1024u) - 1u)
                                                     << usb_bits::kEpCtrlHostInterruptIntervalShift)
                                                  : std::uint32_t{0u};
    const auto type_bits = static_cast<std::uint32_t>(type) << usb_bits::kEpCtrlBufferTypeShift;
    *slot.endpoint_control = usb_bits::kEpCtrlEnable | usb_bits::kEpCtrlInterruptPerBuf | type_bits | interval_bits |
                             regs_.data_offset(slot);
    *slot.buffer_control = 0u;

    regs_.set_address(slot_idx, dev_addr, ep_addr, need_preamble);

    regs_.enable(slot_idx);
    return true;
  }

  bool start_transfer(std::uint8_t dev_addr, std::uint8_t ep_addr, std::uint8_t* buffer,
                      std::uint16_t total_len) noexcept {
    const auto slot_idx = detail::usb_host_find_slot(slots_, dev_addr, ep_addr);
    if (slot_idx == kUsbHostInterruptEndpoints || slots_[slot_idx].active) {
      return false;
    }
    slots_[slot_idx].start_transfer(buffer, total_len);
    return true;
  }

  // Returns false if no transfer is active.
  bool abort_transfer(std::uint8_t dev_addr, std::uint8_t ep_addr) noexcept {
    const auto slot_idx = detail::usb_host_find_slot(slots_, dev_addr, ep_addr);
    if (slot_idx == kUsbHostInterruptEndpoints || !slots_[slot_idx].active) {
      return false;
    }
    abort_slot(slot_idx);
    return true;
  }

  bool clear_stall(std::uint8_t dev_addr, std::uint8_t ep_addr) noexcept {
    const auto slot_idx = detail::usb_host_find_slot(slots_, dev_addr, ep_addr);
    if (slot_idx == kUsbHostInterruptEndpoints) {
      return false;
    }
    if (slots_[slot_idx].active) {
      abort_slot(slot_idx);
    }
    slots_[slot_idx].clear_stall(0u);
    return true;
  }

  // Frees all slots of `dev_addr`.
  void close_device(std::uint8_t dev_addr) noexcept {
    for (auto slot_idx = std::size_t{0u}; slot_idx < kUsbHostInterruptEndpoints; ++slot_idx) {
      auto& slot = slots_[slot_idx];
      if (!slot.configured || slot.dev_addr != dev_addr) {
        continue;
      }

      regs_.disable(slot_idx);
      if (slot.is_buffer_armed()) {
        slot.abort_buffer_hardware(0u);
      }
      regs_.clear_control_words(slot_idx);
      regs_.clear_slot_buff_status(slot_idx);
      slot = {};
    }
  }

  // Serves the BUFF_STATUS bits of the slots (slots 0..14 -> bits 2..31).
  template <typename EventSink>
  void handle_buff_status(EventSink& sink, std::uint32_t remaining) noexcept {
    for (auto slot_idx = std::size_t{0u}; slot_idx < kUsbHostInterruptEndpoints && remaining != 0u; ++slot_idx) {
      for (auto dir_bit = std::size_t{0u}; dir_bit < 2u; ++dir_bit) {
        const auto bit = std::uint32_t{1u} << (((slot_idx + 1u) * 2u) + dir_bit);
        if ((remaining & bit) != 0u) {
          remaining &= ~bit;
          regs_.clear_buff_status(bit);

          advance_slot(sink, slots_[slot_idx]);
        }
      }
    }

    // Clear any stray unhandled bits cleanly instead of panicking.
    if (remaining != 0u) {
      regs_.clear_buff_status(remaining);
    }
  }

 private:
  void abort_slot(std::size_t slot_idx) noexcept {
    auto& slot = slots_[slot_idx];
    regs_.disable(slot_idx);
    slot.abort_buffer_hardware(usb_bits::kBufCtrlSel);
    regs_.clear_slot_buff_status(slot_idx);
    slot.reset_transfer();
    regs_.enable(slot_idx);
  }

  template <typename EventSink>
  void advance_slot(EventSink& sink, UsbHostEndpoint& slot) noexcept {
    if (slot.configured && slot.continue_transfer()) {
      slot.complete_transfer(sink, UsbHostXferResult::Success);
    }
  }

  UsbHostSlotRegisters<AtomicOps> regs_;
  UsbHostSlotArray slots_{};
};

}  // namespace rp2040::hal

#endif
