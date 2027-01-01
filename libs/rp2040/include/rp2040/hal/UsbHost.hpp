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

namespace detail {

// Where `ptr` lies in the DPRAM, as the endpoint control words want it.
[[nodiscard]] inline std::uint32_t usb_host_dpram_offset(const UsbHostDpram& dpram, const std::uint8_t* ptr) noexcept {
  return static_cast<std::uint32_t>(ptr - reinterpret_cast<const std::uint8_t*>(&dpram));
}

}  // namespace detail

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

// The root-hub port: its lifecycle, and the speed of what is plugged into it.
template <typename AtomicOps>
class UsbHostPort {
 public:
  using UsbRegs = regs::svd::Usb<AtomicOps>;

  explicit UsbHostPort(UsbRegs& usb_regs) noexcept : usb_(usb_regs) {}

  void reset() noexcept { sm_.reset(); }
  void on_reset_begin() noexcept { sm_.on_reset_begin(); }
  void on_reset_end() noexcept { sm_.on_reset_end(); }

  [[nodiscard]] UsbHostPortState state() const noexcept { return sm_.state(); }

  [[nodiscard]] UsbHostSpeed speed() const noexcept {
    if (sm_.connected()) {
      return sm_.speed();
    }
    return decode_live_speed();
  }

  // Acknowledges HOST_CONN_DIS. Returns the speed of the device that is there now, Disconnected if there is none.
  UsbHostSpeed take_connection_change() noexcept {
    // Read SIE_STATUS.SPEED BEFORE clearing RW1C flags so host simulation and real silicon behave identically.
    const auto speed = decode_live_speed();
    usb_.sie_status.clear_flags_mask(UsbRegs::SieStatus::Speed::shifted_mask);

    if (speed != UsbHostSpeed::Disconnected) {
      sm_.on_attach(speed);
    } else {
      sm_.on_detach();
    }
    return speed;
  }

 private:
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

  UsbRegs& usb_;
  UsbHostPortSm sm_{};
};

// EPX, the one endpoint that carries the control transfers of every device: its SETUP, DATA and STATUS stages, each
// device's EP0 packet size, and the deadline of an error that may not be its own.
template <typename AtomicOps>
class UsbHostControlEndpoint {
 public:
  using UsbRegs = regs::svd::Usb<AtomicOps>;

  static constexpr std::uint32_t kBuffMask = 0x3u;  // its bits in BUFF_STATUS

  UsbHostControlEndpoint(UsbRegs& usb_regs, UsbHostDpram& dpram, UsbHostSie<AtomicOps>& sie) noexcept
      : usb_(usb_regs), dpram_(dpram), sie_(sie) {}

  void init() noexcept {
    epx_ = {};
    ep0_mps_ = {};
    error_pending_ = false;
  }

  void deinit() noexcept {
    dpram_.epx_ctrl = 0u;
    dpram_.epx_buf_ctrl = 0u;
    epx_ = {};
    error_pending_ = false;
  }

  [[nodiscard]] const UsbHostEndpointState& state() const noexcept { return epx_; }

