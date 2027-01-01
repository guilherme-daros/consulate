#ifndef CONSULATE_RP2040_HAL_USB_HOST_HPP
#define CONSULATE_RP2040_HAL_USB_HOST_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "rp2040/AtomicOps.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/UsbDevice.hpp"
#include "rp2040/hal/UsbHostControlEndpoint.hpp"
#include "rp2040/hal/UsbHostEndpoint.hpp"
#include "rp2040/hal/UsbHostInterruptSlots.hpp"
#include "rp2040/hal/UsbHostPort.hpp"
#include "rp2040/hal/UsbHostSie.hpp"
#include "rp2040/hal/UsbHostTypes.hpp"
#include "rp2040/regs/svd/Sysinfo.hpp"
#include "rp2040/regs/svd/Usb.hpp"
#include "rp2040/regs/types/Resets.hpp"

// Pure C++23 RP2040 USB Full/Low-Speed Host Controller Driver (HCD) HAL.
// Built directly on SVD-generated rp2040::regs::svd::Usb (0x50110000) and the
// 4 KB USB Host DPRAM (0x50100000), with zero pico-sdk dependency and zero panics.
//
// Designed to drive upstream TinyUSB Host (via libs/rp2040/usb/TinyUsbHcd.cpp) or
// host unit tests via simulated MMIO registers and a 4 KB UsbHostDpram buffer.

namespace rp2040::hal {

// The host controller as callers use it: brings the peripheral up and down, sends each call to EPX or to the interrupt
// slots by its endpoint number, and dispatches the interrupt.
template <typename AtomicOps = rp2040::HwAtomicOps>
class UsbHostController {
 public:
  using UsbRegs = regs::svd::Usb<AtomicOps>;
  using ResetsRegs = regs::svd::Resets<AtomicOps>;
  using SysinfoRegs = regs::svd::Sysinfo<AtomicOps>;

  UsbHostController() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : UsbHostController(regs::svd::usb(), usb_host_dpram(), regs::svd::resets(), regs::svd::sysinfo()) {}

  UsbHostController(UsbRegs& usb_regs, UsbHostDpram& dpram, ResetsRegs& resets_regs, SysinfoRegs& sysinfo_regs) noexcept
      : usb_(usb_regs),
        dpram_(dpram),
        resets_(resets_regs),
        sysinfo_(sysinfo_regs),
        sie_(usb_regs),
        port_(usb_regs),
        epx_(usb_regs, dpram, sie_),
        slots_(usb_regs, dpram) {}

  UsbHostController(const UsbHostController&) = delete;
  UsbHostController& operator=(const UsbHostController&) = delete;

  // Initializes the RP2040 USB controller in Full/Low-Speed Host mode.
  void init(bool enable_vbus_out = true) noexcept {
    // 1. Reset USBCTRL peripheral cleanly.
    auto resets_hal = Resets<AtomicOps>{resets_};
    resets_hal.template reset_unreset_block_blocking<ResetBlock::UsbCtrl>();

    // 2. Zero all 4 KB of Host DPRAM.
    auto* raw_dpram = reinterpret_cast<volatile std::uint8_t*>(&dpram_);
    for (auto i = std::size_t{0u}; i < kUsbDpramSize; ++i) {
      raw_dpram[i] = 0u;
    }

    // 3. Reset software endpoint state, interrupt routing, and port state machine.
    epx_.init();
    slots_.init();
    usb_.int_ep_ctrl.write_raw(0u);
    usb_.addr_endp.write_raw(0u);
    port_.reset();

    // 4. Mux USB controller to internal PHY with soft connect.
    usb_.usb_muxing.write(UsbRegs::UsbMuxing::ToPhy::enable(), UsbRegs::UsbMuxing::Softcon::enable());

    // 5. Override VBUS detect high (Pico VBUS sense is not wired directly to USBCTRL).
    usb_.usb_pwr.write(UsbRegs::UsbPwr::VbusDetect::enable(), UsbRegs::UsbPwr::VbusDetectOverrideEn::enable());

    // 6. Enable controller in Host mode (ControllerEn | HostNdevice).
    usb_.main_ctrl.write(UsbRegs::MainCtrl::ControllerEn::enable(), UsbRegs::MainCtrl::HostNdevice::enable());

    // 7. Configure base SIE_CTRL flags.
    sie_.init(enable_vbus_out);

    // 8. Unmask host-mode interrupts.
    usb_.inte.write(UsbRegs::Inte::BuffStatus::enable(), UsbRegs::Inte::HostConnDis::enable(),
                    UsbRegs::Inte::HostResume::enable(), UsbRegs::Inte::Stall::enable(),
                    UsbRegs::Inte::TransComplete::enable(), UsbRegs::Inte::ErrorRxTimeout::enable(),
                    UsbRegs::Inte::ErrorDataSeq::enable());
  }

