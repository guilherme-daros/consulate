#ifndef CONSULATE_RP2040_HAL_USB_HOST_HPP
#define CONSULATE_RP2040_HAL_USB_HOST_HPP

#include <algorithm>
#include <array>
#include <boost/sml.hpp>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "rp2040/AddressMap.hpp"
#include "rp2040/AtomicOps.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/UsbDevice.hpp"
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

inline constexpr std::size_t kUsbHostInterruptEndpoints = 15u;

// Complete 4 KB RP2040 USB Host Dual-Port RAM layout (0x50100000..0x50100fff).
// Matches RP2040 Datasheet §4.1.2.1 Host Mode DPRAM Map.
struct alignas(4) UsbHostDpram {
  struct IntEpRegSlot {
    volatile std::uint32_t ctrl;
    volatile std::uint32_t spare;
  };

  volatile std::uint8_t setup_packet[8];                        // 0x0000..0x0007
  IntEpRegSlot int_ep_ctrl[kUsbHostInterruptEndpoints];         // 0x0008..0x007f
  volatile std::uint32_t epx_buf_ctrl;                          // 0x0080..0x0083
  volatile std::uint32_t spare0;                                // 0x0084..0x0087
  IntEpRegSlot int_ep_buffer_ctrl[kUsbHostInterruptEndpoints];  // 0x0088..0x00ff
  volatile std::uint32_t epx_ctrl;                              // 0x0100..0x0103
  std::uint8_t spare1[124];                                     // 0x0104..0x017f
  std::uint8_t epx_data[kUsbDpramEpxSize];                      // 0x0180..0x0fff (3712 B)
};

static_assert(std::is_standard_layout_v<UsbHostDpram>);
static_assert(sizeof(UsbHostDpram) == kUsbDpramSize);
static_assert(offsetof(UsbHostDpram, int_ep_ctrl) == 0x0008u);
static_assert(offsetof(UsbHostDpram, epx_buf_ctrl) == 0x0080u);
static_assert(offsetof(UsbHostDpram, int_ep_buffer_ctrl) == 0x0088u);
static_assert(offsetof(UsbHostDpram, epx_ctrl) == 0x0100u);
static_assert(offsetof(UsbHostDpram, epx_data) == kUsbDpramEpxOffset);

inline UsbHostDpram& usb_host_dpram() noexcept { return addr::mmio_at<UsbHostDpram, regs::svd::kUsbDeviceDpramBase>(); }

namespace usb_bits {

// Host-mode EP_CTRL interrupt polling interval field (10-bit `(bInterval - 1)` in 1 ms frames).
inline constexpr std::uint32_t kEpCtrlHostInterruptIntervalShift = 16u;
inline constexpr std::uint32_t kEpCtrlHostInterruptIntervalMask = 0x03ff0000u;

}  // namespace usb_bits

// Root-hub port detected link speed (matches RP2040 SIE_STATUS.SPEED encoding).
enum class UsbHostSpeed : std::uint8_t {
  Disconnected = 0u,
  Low = 1u,
  Full = 2u,
};

// Root-hub port lifecycle states modeled by boost::sml inside UsbHostPortSm.
enum class UsbHostPortState : std::uint8_t {
  Detached = 0u,
  Attached = 1u,
  Resetting = 2u,
  Operational = 3u,
};

// Normalized host transfer completion status.
enum class UsbHostXferResult : std::uint8_t {
  Success = 0u,
  Failed = 1u,
  Stalled = 2u,
  Timeout = 3u,
};

// Event callback interface invoked from UsbHostController::handle_irq().
// Any struct providing these 4 methods satisfies this sink (e.g., TinyUSB HCD or a host test mock).
struct NullUsbHostEventSink {
  void on_device_attach(UsbHostSpeed) noexcept {}
  void on_device_remove() noexcept {}
  void on_xfer_complete(std::uint8_t, std::uint8_t, std::uint32_t, UsbHostXferResult) noexcept {}
  void on_resume() noexcept {}
};

// Root-hub port lifecycle state machine backed by boost::sml.
namespace detail {

struct UsbHostPortSmContext {
  UsbHostSpeed speed = UsbHostSpeed::Disconnected;
};

struct UsbHostPortDetached {};
struct UsbHostPortAttached {};
struct UsbHostPortResetting {};
struct UsbHostPortOperational {};

struct UsbHostPortEvAttach {
  UsbHostSpeed speed = UsbHostSpeed::Disconnected;
};
struct UsbHostPortEvDetach {};
struct UsbHostPortEvResetBegin {};
struct UsbHostPortEvResetEnd {};

struct UsbHostPortTransitionTable {
  auto operator()() const noexcept {
    using namespace boost::sml;

    constexpr auto detached = state<UsbHostPortDetached>;
    constexpr auto attached = state<UsbHostPortAttached>;
    constexpr auto resetting = state<UsbHostPortResetting>;
    constexpr auto operational = state<UsbHostPortOperational>;

    constexpr auto latch_speed = [](UsbHostPortSmContext& ctx, const UsbHostPortEvAttach& ev) noexcept {
      ctx.speed = ev.speed;
    };
    constexpr auto clear_speed = [](UsbHostPortSmContext& ctx) noexcept { ctx.speed = UsbHostSpeed::Disconnected; };

    // clang-format off
    return make_transition_table(
        *detached    + event<UsbHostPortEvAttach>     / latch_speed = attached,
         detached    + event<UsbHostPortEvDetach>     / clear_speed = detached,

         attached    + event<UsbHostPortEvAttach>     / latch_speed = attached,
         attached    + event<UsbHostPortEvResetBegin>               = resetting,
         attached    + event<UsbHostPortEvDetach>     / clear_speed = detached,

         resetting   + event<UsbHostPortEvResetEnd>                 = operational,
         resetting   + event<UsbHostPortEvAttach>     / latch_speed = attached,
         resetting   + event<UsbHostPortEvDetach>     / clear_speed = detached,

         operational + event<UsbHostPortEvResetBegin>               = resetting,
         operational + event<UsbHostPortEvAttach>     / latch_speed = attached,
         operational + event<UsbHostPortEvDetach>     / clear_speed = detached
    );
    // clang-format on
  }
};

}  // namespace detail