  bool open(std::uint8_t dev_addr, std::uint8_t ep_addr, std::uint16_t max_packet_size, UsbTransferType type) noexcept {
    if (type != UsbTransferType::Control) {
      return false;
    }
    ep0_mps_[dev_addr & 0x7fu] = static_cast<std::uint8_t>(max_packet_size);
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

    configure(dev_addr, 0x00u, max_packet_size_of(dev_addr));
    epx_.remaining_len = 8u;
    epx_.xferred_len = 0u;
    epx_.user_buf = nullptr;
    clear_error();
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
    ep0_mps_[dev_addr & 0x7fu] = 0u;  // the address may be given to another device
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
    clear_error();  // EPX moved: whatever timed out before was not it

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
      clear_error();
      epx_.reset_transfer();
      completed_this_irq = true;
      sink.on_xfer_complete(dev_addr, 0x00u, 8u, UsbHostXferResult::Success);
    }
  }

  // The flags are SIE-wide: they do not say which endpoint they belong to (see error_is_epxs()).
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
  static constexpr std::uint32_t kErrorFrames = 50u;  // 50 ms: longer than any healthy control stage
  static constexpr std::uint32_t kFrameMask = 0x7ffu;

  // EP0's max packet size is the device's own (8 until its descriptor says otherwise): a hub and a keyboard on the
  // same host need different values for the same EPX.
  [[nodiscard]] std::uint16_t max_packet_size_of(std::uint8_t dev_addr) const noexcept {
    const auto mps = ep0_mps_[dev_addr & 0x7fu];
    return mps != 0u ? std::uint16_t{mps} : std::uint16_t{8u};
  }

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
      configure(dev_addr, ep_addr, max_packet_size_of(dev_addr));
    }
    epx_.sending_setup = false;
    clear_error();
  }

  void abort_hardware() noexcept {
    sie_.stop_transaction();
    epx_.abort_buffer_hardware(usb_bits::kBufCtrlSel);
    clear_error();
    usb_.buff_status.clear_flags_mask(kBuffMask);
    epx_.reset_transfer();
  }

  template <typename EventSink>
  void complete_transfer(EventSink& sink, UsbHostXferResult result) noexcept {
    clear_error();  // EPX is done: nothing waits for its deadline any more
    epx_.complete_transfer(sink, result);
  }

  // RX_TIMEOUT and DATA_SEQ_ERROR are SIE-wide flags that do not say which endpoint they came from. With nothing else
  // armed they are EPX's and fail it at once. With an interrupt slot polling (a keyboard, a hub) the error may be the
  // slot's, and the SIE does not necessarily repeat an EPX error, so counting errors could wait forever: instead the
  // first error starts a deadline of kErrorFrames frames (ms) and EPX is failed when it passes without EPX making
  // any progress. TinyUSB has no control-transfer timeout of its own, so without this a device that never answers a
  // control request would hold EPX (and every later control transfer, a hub's port status included) until unplugged.
  // The SOF interrupt is on only while such a deadline runs.
  [[nodiscard]] bool error_is_epxs(bool slot_active) noexcept {
    if (!slot_active) {
      return true;
    }
    if (!error_pending_) {
      error_pending_ = true;
      error_frame_ = static_cast<std::uint16_t>(sie_.frame_number());
      usb_.inte.template set<typename UsbRegs::Inte::HostSof>();
    }
    return false;
  }

  void clear_error() noexcept {
    if (error_pending_) {
      error_pending_ = false;
      usb_.inte.template clear<typename UsbRegs::Inte::HostSof>();
    }
  }

  // Both are always asked: the first may start the deadline that the second looks at.
  [[nodiscard]] bool has_failed(std::uint32_t status, bool has_error, bool slot_active,
                                bool completed_this_irq) noexcept {
    auto failed = has_error && error_is_epxs(slot_active);
    if ((error_pending_ || (status & UsbRegs::Ints::HostSof::shifted_mask) != 0u) &&
        deadline_passed(completed_this_irq)) {
      failed = true;
    }
    return failed;
  }

  // Reading SOF_RD acknowledges the SOF interrupt, so it is read whenever that interrupt fired: one that nobody
  // acknowledges would re-enter the handler forever and starve the stack.
  [[nodiscard]] bool deadline_passed(bool completed_this_irq) noexcept {
    const auto elapsed = (sie_.frame_number() - error_frame_) & kFrameMask;
    if (!error_pending_ || !epx_.active) {
      clear_error();  // nothing is waiting for a deadline any more (or a stray SOF is switched off)
      usb_.inte.template clear<typename UsbRegs::Inte::HostSof>();
      return false;
    }
    return !completed_this_irq && elapsed >= kErrorFrames;
  }

  UsbRegs& usb_;
  UsbHostDpram& dpram_;
  UsbHostSie<AtomicOps>& sie_;

  UsbHostEndpoint epx_{};
  bool error_pending_ = false;  // an EPX-or-slot error is waiting for its deadline
  std::uint16_t error_frame_ = 0u;
  std::array<std::uint8_t, 128> ep0_mps_{};  // per device address, 0 = not known yet
};

// The 15 interrupt/async endpoint slots that the hardware polls by itself: which endpoint has which, and their
// ADDR_ENDPn, INT_EP_CTRL and BUFF_STATUS bits.
template <typename AtomicOps>
class UsbHostInterruptSlots {
 public:
  using UsbRegs = regs::svd::Usb<AtomicOps>;

  UsbHostInterruptSlots(UsbRegs& usb_regs, UsbHostDpram& dpram) noexcept : usb_(usb_regs), dpram_(dpram) {}

  // The DPRAM was zeroed before, so its control words need no write.
  void init() noexcept {
    for (auto i = std::size_t{0u}; i < kUsbHostInterruptEndpoints; ++i) {
      slots_[i] = {};
      write_addr_ctrl(i, 0u);
    }
  }