  void deinit() noexcept {
    usb_.inte.write_raw(0u);
    sie_.deinit();
    usb_.int_ep_ctrl.write_raw(0u);
    usb_.addr_endp.write_raw(0u);
    slots_.deinit();
    epx_.deinit();
    port_.reset();

    auto resets_hal = Resets<AtomicOps>{resets_};
    resets_hal.template reset_unreset_block_blocking<ResetBlock::UsbCtrl>();
  }

  [[nodiscard]] std::uint32_t frame_number() const noexcept { return sie_.frame_number(); }

  [[nodiscard]] UsbHostPortState port_state() const noexcept { return port_.state(); }

  [[nodiscard]] UsbHostSpeed port_speed() const noexcept { return port_.speed(); }

  [[nodiscard]] bool port_connected() const noexcept { return port_speed() != UsbHostSpeed::Disconnected; }

  // Begins root-hub port reset sequence.
  // On RP2040 silicon, the SIE automatically issues the initial USB bus reset upon attach before
  // raising HOST_CONN_DIS; asserting SIE_CTRL.RESET_BUS during TinyUSB enumeration drops SIE_STATUS.SPEED
  // to 00 and fires a spurious detach IRQ. Keep `drive_se0 = false` for TinyUSB HCD, or pass `true`
  // for standalone raw callers that explicitly want hardware SE0 bus reset signaling.
  void port_reset_begin(bool drive_se0 = false) noexcept {
    (void)epx_.abort_transfer();
    if (drive_se0) {
      sie_.drive_bus_reset();
    }
    port_.on_reset_begin();
  }

  void port_reset_end() noexcept { port_.on_reset_end(); }

  // Opens either EPX (ep_num == 0, Control) or one of the 15 hardware interrupt/async slots (ep_num != 0).
  bool open_endpoint(std::uint8_t dev_addr, std::uint8_t ep_addr, std::uint16_t max_packet_size, UsbTransferType type,
                     std::uint8_t interval_ms = 0u, bool need_preamble = false) noexcept {
    if (max_packet_size == 0u || max_packet_size > 64u || type == UsbTransferType::Isochronous) {
      return false;
    }
    if (is_ep0(ep_addr)) {
      return epx_.open(dev_addr, ep_addr, max_packet_size, type);
    }
    if (type == UsbTransferType::Control) {
      return false;
    }
    return slots_.open(dev_addr, ep_addr, max_packet_size, type, interval_ms, need_preamble);
  }

  // Submits an 8-byte USB Control SETUP packet on EPX (EP0).
  bool send_setup(std::uint8_t dev_addr, const std::uint8_t (&setup_packet)[8], bool need_preamble = false) noexcept {
    return epx_.send_setup(dev_addr, setup_packet, need_preamble);
  }

  // Starts a DATA/STATUS transfer on EPX (ep_num == 0) or an interrupt/bulk transfer on a slot (1..15).
  bool start_transfer(std::uint8_t dev_addr, std::uint8_t ep_addr, std::uint8_t* buffer, std::uint16_t total_len,
                      bool need_preamble = false) noexcept {
    if (total_len > 0u && buffer == nullptr) {
      return false;
    }
    if (is_ep0(ep_addr)) {
      return epx_.start_transfer(dev_addr, ep_addr, buffer, total_len, need_preamble);
    }
    return slots_.start_transfer(dev_addr, ep_addr, buffer, total_len);
  }

  // Aborts an active transfer on EPX or an interrupt/async slot. Returns false if no transfer is active.
  bool abort_transfer(std::uint8_t dev_addr, std::uint8_t ep_addr) noexcept {
    return is_ep0(ep_addr) ? epx_.abort_transfer() : slots_.abort_transfer(dev_addr, ep_addr);
  }

