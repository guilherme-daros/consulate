#ifndef CONSULATE_RP2040_HAL_USB_HOST_SIE_HPP
#define CONSULATE_RP2040_HAL_USB_HOST_SIE_HPP

#include <cstdint>

#include "rp2040/hal/UsbDevice.hpp"
#include "rp2040/regs/svd/Usb.hpp"

namespace rp2040::hal {

// The serial interface engine: owns SIE_CTRL, where the flags that describe the bus must be written again with every
// command, and counts the frames.
template <typename AtomicOps>
class UsbHostSie {
 public:
  using UsbRegs = regs::svd::Usb<AtomicOps>;

  explicit UsbHostSie(UsbRegs& usb_regs) noexcept : usb_(usb_regs) {}

  // Base SIE_CTRL flags: SOF, Low-Speed keep-alive, host pulldowns, EP0 1-buf IRQ, optional VBUS_EN.
  void init(bool enable_vbus_out) noexcept {
    base_ = UsbRegs::SieCtrl::SofEn::shifted_mask | UsbRegs::SieCtrl::KeepAliveEn::shifted_mask |
            UsbRegs::SieCtrl::PulldownEn::shifted_mask | UsbRegs::SieCtrl::Ep0Int1buf::shifted_mask;
    if (enable_vbus_out) {
      base_ |= UsbRegs::SieCtrl::VbusEn::shifted_mask;
    }
    usb_.sie_ctrl.write_raw(base_);
  }

  void deinit() noexcept { usb_.sie_ctrl.write_raw(0u); }

  // Starts a transaction on EPX: `what` is SEND_SETUP, SEND_DATA or RECEIVE_DATA.
  // RP2040 Datasheet §4.1.2.5.1: write SIE_CTRL metadata first, wait >= 12 cycles, then assert START_TRANS.
  void start_transaction(std::uint32_t what, bool need_preamble) noexcept {
    const auto flags = base_ | what | (need_preamble ? UsbRegs::SieCtrl::PreambleEn::shifted_mask : std::uint32_t{0u});
    usb_.sie_ctrl.write_raw(flags);
    detail::usb_buf_ctrl_delay();
    usb_.sie_ctrl.write_raw(flags | UsbRegs::SieCtrl::StartTrans::shifted_mask);
  }

  void stop_transaction() noexcept { usb_.sie_ctrl.write_raw(base_ | UsbRegs::SieCtrl::StopTrans::shifted_mask); }

  void drive_bus_reset() noexcept { usb_.sie_ctrl.write_raw(base_ | UsbRegs::SieCtrl::ResetBus::shifted_mask); }

  [[nodiscard]] bool send_setup_is_set() const noexcept {
    return (usb_.sie_ctrl.read() & UsbRegs::SieCtrl::SendSetup::shifted_mask) != 0u;
  }

  // Reading SOF_RD also acknowledges the SOF interrupt.
  [[nodiscard]] std::uint32_t frame_number() const noexcept {
    return usb_.sof_rd.template read<typename UsbRegs::SofRd::Count>();
  }

 private:
  UsbRegs& usb_;
  std::uint32_t base_ = 0u;
};

}  // namespace rp2040::hal

#endif
