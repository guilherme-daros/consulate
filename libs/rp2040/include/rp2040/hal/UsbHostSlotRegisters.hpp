#ifndef CONSULATE_RP2040_HAL_USB_HOST_SLOT_REGISTERS_HPP
#define CONSULATE_RP2040_HAL_USB_HOST_SLOT_REGISTERS_HPP

#include <cstddef>
#include <cstdint>
#include <utility>

#include "rp2040/hal/UsbDevice.hpp"
#include "rp2040/hal/UsbHostEndpoint.hpp"
#include "rp2040/hal/UsbHostTypes.hpp"
#include "rp2040/regs/svd/Usb.hpp"

namespace rp2040::hal {

namespace detail {

// Writes the register whose place in `regs` is `slot_idx`, and no other. The ADDR_ENDPn are registers of 15 different
// types, so no array can hold them.
template <std::size_t... Slots, typename... Regs>
void usb_host_write_nth(std::index_sequence<Slots...>, std::size_t slot_idx, std::uint32_t val,
                        Regs&... regs) noexcept {
  (void)((slot_idx == Slots && (regs.write_raw(val), true)) || ...);
}

}  // namespace detail

// What the hardware keeps for each of the 15 interrupt/async slots: ADDR_ENDPn, the slot's bits in INT_EP_CTRL and
// BUFF_STATUS, and its control words in the DPRAM.
template <typename AtomicOps>
class UsbHostSlotRegisters {
 public:
  using UsbRegs = regs::svd::Usb<AtomicOps>;

  UsbHostSlotRegisters(UsbRegs& usb_regs, UsbHostDpram& dpram) noexcept : usb_(usb_regs), dpram_(dpram) {}

  void enable(std::size_t slot_idx) noexcept { usb_.int_ep_ctrl.set_mask(enable_bit(slot_idx)); }

  void disable(std::size_t slot_idx) noexcept { usb_.int_ep_ctrl.clear_mask(enable_bit(slot_idx)); }

  void clear_buff_status(std::uint32_t mask) noexcept { usb_.buff_status.clear_flags_mask(mask); }

  void clear_slot_buff_status(std::size_t slot_idx) noexcept { clear_buff_status(buff_pair_mask(slot_idx)); }

  void set_address(std::size_t slot_idx, std::uint8_t dev_addr, std::uint8_t ep_addr, bool need_preamble) noexcept {
    write_addr_ctrl(slot_idx, address_word(dev_addr, ep_addr, need_preamble));
  }

  void clear_address(std::size_t slot_idx) noexcept { write_addr_ctrl(slot_idx, 0u); }

  void clear_control_words(std::size_t slot_idx) noexcept {
    clear_address(slot_idx);
    dpram_.int_ep_ctrl[slot_idx].ctrl = 0u;
    dpram_.int_ep_buffer_ctrl[slot_idx].ctrl = 0u;
  }

  // Points `slot` at its control words and its data buffer.
  void attach(UsbHostEndpointState& slot, std::size_t slot_idx) const noexcept {
    slot.endpoint_control = &dpram_.int_ep_ctrl[slot_idx].ctrl;
    slot.buffer_control = &dpram_.int_ep_buffer_ctrl[slot_idx].ctrl;
    slot.hw_data_buf = &dpram_.epx_data[64u * (slot_idx + 2u)];
  }

  [[nodiscard]] std::uint32_t data_offset(const UsbHostEndpointState& slot) const noexcept {
    return detail::usb_host_dpram_offset(dpram_, slot.hw_data_buf);
  }

 private:
  [[nodiscard]] static constexpr std::uint32_t enable_bit(std::size_t slot_idx) noexcept {
    return std::uint32_t{1u} << (slot_idx + 1u);
  }

  [[nodiscard]] static constexpr std::uint32_t buff_pair_mask(std::size_t slot_idx) noexcept {
    return std::uint32_t{0x3u} << ((slot_idx + 1u) * 2u);
  }

  [[nodiscard]] static std::uint32_t address_word(std::uint8_t dev_addr, std::uint8_t ep_addr,
                                                  bool need_preamble) noexcept {
    auto address =
        static_cast<std::uint32_t>(dev_addr & 0x7fu) |
        (static_cast<std::uint32_t>(detail::usb_ep_num(ep_addr) & 0x0fu) << UsbRegs::AddrEndp1::Endpoint::offset);
    if (detail::usb_ep_dir(ep_addr) == UsbDirection::Out) {
      address |= UsbRegs::AddrEndp1::IntepDir::shifted_mask;
    }
    if (need_preamble) {
      address |= UsbRegs::AddrEndp1::IntepPreamble::shifted_mask;
    }
    return address;
  }

  void write_addr_ctrl(std::size_t slot_idx, std::uint32_t val) noexcept {
    detail::usb_host_write_nth(std::make_index_sequence<kUsbHostInterruptEndpoints>{}, slot_idx, val, usb_.addr_endp1,
                               usb_.addr_endp2, usb_.addr_endp3, usb_.addr_endp4, usb_.addr_endp5, usb_.addr_endp6,
                               usb_.addr_endp7, usb_.addr_endp8, usb_.addr_endp9, usb_.addr_endp10, usb_.addr_endp11,
                               usb_.addr_endp12, usb_.addr_endp13, usb_.addr_endp14, usb_.addr_endp15);
  }

  UsbRegs& usb_;
  UsbHostDpram& dpram_;
};

}  // namespace rp2040::hal

#endif