  // Clears stall state and resets data toggle (DATA0 for non-control per USB 2.0 §9.4.5, DATA1 for EP0).
  bool clear_stall(std::uint8_t dev_addr, std::uint8_t ep_addr) noexcept {
    return is_ep0(ep_addr) ? epx_.clear_stall() : slots_.clear_stall(dev_addr, ep_addr);
  }

  // Closes and frees all hardware interrupt/async endpoint slots belonging to `dev_addr`.
  void close_device(std::uint8_t dev_addr) noexcept {
    epx_.close_device(dev_addr);
    if (dev_addr != 0u) {
      slots_.close_device(dev_addr);
    }
  }

  // Services all active host-mode USBCTRL interrupts and delivers normalized events to `sink`.
  template <typename EventSink>
  void handle_irq(EventSink& sink) noexcept {
    const auto status = usb_.ints.read();
    auto epx_completed_this_irq = false;

    // 1. Root-hub connect / disconnect speed change.
    if ((status & UsbRegs::Ints::HostConnDis::shifted_mask) != 0u) {
      handle_connection_change(sink, epx_completed_this_irq);
    }

    // 2. STALL received (must be processed BEFORE BUFF_STATUS and TRANS_COMPLETE).
    if ((status & UsbRegs::Ints::Stall::shifted_mask) != 0u) {
      epx_.handle_stall(sink, epx_completed_this_irq);
    }

    // 3. Buffer completion interrupts (EPX bits 0..1, Interrupt EPs 1..15 bits 2..31).
    if ((status & UsbRegs::Ints::BuffStatus::shifted_mask) != 0u) {
      const auto buff_status = usb_.buff_status.read();
      epx_.handle_buff_status(sink, buff_status, epx_completed_this_irq);
      slots_.handle_buff_status(sink, buff_status & ~UsbHostControlEndpoint<AtomicOps>::kBuffMask);
    }

    // 4. Transaction complete (used for 8-byte SETUP packet completion on EPX).
    if ((status & UsbRegs::Ints::TransComplete::shifted_mask) != 0u) {
      epx_.handle_trans_complete(sink, epx_completed_this_irq);
    }

    // 5. RX timeout / data-sequence errors, then the deadline of an error that could not be pinned on EPX yet.
    constexpr auto kErrors = UsbRegs::Ints::ErrorRxTimeout::shifted_mask | UsbRegs::Ints::ErrorDataSeq::shifted_mask;
    const auto slot_active = (status & kErrors) != 0u && slots_.any_active();
    epx_.handle_errors(sink, status, slot_active, epx_completed_this_irq);

    // 6. Remote wakeup resume signaling from attached device.
    if ((status & UsbRegs::Ints::HostResume::shifted_mask) != 0u) {
      usb_.sie_status.template clear_flags<typename UsbRegs::SieStatus::Resume>();
      sink.on_resume();
    }
  }

  // Diagnostics / host-test inspection helpers.
  [[nodiscard]] const UsbHostEndpointState& epx_state() const noexcept { return epx_.state(); }

  [[nodiscard]] const UsbHostEndpointState& interrupt_endpoint_state(std::size_t slot_idx) const noexcept {
    return slots_.state(slot_idx);
  }

  [[nodiscard]] std::size_t active_interrupt_endpoint_count() const noexcept { return slots_.configured_count(); }

  [[nodiscard]] std::uint32_t chip_revision() const noexcept {
    return sysinfo_.chip_id.template read<typename SysinfoRegs::ChipId::Revision>();
  }

 private:
  [[nodiscard]] static bool is_ep0(std::uint8_t ep_addr) noexcept { return detail::usb_ep_num(ep_addr) == 0u; }

  // An unplugged device takes the control transfer with it.
  template <typename EventSink>
  void handle_connection_change(EventSink& sink, bool& epx_completed_this_irq) noexcept {
    const auto speed = port_.take_connection_change();
    if (speed != UsbHostSpeed::Disconnected) {
      sink.on_device_attach(speed);
      return;
    }
    if (epx_.abort_transfer()) {
      epx_completed_this_irq = true;
    }
    sink.on_device_remove();
  }

  UsbRegs& usb_;
  UsbHostDpram& dpram_;
  ResetsRegs& resets_;
  SysinfoRegs& sysinfo_;

  UsbHostSie<AtomicOps> sie_;
  UsbHostPort<AtomicOps> port_;
  UsbHostControlEndpoint<AtomicOps> epx_;
  UsbHostInterruptSlots<AtomicOps> slots_;
};

}  // namespace rp2040::hal

#endif