class UsbHostPortSm {
 public:
  using Detached = detail::UsbHostPortDetached;
  using Attached = detail::UsbHostPortAttached;
  using Resetting = detail::UsbHostPortResetting;
  using Operational = detail::UsbHostPortOperational;

  using EvAttach = detail::UsbHostPortEvAttach;
  using EvDetach = detail::UsbHostPortEvDetach;
  using EvResetBegin = detail::UsbHostPortEvResetBegin;
  using EvResetEnd = detail::UsbHostPortEvResetEnd;

  UsbHostPortSm() noexcept : sm_(ctx_) {}

  UsbHostPortSm(const UsbHostPortSm&) = delete;
  UsbHostPortSm& operator=(const UsbHostPortSm&) = delete;
  UsbHostPortSm(UsbHostPortSm&&) = delete;
  UsbHostPortSm& operator=(UsbHostPortSm&&) = delete;

  void reset() noexcept { sm_.process_event(EvDetach{}); }

  void on_attach(UsbHostSpeed speed) noexcept { sm_.process_event(EvAttach{.speed = speed}); }

  void on_detach() noexcept { sm_.process_event(EvDetach{}); }

  void on_reset_begin() noexcept { sm_.process_event(EvResetBegin{}); }

  void on_reset_end() noexcept { sm_.process_event(EvResetEnd{}); }

  [[nodiscard]] UsbHostPortState state() const noexcept {
    if (sm_.is(boost::sml::state<Attached>)) {
      return UsbHostPortState::Attached;
    }
    if (sm_.is(boost::sml::state<Resetting>)) {
      return UsbHostPortState::Resetting;
    }
    if (sm_.is(boost::sml::state<Operational>)) {
      return UsbHostPortState::Operational;
    }
    return UsbHostPortState::Detached;
  }

  [[nodiscard]] UsbHostSpeed speed() const noexcept { return ctx_.speed; }

  [[nodiscard]] bool connected() const noexcept {
    return state() != UsbHostPortState::Detached && ctx_.speed != UsbHostSpeed::Disconnected;
  }

 private:
  detail::UsbHostPortSmContext ctx_{};
  boost::sml::sm<detail::UsbHostPortTransitionTable> sm_;
};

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

template <typename AtomicOps = rp2040::HwAtomicOps>
class UsbHostController {
 public:
  using UsbRegs = regs::svd::Usb<AtomicOps>;
  using ResetsRegs = regs::svd::Resets<AtomicOps>;
  using SysinfoRegs = regs::svd::Sysinfo<AtomicOps>;

  UsbHostController() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : usb_(regs::svd::usb()),
        dpram_(usb_host_dpram()),
        resets_(regs::svd::resets()),
        sysinfo_(regs::svd::sysinfo()) {}

  UsbHostController(UsbRegs& usb_regs, UsbHostDpram& dpram, ResetsRegs& resets_regs, SysinfoRegs& sysinfo_regs) noexcept
      : usb_(usb_regs), dpram_(dpram), resets_(resets_regs), sysinfo_(sysinfo_regs) {}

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
    epx_ = {};
    ep0_mps_ = {};
    epx_error_pending_ = false;
    for (auto i = std::size_t{0u}; i < kUsbHostInterruptEndpoints; ++i) {
      int_eps_[i] = {};
      write_int_ep_addr_ctrl(i, 0u);
    }
    usb_.int_ep_ctrl.write_raw(0u);
    usb_.addr_endp.write_raw(0u);
    port_sm_.reset();

    // 4. Mux USB controller to internal PHY with soft connect.
    usb_.usb_muxing.write(UsbRegs::UsbMuxing::ToPhy::enable(), UsbRegs::UsbMuxing::Softcon::enable());

    // 5. Override VBUS detect high (Pico VBUS sense is not wired directly to USBCTRL).
    usb_.usb_pwr.write(UsbRegs::UsbPwr::VbusDetect::enable(), UsbRegs::UsbPwr::VbusDetectOverrideEn::enable());

    // 6. Enable controller in Host mode (ControllerEn | HostNdevice).
    usb_.main_ctrl.write(UsbRegs::MainCtrl::ControllerEn::enable(), UsbRegs::MainCtrl::HostNdevice::enable());

    // 7. Configure base SIE_CTRL flags (SOF, Low-Speed keep-alive, host pulldowns, EP0 1-buf IRQ, optional VBUS_EN).
    sie_ctrl_base_ = UsbRegs::SieCtrl::SofEn::shifted_mask | UsbRegs::SieCtrl::KeepAliveEn::shifted_mask |
                     UsbRegs::SieCtrl::PulldownEn::shifted_mask | UsbRegs::SieCtrl::Ep0Int1buf::shifted_mask;
    if (enable_vbus_out) {
      sie_ctrl_base_ |= UsbRegs::SieCtrl::VbusEn::shifted_mask;
    }
    usb_.sie_ctrl.write_raw(sie_ctrl_base_);