  void deinit() noexcept {
    for (auto i = std::size_t{0u}; i < kUsbHostInterruptEndpoints; ++i) {
      slots_[i] = {};
      clear_control_words(i);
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
    const auto slot_idx = find_or_choose(dev_addr, ep_addr);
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
    slot.endpoint_control = &dpram_.int_ep_ctrl[slot_idx].ctrl;
    slot.buffer_control = &dpram_.int_ep_buffer_ctrl[slot_idx].ctrl;
    slot.hw_data_buf = &dpram_.epx_data[64u * (slot_idx + 2u)];

    const auto interval_bits = (interval_ms > 0u) ? ((std::min<std::uint32_t>(interval_ms, 1024u) - 1u)
                                                     << usb_bits::kEpCtrlHostInterruptIntervalShift)
                                                  : std::uint32_t{0u};
    const auto type_bits = static_cast<std::uint32_t>(type) << usb_bits::kEpCtrlBufferTypeShift;
    *slot.endpoint_control = usb_bits::kEpCtrlEnable | usb_bits::kEpCtrlInterruptPerBuf | type_bits | interval_bits |
                             detail::usb_host_dpram_offset(dpram_, slot.hw_data_buf);
    *slot.buffer_control = 0u;

    write_addr_ctrl(slot_idx, address_word(dev_addr, ep_addr, need_preamble));

    usb_.int_ep_ctrl.set_mask(enable_bit(slot_idx));
    return true;
  }

  bool start_transfer(std::uint8_t dev_addr, std::uint8_t ep_addr, std::uint8_t* buffer,
                      std::uint16_t total_len) noexcept {
    const auto slot_idx = find(dev_addr, ep_addr);
    if (slot_idx == kUsbHostInterruptEndpoints || slots_[slot_idx].active) {
      return false;
    }
    slots_[slot_idx].start_transfer(buffer, total_len);
    return true;
  }

  // Returns false if no transfer is active.
  bool abort_transfer(std::uint8_t dev_addr, std::uint8_t ep_addr) noexcept {
    const auto slot_idx = find(dev_addr, ep_addr);
    if (slot_idx == kUsbHostInterruptEndpoints || !slots_[slot_idx].active) {
      return false;
    }
    abort_slot(slot_idx);
    return true;
  }

  bool clear_stall(std::uint8_t dev_addr, std::uint8_t ep_addr) noexcept {
    const auto slot_idx = find(dev_addr, ep_addr);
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

      usb_.int_ep_ctrl.clear_mask(enable_bit(slot_idx));
      if (slot.is_buffer_armed()) {
        slot.abort_buffer_hardware(0u);
      }
      clear_control_words(slot_idx);
      usb_.buff_status.clear_flags_mask(buff_pair_mask(slot_idx));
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
          usb_.buff_status.clear_flags_mask(bit);

          advance_slot(sink, slots_[slot_idx]);
        }
      }
    }

    // Clear any stray unhandled bits cleanly instead of panicking.
    if (remaining != 0u) {
      usb_.buff_status.clear_flags_mask(remaining);
    }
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

  void clear_control_words(std::size_t slot_idx) noexcept {
    write_addr_ctrl(slot_idx, 0u);
    dpram_.int_ep_ctrl[slot_idx].ctrl = 0u;
    dpram_.int_ep_buffer_ctrl[slot_idx].ctrl = 0u;
  }

  // The slot of (dev_addr, ep_addr); kUsbHostInterruptEndpoints if there is none.
  [[nodiscard]] std::size_t find(std::uint8_t dev_addr, std::uint8_t ep_addr) const noexcept {
    for (auto i = std::size_t{0u}; i < kUsbHostInterruptEndpoints; ++i) {
      if (slots_[i].configured && slots_[i].dev_addr == dev_addr && slots_[i].ep_addr == ep_addr) {
        return i;
      }
    }
    return kUsbHostInterruptEndpoints;
  }

  // The slot of (dev_addr, ep_addr), else the first free one; kUsbHostInterruptEndpoints if there is none.
  [[nodiscard]] std::size_t find_or_choose(std::uint8_t dev_addr, std::uint8_t ep_addr) const noexcept {
    const auto known = find(dev_addr, ep_addr);
    if (known != kUsbHostInterruptEndpoints) {
      return known;
    }
    auto free = std::size_t{0u};
    while (free < kUsbHostInterruptEndpoints && slots_[free].configured) {
      ++free;
    }
    return free;
  }

  void abort_slot(std::size_t slot_idx) noexcept {
    auto& slot = slots_[slot_idx];
    usb_.int_ep_ctrl.clear_mask(enable_bit(slot_idx));
    slot.abort_buffer_hardware(usb_bits::kBufCtrlSel);
    usb_.buff_status.clear_flags_mask(buff_pair_mask(slot_idx));
    slot.reset_transfer();
    usb_.int_ep_ctrl.set_mask(enable_bit(slot_idx));
  }

  template <typename EventSink>
  void advance_slot(EventSink& sink, UsbHostEndpoint& slot) noexcept {
    if (slot.configured && slot.continue_transfer()) {
      slot.complete_transfer(sink, UsbHostXferResult::Success);
    }
  }

  UsbRegs& usb_;
  UsbHostDpram& dpram_;
  std::array<UsbHostEndpoint, kUsbHostInterruptEndpoints> slots_{};
};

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