    // 8. Unmask host-mode interrupts.
    usb_.inte.write(UsbRegs::Inte::BuffStatus::enable(), UsbRegs::Inte::HostConnDis::enable(),
                    UsbRegs::Inte::HostResume::enable(), UsbRegs::Inte::Stall::enable(),
                    UsbRegs::Inte::TransComplete::enable(), UsbRegs::Inte::ErrorRxTimeout::enable(),
                    UsbRegs::Inte::ErrorDataSeq::enable());
  }

  void deinit() noexcept {
    usb_.inte.write_raw(0u);
    usb_.sie_ctrl.write_raw(0u);
    usb_.int_ep_ctrl.write_raw(0u);
    usb_.addr_endp.write_raw(0u);
    for (auto i = std::size_t{0u}; i < kUsbHostInterruptEndpoints; ++i) {
      int_eps_[i] = {};
      write_int_ep_addr_ctrl(i, 0u);
      dpram_.int_ep_ctrl[i].ctrl = 0u;
      dpram_.int_ep_buffer_ctrl[i].ctrl = 0u;
    }
    dpram_.epx_ctrl = 0u;
    dpram_.epx_buf_ctrl = 0u;
    epx_ = {};
    epx_error_pending_ = false;
    port_sm_.reset();

    auto resets_hal = Resets<AtomicOps>{resets_};
    resets_hal.template reset_unreset_block_blocking<ResetBlock::UsbCtrl>();
  }

  [[nodiscard]] std::uint32_t frame_number() const noexcept {
    return usb_.sof_rd.template read<typename UsbRegs::SofRd::Count>();
  }

  [[nodiscard]] UsbHostPortState port_state() const noexcept { return port_sm_.state(); }

  [[nodiscard]] UsbHostSpeed port_speed() const noexcept {
    if (port_sm_.connected()) {
      return port_sm_.speed();
    }
    return decode_live_speed();
  }

  [[nodiscard]] bool port_connected() const noexcept { return port_speed() != UsbHostSpeed::Disconnected; }

  // Begins root-hub port reset sequence.
  // On RP2040 silicon, the SIE automatically issues the initial USB bus reset upon attach before
  // raising HOST_CONN_DIS; asserting SIE_CTRL.RESET_BUS during TinyUSB enumeration drops SIE_STATUS.SPEED
  // to 00 and fires a spurious detach IRQ. Keep `drive_se0 = false` for TinyUSB HCD, or pass `true`
  // for standalone raw callers that explicitly want hardware SE0 bus reset signaling.
  void port_reset_begin(bool drive_se0 = false) noexcept {
    if (epx_.active) {
      abort_epx_hardware();
    }
    if (drive_se0) {
      usb_.sie_ctrl.write_raw(sie_ctrl_base_ | UsbRegs::SieCtrl::ResetBus::shifted_mask);
    }
    port_sm_.on_reset_begin();
  }

  void port_reset_end() noexcept { port_sm_.on_reset_end(); }

  // Opens either EPX (ep_num == 0, Control) or one of the 15 hardware interrupt/async slots (ep_num != 0).
  bool open_endpoint(std::uint8_t dev_addr, std::uint8_t ep_addr, std::uint16_t max_packet_size, UsbTransferType type,
                     std::uint8_t interval_ms = 0u, bool need_preamble = false) noexcept {
    if (max_packet_size == 0u || max_packet_size > 64u || type == UsbTransferType::Isochronous) {
      return false;
    }

    const auto ep_num = detail::usb_ep_num(ep_addr);
    const auto dir = detail::usb_ep_dir(ep_addr);

    if (ep_num == 0u) {
      return open_ep0(dev_addr, ep_addr, max_packet_size, type);
    }

    if (type == UsbTransferType::Control) {
      return false;
    }

    // Reuse an existing slot for (dev_addr, ep_addr) or allocate the first free interrupt slot.
    const auto slot_idx = find_or_choose_int_ep(dev_addr, ep_addr);
    if (slot_idx == kUsbHostInterruptEndpoints) {
      return false;
    }

    auto& slot = int_eps_[slot_idx];
    if (slot.configured && slot.active) {
      (void)abort_transfer(dev_addr, ep_addr);
    }
    slot.configured = true;
    slot.active = false;
    slot.rx = (dir == UsbDirection::In);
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
    slot.endpoint_control = &dpram_.int_ep_ctrl[slot_idx].ctrl;
    slot.buffer_control = &dpram_.int_ep_buffer_ctrl[slot_idx].ctrl;
    slot.hw_data_buf = &dpram_.epx_data[64u * (slot_idx + 2u)];

    const auto interval_bits = (interval_ms > 0u) ? ((std::min<std::uint32_t>(interval_ms, 1024u) - 1u)
                                                     << usb_bits::kEpCtrlHostInterruptIntervalShift)
                                                  : std::uint32_t{0u};
    const auto type_bits = static_cast<std::uint32_t>(type) << usb_bits::kEpCtrlBufferTypeShift;
    *slot.endpoint_control = usb_bits::kEpCtrlEnable | usb_bits::kEpCtrlInterruptPerBuf | type_bits | interval_bits |
                             dpram_offset(slot.hw_data_buf);
    *slot.buffer_control = 0u;

    write_int_ep_addr_ctrl(slot_idx, int_ep_address(dev_addr, ep_addr, need_preamble));

    usb_.int_ep_ctrl.set_mask(std::uint32_t{1u} << (slot_idx + 1u));
    return true;
  }

  // Submits an 8-byte USB Control SETUP packet on EPX (EP0).
  bool send_setup(std::uint8_t dev_addr, const std::uint8_t (&setup_packet)[8], bool need_preamble = false) noexcept {
    if (epx_.active) {
      return false;
    }

    for (auto i = std::size_t{0u}; i < 8u; ++i) {
      dpram_.setup_packet[i] = setup_packet[i];
    }

    configure_epx(dev_addr, 0x00u, ep0_max_packet_size(dev_addr));
    epx_.remaining_len = 8u;
    epx_.xferred_len = 0u;
    epx_.user_buf = nullptr;
    clear_epx_error();
    epx_.active = true;
    epx_.sending_setup = true;
    dpram_.epx_buf_ctrl = 0u;

    // Masked, here and in the transfers: these follow what the device sent, and a bad packet must not trap.
    usb_.addr_endp.write(UsbRegs::AddrEndp::Address::value(dev_addr & 0x7fu), UsbRegs::AddrEndp::Endpoint::value(0u));

    // RP2040 Datasheet §4.1.2.5.1: write SIE_CTRL metadata first, wait >= 12 cycles, then assert START_TRANS.
    const auto flags = sie_ctrl_base_ | UsbRegs::SieCtrl::SendSetup::shifted_mask |
                       (need_preamble ? UsbRegs::SieCtrl::PreambleEn::shifted_mask : std::uint32_t{0u});
    usb_.sie_ctrl.write_raw(flags);
    detail::usb_buf_ctrl_delay();
    usb_.sie_ctrl.write_raw(flags | UsbRegs::SieCtrl::StartTrans::shifted_mask);
    return true;
  }

  // Starts a DATA/STATUS transfer on EPX (ep_num == 0) or an interrupt/bulk transfer on a slot (1..15).
  bool start_transfer(std::uint8_t dev_addr, std::uint8_t ep_addr, std::uint8_t* buffer, std::uint16_t total_len,
                      bool need_preamble = false) noexcept {
    if (total_len > 0u && buffer == nullptr) {
      return false;
    }

    auto* ep = find_endpoint(dev_addr, ep_addr);
    if (ep == nullptr || !ep->configured || ep->active) {
      return false;
    }

    if (ep == &epx_) {
      turn_epx(dev_addr, ep_addr);
    }
    ep->remaining_len = total_len;
    ep->xferred_len = 0u;
    ep->active = true;
    ep->user_buf = buffer;

    start_next_buffer(*ep);

    if (ep == &epx_) {
      start_epx(dev_addr, ep_addr, need_preamble);
    }
    return true;
  }

  // Aborts an active transfer on EPX or an interrupt/async slot. Returns false if no transfer is active.
  bool abort_transfer(std::uint8_t dev_addr, std::uint8_t ep_addr) noexcept {
    auto* ep = find_endpoint(dev_addr, ep_addr);
    if (ep == nullptr || !ep->active) {
      return false;
    }

    if (ep == &epx_) {
      abort_epx_hardware();
      return true;
    }

    const auto slot_idx = static_cast<std::size_t>(ep->interrupt_num);
    const auto int_ep_bit = std::uint32_t{1u} << (slot_idx + 1u);
    const auto slot_buf_pair = int_ep_buff_pair_mask(slot_idx);

    usb_.int_ep_ctrl.clear_mask(int_ep_bit);
    abort_buffer_hardware(*ep, usb_bits::kBufCtrlSel);
    usb_.buff_status.clear_flags_mask(slot_buf_pair);
    reset_transfer(*ep);
    usb_.int_ep_ctrl.set_mask(int_ep_bit);
    return true;
  }

  // Clears stall state and resets data toggle (DATA0 for non-control per USB 2.0 §9.4.5, DATA1 for EP0).
  bool clear_stall(std::uint8_t dev_addr, std::uint8_t ep_addr) noexcept {
    auto* ep = find_endpoint(dev_addr, ep_addr);
    if (ep == nullptr || !ep->configured) {
      return false;
    }

    if (ep->active) {
      (void)abort_transfer(dev_addr, ep_addr);
    }

    const auto ep_num = detail::usb_ep_num(ep_addr);
    ep->next_pid = (ep_num == 0u) ? 1u : 0u;
    if (ep->buffer_control != nullptr) {
      const auto current = *ep->buffer_control;
      constexpr auto kClearMask =
          usb_bits::kBufCtrlStall | usb_bits::kBufCtrlData1Pid | (usb_bits::kBufCtrlData1Pid << 16u);
      *ep->buffer_control = (current & ~kClearMask) | usb_bits::kBufCtrlSel;
    }
    return true;
  }

  // Closes and frees all hardware interrupt/async endpoint slots belonging to `dev_addr`.
  void close_device(std::uint8_t dev_addr) noexcept {
    if (epx_.active && epx_.dev_addr == dev_addr) {
      abort_epx_hardware();
    }
    ep0_mps_[dev_addr & 0x7fu] = 0u;  // the address may be given to another device
    if (dev_addr == 0u) {
      return;
    }

    for (auto slot_idx = std::size_t{0u}; slot_idx < kUsbHostInterruptEndpoints; ++slot_idx) {
      auto& slot = int_eps_[slot_idx];
      if (!slot.configured || slot.dev_addr != dev_addr) {
        continue;
      }

      const auto int_ep_bit = std::uint32_t{1u} << (slot_idx + 1u);
      const auto slot_buf_pair = int_ep_buff_pair_mask(slot_idx);

      usb_.int_ep_ctrl.clear_mask(int_ep_bit);
      if (is_buffer_armed(slot)) {
        abort_buffer_hardware(slot, 0u);
      }
      write_int_ep_addr_ctrl(slot_idx, 0u);
      dpram_.int_ep_ctrl[slot_idx].ctrl = 0u;
      dpram_.int_ep_buffer_ctrl[slot_idx].ctrl = 0u;
      usb_.buff_status.clear_flags_mask(slot_buf_pair);
      slot = {};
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
      handle_stall(sink, epx_completed_this_irq);
    }

    // 3. Buffer completion interrupts (EPX bits 0..1, Interrupt EPs 1..15 bits 2..31).
    if ((status & UsbRegs::Ints::BuffStatus::shifted_mask) != 0u) {
      handle_buff_status(sink, epx_completed_this_irq);
    }

    // 4. Transaction complete (used for 8-byte SETUP packet completion on EPX).
    if ((status & UsbRegs::Ints::TransComplete::shifted_mask) != 0u) {
      handle_trans_complete(sink, epx_completed_this_irq);
    }

    // 5. RX timeout / data-sequence errors, then the deadline of an error that could not be pinned on EPX yet.
    handle_errors(sink, status, epx_completed_this_irq);

    // 6. Remote wakeup resume signaling from attached device.
    if ((status & UsbRegs::Ints::HostResume::shifted_mask) != 0u) {
      usb_.sie_status.template clear_flags<typename UsbRegs::SieStatus::Resume>();
      sink.on_resume();
    }
  }

  // Diagnostics / host-test inspection helpers.
  [[nodiscard]] const UsbHostEndpointState& epx_state() const noexcept { return epx_; }

  [[nodiscard]] const UsbHostEndpointState& interrupt_endpoint_state(std::size_t slot_idx) const noexcept {
    return int_eps_[slot_idx];
  }

  [[nodiscard]] std::size_t active_interrupt_endpoint_count() const noexcept {
    auto count = std::size_t{0u};
    for (const auto& slot : int_eps_) {
      if (slot.configured) {
        ++count;
      }
    }
    return count;
  }

  [[nodiscard]] std::uint32_t chip_revision() const noexcept {
    return sysinfo_.chip_id.template read<typename SysinfoRegs::ChipId::Revision>();
  }

 private:
  static constexpr std::uint32_t kEpxBuffMask = 0x3u;
  static constexpr std::uint32_t kEpxErrorFrames = 50u;  // 50 ms: longer than any healthy control stage
  static constexpr std::uint32_t kFrameMask = 0x7ffu;

  [[nodiscard]] static constexpr std::uint32_t int_ep_buff_pair_mask(std::size_t slot_idx) noexcept {
    return std::uint32_t{0x3u} << ((slot_idx + 1u) * 2u);
  }

  // EP0's max packet size is the device's own (8 until its descriptor says otherwise): a hub and a keyboard on the
  // same host need different values for the same EPX.
  [[nodiscard]] std::uint16_t ep0_max_packet_size(std::uint8_t dev_addr) const noexcept {
    const auto mps = ep0_mps_[dev_addr & 0x7fu];
    return mps != 0u ? std::uint16_t{mps} : std::uint16_t{8u};
  }

  [[nodiscard]] UsbHostSpeed decode_live_speed() const noexcept {
    const auto raw = usb_.sie_status.template read<typename UsbRegs::SieStatus::Speed>();
    if (raw == 1u) {
      return UsbHostSpeed::Low;
    }
    if (raw == 2u) {
      return UsbHostSpeed::Full;
    }
    return UsbHostSpeed::Disconnected;
  }

  [[nodiscard]] std::uint32_t dpram_offset(const std::uint8_t* ptr) const noexcept {
    const auto* base = reinterpret_cast<const std::uint8_t*>(&dpram_);
    return static_cast<std::uint32_t>(ptr - base);
  }

  bool open_ep0(std::uint8_t dev_addr, std::uint8_t ep_addr, std::uint16_t max_packet_size,
                UsbTransferType type) noexcept {
    if (type != UsbTransferType::Control) {
      return false;
    }
    ep0_mps_[dev_addr & 0x7fu] = static_cast<std::uint8_t>(max_packet_size);
    if (!epx_.active) {  // opening EP0 of another device must not disturb a control transfer that is in flight
      configure_epx(dev_addr, ep_addr, max_packet_size);
    }
    return true;
  }

  // Readies EPX for a DATA or STATUS transfer. Control endpoint EP0 flips direction between SETUP (0x00), DATA
  // (0x00/0x80), and STATUS (0x80/0x00). Per USB 2.0 §8.5.3, each direction flip resets the expected data toggle to
  // DATA1.
  void turn_epx(std::uint8_t dev_addr, std::uint8_t ep_addr) noexcept {
    if (ep_addr != epx_.ep_addr || dev_addr != epx_.dev_addr) {
      configure_epx(dev_addr, ep_addr, ep0_max_packet_size(dev_addr));
    }
    epx_.sending_setup = false;
    clear_epx_error();
  }

  void start_epx(std::uint8_t dev_addr, std::uint8_t ep_addr, bool need_preamble) noexcept {
    usb_.addr_endp.write(UsbRegs::AddrEndp::Address::value(dev_addr & 0x7fu),
                         UsbRegs::AddrEndp::Endpoint::value(detail::usb_ep_num(ep_addr) & 0x0fu));

    const auto dir_bit =
        epx_.rx ? UsbRegs::SieCtrl::ReceiveData::shifted_mask : UsbRegs::SieCtrl::SendData::shifted_mask;
    const auto flags =
        sie_ctrl_base_ | dir_bit | (need_preamble ? UsbRegs::SieCtrl::PreambleEn::shifted_mask : std::uint32_t{0u});
    usb_.sie_ctrl.write_raw(flags);
    detail::usb_buf_ctrl_delay();
    usb_.sie_ctrl.write_raw(flags | UsbRegs::SieCtrl::StartTrans::shifted_mask);
  }

  [[nodiscard]] static std::uint32_t int_ep_address(std::uint8_t dev_addr, std::uint8_t ep_addr,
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

  void write_int_ep_addr_ctrl(std::size_t slot_idx, std::uint32_t val) noexcept {
    switch (slot_idx) {
      case 0u:
        usb_.addr_endp1.write_raw(val);
        break;
      case 1u:
        usb_.addr_endp2.write_raw(val);
        break;
      case 2u:
        usb_.addr_endp3.write_raw(val);
        break;
      case 3u:
        usb_.addr_endp4.write_raw(val);
        break;
      case 4u:
        usb_.addr_endp5.write_raw(val);
        break;
      case 5u:
        usb_.addr_endp6.write_raw(val);
        break;
      case 6u:
        usb_.addr_endp7.write_raw(val);
        break;
      case 7u:
        usb_.addr_endp8.write_raw(val);
        break;
      case 8u:
        usb_.addr_endp9.write_raw(val);
        break;
      case 9u:
        usb_.addr_endp10.write_raw(val);
        break;
      case 10u:
        usb_.addr_endp11.write_raw(val);
        break;
      case 11u:
        usb_.addr_endp12.write_raw(val);
        break;
      case 12u:
        usb_.addr_endp13.write_raw(val);
        break;
      case 13u:
        usb_.addr_endp14.write_raw(val);
        break;
      case 14u:
        usb_.addr_endp15.write_raw(val);
        break;
      default:
        break;
    }
  }

  [[nodiscard]] std::size_t find_int_ep_index(std::uint8_t dev_addr, std::uint8_t ep_addr) const noexcept {
    for (auto i = std::size_t{0u}; i < kUsbHostInterruptEndpoints; ++i) {
      if (int_eps_[i].configured && int_eps_[i].dev_addr == dev_addr && int_eps_[i].ep_addr == ep_addr) {
        return i;
      }
    }
    return kUsbHostInterruptEndpoints;
  }

  [[nodiscard]] UsbHostEndpointState* find_endpoint(std::uint8_t dev_addr, std::uint8_t ep_addr) noexcept {
    if (detail::usb_ep_num(ep_addr) == 0u) {
      return &epx_;
    }
    const auto idx = find_int_ep_index(dev_addr, ep_addr);
    return (idx < kUsbHostInterruptEndpoints) ? &int_eps_[idx] : nullptr;
  }

  void configure_epx(std::uint8_t dev_addr, std::uint8_t ep_addr, std::uint16_t max_packet_size) noexcept {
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
    dpram_.epx_ctrl =
        usb_bits::kEpCtrlEnable | usb_bits::kEpCtrlInterruptPerBuf | type_bits | dpram_offset(epx_.hw_data_buf);
  }

  void reset_transfer(UsbHostEndpointState& ep) noexcept {
    if (&ep == &epx_) {
      clear_epx_error();  // however EPX ended (done, stalled, aborted), nothing waits for a deadline any more
    }
    ep.active = false;
    ep.sending_setup = false;
    ep.remaining_len = 0u;
    ep.xferred_len = 0u;
    ep.user_buf = nullptr;
  }

  [[nodiscard]] static bool is_buffer_armed(const UsbHostEndpointState& ep) noexcept {
    if (ep.buffer_control == nullptr) {
      return false;
    }
    return (*ep.buffer_control & (usb_bits::kBufCtrlAvail | (usb_bits::kBufCtrlAvail << 16u))) != 0u;
  }

  // Takes a buffer away from the hardware. EP_ABORT / EP_ABORT_DONE are device-mode only (the SVD says so), so in host
  // mode there is nothing to wait for and nothing that could spin forever: EPX is stopped with SIE_CTRL.STOP_TRANS
  // first, an interrupt slot is disabled in INT_EP_CTRL first (both done by the callers), and then the buffer control
  // word is rewritten without AVAILABLE.
  void abort_buffer_hardware(UsbHostEndpointState& ep, std::uint32_t post_abort_buf_ctrl) noexcept {
    if (ep.buffer_control == nullptr) {
      return;
    }
    *ep.buffer_control = post_abort_buf_ctrl;
  }

  // RX_TIMEOUT and DATA_SEQ_ERROR are SIE-wide flags that do not say which endpoint they came from. With nothing else
  // armed they are EPX's and fail it at once. With an interrupt slot polling (a keyboard, a hub) the error may be the
  // slot's, and the SIE does not necessarily repeat an EPX error, so counting errors could wait forever: instead the
  // first error starts a deadline of kEpxErrorFrames frames (ms) and EPX is failed when it passes without EPX making
  // any progress. TinyUSB has no control-transfer timeout of its own, so without this a device that never answers a
  // control request would hold EPX (and every later control transfer, a hub's port status included) until unplugged.
  // The SOF interrupt is on only while such a deadline runs.
  [[nodiscard]] bool epx_error_is_epxs() noexcept {
    auto slot_armed = false;
    for (const auto& slot : int_eps_) {
      slot_armed = slot_armed || (slot.configured && slot.active);
    }
    if (!slot_armed) {
      return true;
    }
    if (!epx_error_pending_) {
      epx_error_pending_ = true;
      epx_error_frame_ = static_cast<std::uint16_t>(frame_number());
      usb_.inte.template set<typename UsbRegs::Inte::HostSof>();
    }
    return false;
  }

  void clear_epx_error() noexcept {
    if (epx_error_pending_) {
      epx_error_pending_ = false;
      usb_.inte.template clear<typename UsbRegs::Inte::HostSof>();
    }
  }

  void abort_epx_hardware() noexcept {
    usb_.sie_ctrl.write_raw(sie_ctrl_base_ | UsbRegs::SieCtrl::StopTrans::shifted_mask);
    abort_buffer_hardware(epx_, usb_bits::kBufCtrlSel);
    clear_epx_error();
    usb_.buff_status.clear_flags_mask(kEpxBuffMask);
    reset_transfer(epx_);
  }

  void write_buf_ctrl(UsbHostEndpointState& ep, std::uint32_t value) noexcept {
    if ((value & (usb_bits::kBufCtrlAvail | (usb_bits::kBufCtrlAvail << 16u))) != 0u) {
      *ep.buffer_control = value & ~(usb_bits::kBufCtrlAvail | (usb_bits::kBufCtrlAvail << 16u));
      detail::usb_buf_ctrl_delay();
    }
    *ep.buffer_control = value;
  }

  std::uint32_t prepare_buffer(UsbHostEndpointState& ep, std::uint8_t buf_id) noexcept {
    const auto buf_len = (ep.remaining_len < ep.max_packet_size) ? ep.remaining_len : ep.max_packet_size;
    ep.remaining_len = static_cast<std::uint16_t>(ep.remaining_len - buf_len);

    auto buf_ctrl = static_cast<std::uint32_t>(buf_len) | usb_bits::kBufCtrlAvail;
    if (ep.next_pid != 0u) {
      buf_ctrl |= usb_bits::kBufCtrlData1Pid;
    }
    ep.next_pid ^= 1u;

    if (!ep.rx) {
      if (buf_len > 0u && ep.user_buf != nullptr) {
        detail::usb_byte_copy(ep.hw_data_buf + static_cast<std::size_t>(buf_id) * 64u, ep.user_buf, buf_len);
        ep.user_buf += buf_len;
      }
      buf_ctrl |= usb_bits::kBufCtrlFull;
    }

    if (ep.remaining_len == 0u) {
      buf_ctrl |= usb_bits::kBufCtrlLast;
    }

    if (buf_id != 0u) {
      buf_ctrl <<= 16u;
    }
    return buf_ctrl;
  }

  void start_next_buffer(UsbHostEndpointState& ep) noexcept {
    auto buf_ctrl = prepare_buffer(ep, 0u) | usb_bits::kBufCtrlSel;

    // Double-buffer only EPX Host OUT transfers; keep Host IN single-buffered so short packets
    // never leave buffer 1 stranded, and keep interrupt slots single-buffered per RP2040 hardware.
    const auto allow_double_buf = (&ep == &epx_) && !ep.rx;

    if (ep.endpoint_control != nullptr) {
      auto ep_ctrl = *ep.endpoint_control;
      if (ep.remaining_len > 0u && allow_double_buf) {
        buf_ctrl |= prepare_buffer(ep, 1u);
        ep_ctrl &= ~usb_bits::kEpCtrlInterruptPerBuf;
        ep_ctrl |= usb_bits::kEpCtrlDoubleBuffered | usb_bits::kEpCtrlInterruptPerDoubleBuf;
      } else {
        ep_ctrl &= ~(usb_bits::kEpCtrlDoubleBuffered | usb_bits::kEpCtrlInterruptPerDoubleBuf);
        ep_ctrl |= usb_bits::kEpCtrlInterruptPerBuf;
      }
      *ep.endpoint_control = ep_ctrl;
    }

    write_buf_ctrl(ep, buf_ctrl);
  }

  std::uint16_t sync_buffer(UsbHostEndpointState& ep, std::uint8_t buf_id) noexcept {
    auto buf_ctrl = *ep.buffer_control;
    if (buf_id != 0u) {
      buf_ctrl >>= 16u;
    }
    const auto xferred = static_cast<std::uint16_t>(buf_ctrl & usb_bits::kBufCtrlLenMask);

    if (!ep.rx) {
      ep.xferred_len = static_cast<std::uint16_t>(ep.xferred_len + xferred);
    } else {
      if (xferred > 0u && ep.user_buf != nullptr) {
        detail::usb_byte_copy(ep.user_buf, ep.hw_data_buf + static_cast<std::size_t>(buf_id) * 64u, xferred);
        ep.user_buf += xferred;
      }
      ep.xferred_len = static_cast<std::uint16_t>(ep.xferred_len + xferred);
    }

    if (xferred < ep.max_packet_size) {
      ep.remaining_len = 0u;  // Short packet terminates transfer early.
    }
    return xferred;
  }

  bool continue_transfer(UsbHostEndpointState& ep) noexcept {
    if (!ep.active) {
      return false;
    }

    const auto buf0_bytes = sync_buffer(ep, 0u);
    if (ep.endpoint_control != nullptr && ((*ep.endpoint_control & usb_bits::kEpCtrlDoubleBuffered) != 0u)) {
      if (buf0_bytes == ep.max_packet_size) {
        (void)sync_buffer(ep, 1u);
      }
    }

    if (ep.remaining_len == 0u) {
      return true;
    }

    start_next_buffer(ep);
    return false;
  }

  // The slot of (dev_addr, ep_addr), else the first free one; kUsbHostInterruptEndpoints if there is none.
  [[nodiscard]] std::size_t find_or_choose_int_ep(std::uint8_t dev_addr, std::uint8_t ep_addr) const noexcept {
    const auto known = find_int_ep_index(dev_addr, ep_addr);
    if (known != kUsbHostInterruptEndpoints) {
      return known;
    }
    auto free = std::size_t{0u};
    while (free < kUsbHostInterruptEndpoints && int_eps_[free].configured) {
      ++free;
    }
    return free;
  }

  // Ends the transfer of `ep` and reports it.
  template <typename EventSink>
  void complete_transfer(EventSink& sink, UsbHostEndpointState& ep, UsbHostXferResult result) noexcept {
    const auto dev_addr = ep.dev_addr;
    const auto ep_addr = ep.ep_addr;
    const auto xferred = ep.xferred_len;
    reset_transfer(ep);
    sink.on_xfer_complete(dev_addr, ep_addr, xferred, result);
  }

  // The parts of handle_irq(). `epx_completed_this_irq` keeps two of them from ending the same EPX transfer.

  template <typename EventSink>
  void handle_connection_change(EventSink& sink, bool& epx_completed_this_irq) noexcept {
    // Read SIE_STATUS.SPEED BEFORE clearing RW1C flags so host simulation and real silicon behave identically.
    const auto speed = decode_live_speed();
    usb_.sie_status.clear_flags_mask(UsbRegs::SieStatus::Speed::shifted_mask);

    if (speed != UsbHostSpeed::Disconnected) {
      port_sm_.on_attach(speed);
      sink.on_device_attach(speed);
      return;
    }
    port_sm_.on_detach();
    if (epx_.active) {
      abort_epx_hardware();
      epx_completed_this_irq = true;
    }
    sink.on_device_remove();
  }

  // A STALL on an interrupt endpoint is not reported: EP_STATUS_STALL_NAK exists in device mode only and the host
  // controller does not say which slot was stalled. Such a transfer stays pending (TinyUSB 0.18 has no timeout for
  // it either) until the endpoint is aborted, the device is closed, or it is unplugged.
  template <typename EventSink>
  void handle_stall(EventSink& sink, bool& epx_completed_this_irq) noexcept {
    usb_.sie_status.template clear_flags<typename UsbRegs::SieStatus::StallRec>();
    if (!epx_.active) {
      return;
    }
    usb_.buff_status.clear_flags_mask(kEpxBuffMask);
    usb_.sie_status.template clear_flags<typename UsbRegs::SieStatus::TransComplete>();
    dpram_.epx_buf_ctrl = 0u;
    epx_completed_this_irq = true;
    complete_transfer(sink, epx_, UsbHostXferResult::Stalled);
  }

  template <typename EventSink>
  void handle_trans_complete(EventSink& sink, bool& epx_completed_this_irq) noexcept {
    usb_.sie_status.template clear_flags<typename UsbRegs::SieStatus::TransComplete>();
    const auto send_setup_set = (usb_.sie_ctrl.read() & UsbRegs::SieCtrl::SendSetup::shifted_mask) != 0u;
    if (!epx_completed_this_irq && epx_.active && (epx_.sending_setup || send_setup_set)) {
      const auto dev_addr = epx_.dev_addr;
      reset_transfer(epx_);
      epx_completed_this_irq = true;
      sink.on_xfer_complete(dev_addr, 0x00u, 8u, UsbHostXferResult::Success);
    }
  }

  // The flags are SIE-wide: they do not say which endpoint they belong to (see epx_error_is_epxs()).
  template <typename EventSink>
  void handle_errors(EventSink& sink, std::uint32_t status, bool& epx_completed_this_irq) noexcept {
    const auto rx_timeout = (status & UsbRegs::Ints::ErrorRxTimeout::shifted_mask) != 0u;
    const auto data_seq = (status & UsbRegs::Ints::ErrorDataSeq::shifted_mask) != 0u;
    if (rx_timeout) {
      usb_.sie_status.template clear_flags<typename UsbRegs::SieStatus::RxTimeout>();
    }
    if (data_seq) {
      usb_.sie_status.template clear_flags<typename UsbRegs::SieStatus::DataSeqError>();
    }
    if (epx_has_failed(status, rx_timeout || data_seq, epx_completed_this_irq)) {
      const auto dev_addr = epx_.dev_addr;
      const auto ep_addr = epx_.ep_addr;
      const auto xferred = epx_.xferred_len;
      abort_epx_hardware();
      epx_completed_this_irq = true;
      sink.on_xfer_complete(dev_addr, ep_addr, xferred,
                            (rx_timeout || !data_seq) ? UsbHostXferResult::Timeout : UsbHostXferResult::Failed);
    }
  }

  // Both are always asked: the first may start the deadline that the second looks at.
  [[nodiscard]] bool epx_has_failed(std::uint32_t status, bool has_error, bool epx_completed_this_irq) noexcept {
    auto failed = false;
    if (has_error && !epx_completed_this_irq && epx_.active) {
      failed = epx_error_is_epxs();
    }
    if ((epx_error_pending_ || (status & UsbRegs::Ints::HostSof::shifted_mask) != 0u) &&
        epx_deadline_passed(epx_completed_this_irq)) {
      failed = true;
    }
    return failed;
  }

  // Reading SOF_RD acknowledges the SOF interrupt, so it is read whenever that interrupt fired: one that nobody
  // acknowledges would re-enter the handler forever and starve the stack.
  [[nodiscard]] bool epx_deadline_passed(bool epx_completed_this_irq) noexcept {
    const auto elapsed = (frame_number() - epx_error_frame_) & kFrameMask;
    if (!epx_error_pending_ || !epx_.active) {
      clear_epx_error();  // nothing is waiting for a deadline any more (or a stray SOF is switched off)
      usb_.inte.template clear<typename UsbRegs::Inte::HostSof>();
      return false;
    }
    return !epx_completed_this_irq && elapsed >= kEpxErrorFrames;
  }

  template <typename EventSink>
  void advance_slot(EventSink& sink, UsbHostEndpointState& slot) noexcept {
    if (slot.configured && continue_transfer(slot)) {
      complete_transfer(sink, slot, UsbHostXferResult::Success);
    }
  }

  template <typename EventSink>
  void handle_buff_status(EventSink& sink, bool& epx_completed_this_irq) noexcept {
    auto remaining = usb_.buff_status.read();

    // 1. Check EPX (bits 0..1).
    if ((remaining & kEpxBuffMask) != 0u) {
      const auto epx_bits = remaining & kEpxBuffMask;
      remaining &= ~kEpxBuffMask;
      usb_.buff_status.clear_flags_mask(epx_bits);
      clear_epx_error();  // EPX moved: whatever timed out before was not it

      if (!epx_completed_this_irq && continue_transfer(epx_)) {
        epx_completed_this_irq = true;
        complete_transfer(sink, epx_, UsbHostXferResult::Success);
      }
    }

    // 2. Check hardware interrupt/async endpoints (slots 0..14 -> bits 2..31).
    for (auto slot_idx = std::size_t{0u}; slot_idx < kUsbHostInterruptEndpoints && remaining != 0u; ++slot_idx) {
      for (auto dir_bit = std::size_t{0u}; dir_bit < 2u; ++dir_bit) {
        const auto bit = std::uint32_t{1u} << (((slot_idx + 1u) * 2u) + dir_bit);
        if ((remaining & bit) != 0u) {
          remaining &= ~bit;
          usb_.buff_status.clear_flags_mask(bit);

          advance_slot(sink, int_eps_[slot_idx]);
        }
      }
    }

    // Clear any stray unhandled bits cleanly instead of panicking.
    if (remaining != 0u) {
      usb_.buff_status.clear_flags_mask(remaining);
    }
  }

  UsbRegs& usb_;
  UsbHostDpram& dpram_;
  ResetsRegs& resets_;
  SysinfoRegs& sysinfo_;

  UsbHostPortSm port_sm_{};
  UsbHostEndpointState epx_{};
  std::array<UsbHostEndpointState, kUsbHostInterruptEndpoints> int_eps_{};
  std::uint32_t sie_ctrl_base_ = 0u;
  bool epx_error_pending_ = false;  // an EPX-or-slot error is waiting for its deadline
  std::uint16_t epx_error_frame_ = 0u;
  std::array<std::uint8_t, 128> ep0_mps_{};  // per device address, 0 = not known yet
};

}  // namespace rp2040::hal

#endif
