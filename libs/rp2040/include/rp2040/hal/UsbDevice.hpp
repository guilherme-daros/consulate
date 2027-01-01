#ifndef CONSULATE_RP2040_HAL_USB_DEVICE_HPP
#define CONSULATE_RP2040_HAL_USB_DEVICE_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "rp2040/AddressMap.hpp"
#include "rp2040/AtomicOps.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/regs/svd/Sysinfo.hpp"
#include "rp2040/regs/svd/Usb.hpp"
#include "rp2040/regs/svd/UsbDeviceDpram.hpp"
#include "rp2040/regs/types/Resets.hpp"

// Pure C++23 RP2040 USB Full-Speed Device Controller Driver (DCD) HAL.
// Built directly on SVD-generated rp2040::regs::svd::Usb (0x50110000) and the
// 4 KB USB Device DPRAM (0x50100000), with zero pico-sdk dependency.
//
// Designed to drive upstream TinyUSB (via libs/rp2040/usb/TinyUsbDcd.cpp) or
// host unit tests via simulated MMIO registers and a 4 KB UsbDpram buffer.

namespace rp2040::hal {

inline constexpr std::size_t kUsbMaxEndpoints = 16u;
inline constexpr std::size_t kUsbDpramSize = 4096u;
inline constexpr std::size_t kUsbDpramEpxOffset = 0x0180u;
inline constexpr std::size_t kUsbDpramEpxSize = kUsbDpramSize - kUsbDpramEpxOffset;

// Endpoint transfer types matching USB 2.0 bmAttributes[1:0] and RP2040 EP_CTRL[27:26].
enum class UsbTransferType : std::uint8_t {
  Control = 0u,
  Isochronous = 1u,
  Bulk = 2u,
  Interrupt = 3u,
};

enum class UsbDirection : std::uint8_t {
  Out = 0u,
  In = 1u,
};

// Complete 4 KB RP2040 USB Device Dual-Port RAM layout (0x50100000..0x50100fff).
// First 256 bytes match regs::svd::UsbDeviceDpram register-for-register.
struct alignas(4) UsbDpram {
  struct EpRegPair {
    volatile std::uint32_t in;
    volatile std::uint32_t out;
  };

  volatile std::uint8_t setup_packet[8];     // 0x0000..0x0007
  EpRegPair ep_ctrl[kUsbMaxEndpoints - 1u];  // 0x0008..0x007f (EP1..EP15)
  EpRegPair ep_buf_ctrl[kUsbMaxEndpoints];   // 0x0080..0x00ff (EP0..EP15)
  std::uint8_t ep0_buf_a[64];                // 0x0100..0x013f
  std::uint8_t ep0_buf_b[64];                // 0x0140..0x017f
  std::uint8_t epx_data[kUsbDpramEpxSize];   // 0x0180..0x0fff
};

static_assert(std::is_standard_layout_v<UsbDpram>);
static_assert(sizeof(UsbDpram) == kUsbDpramSize);
static_assert(offsetof(UsbDpram, ep_ctrl) == offsetof(regs::svd::HwUsbDeviceDpram, ep1_in_control));
static_assert(offsetof(UsbDpram, ep_buf_ctrl) == offsetof(regs::svd::HwUsbDeviceDpram, ep0_in_buffer_control));
static_assert(offsetof(UsbDpram, ep0_buf_a) == sizeof(regs::svd::HwUsbDeviceDpram));
static_assert(offsetof(UsbDpram, epx_data) == kUsbDpramEpxOffset);

inline UsbDpram& usb_dpram() noexcept { return addr::mmio_at<UsbDpram, regs::svd::kUsbDeviceDpramBase>(); }

// Bit masks for DPRAM EPx_IN/OUT_CONTROL and EPx_IN/OUT_BUFFER_CONTROL.
namespace usb_bits {

inline constexpr std::uint32_t kBufCtrlLenMask = 0x000003ffu;
inline constexpr std::uint32_t kBufCtrlAvail = std::uint32_t{1} << 10u;
inline constexpr std::uint32_t kBufCtrlStall = std::uint32_t{1} << 11u;
inline constexpr std::uint32_t kBufCtrlSel = std::uint32_t{1} << 12u;
inline constexpr std::uint32_t kBufCtrlData1Pid = std::uint32_t{1} << 13u;
inline constexpr std::uint32_t kBufCtrlLast = std::uint32_t{1} << 14u;
inline constexpr std::uint32_t kBufCtrlFull = std::uint32_t{1} << 15u;

inline constexpr std::uint32_t kEpCtrlEnable = std::uint32_t{1} << 31u;
inline constexpr std::uint32_t kEpCtrlDoubleBuffered = std::uint32_t{1} << 30u;
inline constexpr std::uint32_t kEpCtrlInterruptPerBuf = std::uint32_t{1} << 29u;
inline constexpr std::uint32_t kEpCtrlInterruptPerDoubleBuf = std::uint32_t{1} << 28u;
inline constexpr std::uint32_t kEpCtrlBufferTypeShift = 26u;

}  // namespace usb_bits

// Event callback interface invoked from UsbDeviceController::handle_irq().
// Any struct providing these 6 methods satisfies this sink (e.g., TinyUSB or a host test mock).
struct NullUsbEventSink {
  void on_bus_reset() noexcept {}
  void on_setup_received(const std::uint8_t (&)[8]) noexcept {}
  void on_xfer_complete(std::uint8_t, std::uint32_t) noexcept {}
  void on_sof(std::uint32_t) noexcept {}
  void on_suspend() noexcept {}
  void on_resume() noexcept {}
};

namespace detail {

// RP2040 datasheet §4.1.2.5.1: wait at least 12 system clock cycles between
// writing buffer control metadata and asserting BUF_CTRL_AVAIL so the 48 MHz
// USB controller never observes a torn write from the 125 MHz CPU.
inline void usb_buf_ctrl_delay() noexcept {
#if defined(__arm__) || defined(__thumb__)
  asm volatile(
      "nop\nnop\nnop\nnop\n"
      "nop\nnop\nnop\nnop\n"
      "nop\nnop\nnop\nnop\n"
      "nop\nnop\nnop\nnop\n" ::
          : "memory");
#endif
}

inline void usb_byte_copy(std::uint8_t* dst, const std::uint8_t* src, std::size_t n) noexcept {
  for (std::size_t i = 0u; i < n; ++i) {
    dst[i] = src[i];
  }
}

inline void usb_zero_dpram(UsbDpram& dpram) noexcept {
  auto* raw_dpram = reinterpret_cast<volatile std::uint8_t*>(&dpram);
  for (std::size_t i = 0u; i < kUsbDpramSize; ++i) {
    raw_dpram[i] = 0u;
  }
}

[[nodiscard]] constexpr std::size_t usb_round_up_64(std::size_t size) noexcept {
  return (size == 0u) ? 64u : ((size + 63u) & ~std::size_t{63u});
}

[[nodiscard]] constexpr std::uint8_t usb_ep_num(std::uint8_t ep_addr) noexcept { return ep_addr & 0x0fu; }

[[nodiscard]] constexpr UsbDirection usb_ep_dir(std::uint8_t ep_addr) noexcept {
  return ((ep_addr & 0x80u) != 0u) ? UsbDirection::In : UsbDirection::Out;
}

}  // namespace detail

struct UsbEndpointState {
  bool configured = false;
  bool active = false;
  bool rx = false;       // true for OUT (host -> device), false for IN (device -> host)
  bool pending = false;  // deferred by RP2040-E15 until next SOF
  std::uint8_t ep_addr = 0u;
  std::uint8_t next_pid = 0u;
  UsbTransferType transfer_type = UsbTransferType::Control;
  std::uint16_t max_packet_size = 0u;
  std::uint16_t remaining_len = 0u;
  std::uint16_t xferred_len = 0u;
  volatile std::uint32_t* endpoint_control = nullptr;  // nullptr for EP0
  volatile std::uint32_t* buffer_control = nullptr;
  std::uint8_t* hw_data_buf = nullptr;
  std::uint8_t* user_buf = nullptr;
};

// An endpoint with the transfer that runs on it: cuts the transfer into packets and moves them through the endpoint's
// DPRAM buffers and buffer control word.
struct UsbDeviceEndpoint : UsbEndpointState {
  void begin_transfer(std::uint8_t* buffer, std::uint16_t total_len) noexcept {
    remaining_len = total_len;
    xferred_len = 0u;
    active = true;
    pending = false;
    user_buf = buffer;
  }

  void reset_transfer() noexcept {
    active = false;
    pending = false;
    remaining_len = 0u;
    xferred_len = 0u;
    user_buf = nullptr;
  }

  [[nodiscard]] bool is_bulk_in() const noexcept { return !rx && (transfer_type == UsbTransferType::Bulk); }

  [[nodiscard]] bool is_buffer_armed() const noexcept {
    if (buffer_control == nullptr) {
      return false;
    }
    return (*buffer_control & (usb_bits::kBufCtrlAvail | (usb_bits::kBufCtrlAvail << 16u))) != 0u;
  }

  [[nodiscard]] bool is_busy() const noexcept { return active || is_buffer_armed(); }

  // Hands the next packet(s) to the hardware.
  void start_next_buffer() noexcept {
    std::uint32_t buf_ctrl = prepare_buffer(0u) | usb_bits::kBufCtrlSel;

    if (endpoint_control != nullptr) {
      std::uint32_t ep_ctrl = *endpoint_control;
      // Only double-buffer non-EP0 Bulk IN endpoints; OUT stays single-buffered so short packets
      // never leave a stale second buffer armed in hardware.
      if (remaining_len > 0u && is_bulk_in()) {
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

  // Takes what the finished buffer(s) moved. True when the transfer is complete.
  bool take_finished_buffers() noexcept {
    const std::uint16_t buf0_bytes = sync_buffer(0u);
    if (endpoint_control != nullptr && ((*endpoint_control & usb_bits::kEpCtrlDoubleBuffered) != 0u)) {
      if (buf0_bytes == max_packet_size) {
        sync_buffer(1u);
      }
    }
    return remaining_len == 0u;
  }

 private:
  void write_buf_ctrl(std::uint32_t value) noexcept {
    if ((value & (usb_bits::kBufCtrlAvail | (usb_bits::kBufCtrlAvail << 16u))) != 0u) {
      // Write metadata with AVAIL cleared first, wait >= 12 cycles, then assert AVAIL.
      *buffer_control = value & ~(usb_bits::kBufCtrlAvail | (usb_bits::kBufCtrlAvail << 16u));
      detail::usb_buf_ctrl_delay();
    }
    *buffer_control = value;
  }

  [[nodiscard]] std::uint8_t* hw_buffer(std::uint8_t buf_id) const noexcept {
    return hw_data_buf + static_cast<std::size_t>(buf_id) * 64u;
  }

  std::uint32_t prepare_buffer(std::uint8_t buf_id) noexcept {
    const std::uint16_t buf_len = (remaining_len < max_packet_size) ? remaining_len : max_packet_size;
    remaining_len = static_cast<std::uint16_t>(remaining_len - buf_len);

    std::uint32_t buf_ctrl = static_cast<std::uint32_t>(buf_len) | usb_bits::kBufCtrlAvail;
    if (next_pid != 0u) {
      buf_ctrl |= usb_bits::kBufCtrlData1Pid;
    }
    next_pid ^= 1u;

    if (!rx) {
      copy_to_hardware(buf_id, buf_len);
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

  void copy_to_hardware(std::uint8_t buf_id, std::uint16_t len) noexcept {
    if (len > 0u && user_buf != nullptr) {
      detail::usb_byte_copy(hw_buffer(buf_id), user_buf, len);
      user_buf += len;
    }
  }

  void copy_from_hardware(std::uint8_t buf_id, std::uint16_t len) noexcept {
    if (len > 0u && user_buf != nullptr) {
      detail::usb_byte_copy(user_buf, hw_buffer(buf_id), len);
      user_buf += len;
    }
  }

  std::uint16_t sync_buffer(std::uint8_t buf_id) noexcept {
    std::uint32_t buf_ctrl = *buffer_control;
    if (buf_id != 0u) {
      buf_ctrl >>= 16u;
    }
    const std::uint16_t xferred = static_cast<std::uint16_t>(buf_ctrl & usb_bits::kBufCtrlLenMask);

    if (rx) {
      copy_from_hardware(buf_id, xferred);
    }
    xferred_len = static_cast<std::uint16_t>(xferred_len + xferred);

    if (xferred < max_packet_size) {
      remaining_len = 0u;  // Short packet terminates transfer early.
    }
    return xferred;
  }
};

// All endpoints of the device, their control words and the DPRAM that is shared out to their data buffers.
class UsbDeviceEndpointTable {
 public:
  explicit UsbDeviceEndpointTable(UsbDpram& dpram) noexcept : dpram_(dpram) {}

  [[nodiscard]] UsbDeviceEndpoint& at(std::size_t num, UsbDirection dir) noexcept {
    return endpoints_[num][static_cast<std::size_t>(dir)];
  }

  [[nodiscard]] UsbDeviceEndpoint& endpoint(std::uint8_t ep_addr) noexcept {
    return at(detail::usb_ep_num(ep_addr), detail::usb_ep_dir(ep_addr));
  }

  [[nodiscard]] const UsbEndpointState& state(std::uint8_t ep_addr) const noexcept {
    return endpoints_[detail::usb_ep_num(ep_addr)][static_cast<std::size_t>(detail::usb_ep_dir(ep_addr))];
  }

  [[nodiscard]] std::size_t allocated_bytes() const noexcept { return next_buffer_offset_; }

  bool open(std::uint8_t ep_addr, std::uint16_t max_packet_size, UsbTransferType type) noexcept {
    if (!init_endpoint(ep_addr, max_packet_size, type)) {
      return false;
    }
    if (detail::usb_ep_num(ep_addr) != 0u) {
      auto& ep = endpoint(ep_addr);
      if (!alloc_buffer(ep, max_packet_size)) {
        return false;
      }
      enable_endpoint(ep);
    }
    return true;
  }

  bool alloc_iso(std::uint8_t ep_addr, std::uint16_t largest_packet_size) noexcept {
    if (!init_endpoint(ep_addr, largest_packet_size, UsbTransferType::Isochronous)) {
      return false;
    }
    return alloc_buffer(endpoint(ep_addr), largest_packet_size);
  }

  bool activate_iso(std::uint8_t ep_addr, std::uint16_t max_packet_size) noexcept {
    auto& ep = endpoint(ep_addr);
    if (ep.hw_data_buf == nullptr) {
      return false;
    }
    ep.max_packet_size = max_packet_size;
    enable_endpoint(ep);
    return true;
  }

  // Opens EP0 OUT (0x00) and EP0 IN (0x80) afresh.
  void reopen_control() noexcept {
    endpoints_[0][0] = UsbDeviceEndpoint{};
    endpoints_[0][1] = UsbDeviceEndpoint{};
    open(0x00u, 64u, UsbTransferType::Control);
    open(0x80u, 64u, UsbTransferType::Control);
  }

  void reset_non_control() noexcept {
    for (std::size_t i = 0u; i < kUsbMaxEndpoints - 1u; ++i) {
      dpram_.ep_ctrl[i].in = 0u;
      dpram_.ep_ctrl[i].out = 0u;
    }
    for (std::size_t i = 1u; i < kUsbMaxEndpoints; ++i) {
      endpoints_[i][0] = UsbDeviceEndpoint{};
      endpoints_[i][1] = UsbDeviceEndpoint{};
    }
    next_buffer_offset_ = 0u;
  }

 private:
  [[nodiscard]] std::uint32_t dpram_offset(const std::uint8_t* ptr) const noexcept {
    const auto* base = reinterpret_cast<const std::uint8_t*>(&dpram_);
    return static_cast<std::uint32_t>(ptr - base);
  }

  bool init_endpoint(std::uint8_t ep_addr, std::uint16_t max_packet_size, UsbTransferType type) noexcept {
    const std::uint8_t num = detail::usb_ep_num(ep_addr);
    if (num >= kUsbMaxEndpoints) {
      return false;
    }
    const UsbDirection dir = detail::usb_ep_dir(ep_addr);
    auto& ep = endpoint(ep_addr);

    ep.reset_transfer();
    ep.configured = true;
    ep.rx = (dir == UsbDirection::Out);
    ep.ep_addr = ep_addr;
    ep.next_pid = 0u;
    ep.transfer_type = type;
    ep.max_packet_size = max_packet_size;

    ep.buffer_control = (dir == UsbDirection::In) ? &dpram_.ep_buf_ctrl[num].in : &dpram_.ep_buf_ctrl[num].out;
    *ep.buffer_control = 0u;

    if (num == 0u) {
      ep.endpoint_control = nullptr;
      ep.hw_data_buf = dpram_.ep0_buf_a;
    } else {
      ep.endpoint_control = (dir == UsbDirection::In) ? &dpram_.ep_ctrl[num - 1u].in : &dpram_.ep_ctrl[num - 1u].out;
      ep.hw_data_buf = nullptr;
    }
    return true;
  }

  bool alloc_buffer(UsbDeviceEndpoint& ep, std::size_t packet_size) noexcept {
    std::size_t size = detail::usb_round_up_64(packet_size);
    if (ep.transfer_type == UsbTransferType::Bulk) {
      size *= 2u;  // Double-buffered Bulk endpoints use two contiguous 64B slots.
    }
    if (next_buffer_offset_ + size > kUsbDpramEpxSize) {
      return false;
    }
    ep.hw_data_buf = &dpram_.epx_data[next_buffer_offset_];
    next_buffer_offset_ += size;
    return true;
  }

  void enable_endpoint(UsbDeviceEndpoint& ep) noexcept {
    if (ep.endpoint_control == nullptr || ep.hw_data_buf == nullptr) {
      return;
    }
    const std::uint32_t type_bits = static_cast<std::uint32_t>(ep.transfer_type) << usb_bits::kEpCtrlBufferTypeShift;
    const std::uint32_t reg = usb_bits::kEpCtrlEnable | type_bits | dpram_offset(ep.hw_data_buf);
    *ep.endpoint_control = reg;
  }

  UsbDpram& dpram_;
  std::array<std::array<UsbDeviceEndpoint, 2u>, kUsbMaxEndpoints> endpoints_{};
  std::size_t next_buffer_offset_ = 0u;
};

// Takes endpoints away from the hardware: aborts armed buffers (RP2040-E2 decides how), stalls and un-stalls.
template <typename AtomicOps>
class UsbDeviceEndpointHalt {
 public:
  using UsbRegs = regs::svd::Usb<AtomicOps>;
  using SysinfoRegs = regs::svd::Sysinfo<AtomicOps>;

  UsbDeviceEndpointHalt(UsbRegs& usb_regs, SysinfoRegs& sysinfo_regs) noexcept
      : usb_(usb_regs), sysinfo_(sysinfo_regs) {}

  [[nodiscard]] std::uint32_t chip_revision() const noexcept {
    return sysinfo_.chip_id.template read<typename SysinfoRegs::ChipId::Revision>();
  }

  // Cleanly aborts any armed hardware buffer on `ep` (using EP_ABORT on RP2040 B2+ silicon),
  // clears stale BUFF_STATUS completion flags, and resets software transfer state.
  void abort(UsbDeviceEndpoint& ep, std::uint32_t post_abort_buf_ctrl = usb_bits::kBufCtrlSel) noexcept {
    if (ep.buffer_control == nullptr) {
      ep.reset_transfer();
      return;
    }
    const auto ep_bit = std::uint32_t{1} << ((detail::usb_ep_num(ep.ep_addr) * 2u) + (ep.rx ? 1u : 0u));
    const auto armed = ep.is_buffer_armed();
    if (armed && (chip_revision() >= 2u)) {
      // RP2040-E2: EP_ABORT is valid on silicon revision B2 (>= 2) and later.
      usb_.ep_abort.write_raw(usb_.ep_abort.read() | ep_bit);
      while ((usb_.ep_abort_done.read() & ep_bit) != ep_bit) {
      }
      *ep.buffer_control = post_abort_buf_ctrl;
      usb_.ep_abort_done.clear_flags_mask(ep_bit);
      usb_.ep_abort.write_raw(usb_.ep_abort.read() & ~ep_bit);
    } else if (armed) {
      *ep.buffer_control = post_abort_buf_ctrl;
    }
    usb_.buff_status.clear_flags_mask(ep_bit);
    ep.reset_transfer();
  }

  // `ep_addr` is passed along because an endpoint that was never opened does not know its own.
  void stall(UsbDeviceEndpoint& ep, std::uint8_t ep_addr) noexcept {
    abort(ep);
    if (detail::usb_ep_num(ep_addr) == 0u) {
      // EP0 STALL must be armed in EP_STALL_ARM so hardware auto-clears it on the next SETUP.
      if (detail::usb_ep_dir(ep_addr) == UsbDirection::In) {
        usb_.ep_stall_arm.template set<typename UsbRegs::EpStallArm::Ep0In>();
      } else {
        usb_.ep_stall_arm.template set<typename UsbRegs::EpStallArm::Ep0Out>();
      }
    }
    if (ep.buffer_control != nullptr) {
      *ep.buffer_control = usb_bits::kBufCtrlStall | usb_bits::kBufCtrlSel;
    }
  }

  void clear_stall(UsbDeviceEndpoint& ep) noexcept {
    ep.next_pid = 0u;  // USB 2.0: clearing halt resets toggle to DATA0.
    if (ep.is_busy()) {
      abort(ep);
    } else if (ep.buffer_control != nullptr) {
      const auto current = *ep.buffer_control;
      constexpr auto kClearMask =
          usb_bits::kBufCtrlStall | usb_bits::kBufCtrlData1Pid | (usb_bits::kBufCtrlData1Pid << 16u);
      *ep.buffer_control = (current & ~kClearMask) | usb_bits::kBufCtrlSel;
    }
  }

  // Readies one direction of EP0 for what follows a SETUP packet: the next packet (DATA stage or Status stage) always
  // starts with DATA1 PID.
  void restart_control(UsbDeviceEndpoint& ep) noexcept {
    if (ep.is_busy()) {
      abort(ep, usb_bits::kBufCtrlData1Pid | usb_bits::kBufCtrlSel);
      if (ep.buffer_control != nullptr) {
        *ep.buffer_control = usb_bits::kBufCtrlData1Pid | usb_bits::kBufCtrlSel;
      }
    }
    ep.next_pid = 1u;
  }

 private:
  UsbRegs& usb_;
  SysinfoRegs& sysinfo_;
};

// RP2040-E15: avoid arming Bulk IN during the last 200 us of a 1 ms USB frame so
// USB 2.0 hubs (such as Raspberry Pi 4) never hit EOF2 babble. Buffers that come too late wait for the next SOF,
// so this also decides when the SOF interrupt is on.
template <typename AtomicOps>
class UsbBulkInScheduler {
 public:
  using UsbRegs = regs::svd::Usb<AtomicOps>;
  using TimerRegs = regs::svd::Timer<AtomicOps>;

  UsbBulkInScheduler(UsbRegs& usb_regs, TimerRegs& timer_regs) noexcept : usb_(usb_regs), timer_(timer_regs) {}

  void reset() noexcept {
    sof_user_enabled_ = false;
    last_sof_us_ = 0u;
  }

  void set_sof_enabled(bool enabled) noexcept {
    sof_user_enabled_ = enabled;
    if (enabled) {
      usb_.inte.template set<typename UsbRegs::Inte::DevSof>();
    }
    // Note: when disabling, leave DevSof alive if a Bulk IN transfer is active (RP2040-E15);
    // the SOF handler will clear it automatically once no Bulk IN is active.
  }

  // Starts the first buffer of a transfer.
  void start_first_buffer(UsbDeviceEndpoint& ep) noexcept {
    if (ep.is_bulk_in()) {
      usb_.inte.template set<typename UsbRegs::Inte::DevSof>();
    }
    start_or_defer(ep);
  }

  // Starts the next buffer now, or puts it off until the next frame.
  void start_or_defer(UsbDeviceEndpoint& ep) noexcept {
    if (is_critical_window(ep)) {
      ep.pending = true;
    } else {
      ep.start_next_buffer();
    }
  }

  // A new frame began: starts what was put off, and turns the SOF interrupt off when nobody needs it.
  void on_sof(UsbDeviceEndpointTable& endpoints) noexcept {
    bool keep_sof_alive = false;
    last_sof_us_ = timer_.timerawl.read();

    for (std::size_t i = 0u; i < kUsbMaxEndpoints; ++i) {
      if (kick(endpoints.at(i, UsbDirection::In))) {
        keep_sof_alive = true;
      }
    }

    if (!keep_sof_alive && !sof_user_enabled_) {
      usb_.inte.template clear<typename UsbRegs::Inte::DevSof>();
    }
  }

 private:
  // Starts the Bulk IN transfer of `ep` that was put off until this frame. False if it is not in one.
  static bool kick(UsbDeviceEndpoint& ep) noexcept {
    if (ep.transfer_type != UsbTransferType::Bulk || !ep.active) {
      return false;
    }
    if (ep.pending) {
      ep.pending = false;
      ep.start_next_buffer();
    }
    return true;
  }

  [[nodiscard]] bool is_critical_window(const UsbDeviceEndpoint& ep) const noexcept {
    if (!ep.is_bulk_in()) {
      return false;
    }
    const std::uint32_t delta = timer_.timerawl.read() - last_sof_us_;
    return (delta >= 800u && delta <= 998u);
  }

  UsbRegs& usb_;
  TimerRegs& timer_;
  bool sof_user_enabled_ = false;
  volatile std::uint32_t last_sof_us_ = 0u;
};

// The device controller: brings the peripheral up, and passes requests and interrupts on to the parts above.
template <typename AtomicOps = rp2040::HwAtomicOps>
class UsbDeviceController {
 public:
  using UsbRegs = regs::svd::Usb<AtomicOps>;
  using ResetsRegs = regs::svd::Resets<AtomicOps>;
  using TimerRegs = regs::svd::Timer<AtomicOps>;
  using SysinfoRegs = regs::svd::Sysinfo<AtomicOps>;

  UsbDeviceController() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : UsbDeviceController(regs::svd::usb(), usb_dpram(), regs::svd::resets(), regs::svd::timer(),
                            regs::svd::sysinfo()) {}

  UsbDeviceController(UsbRegs& usb_regs, UsbDpram& dpram, ResetsRegs& resets_regs, TimerRegs& timer_regs,
                      SysinfoRegs& sysinfo_regs) noexcept
      : usb_(usb_regs),
        dpram_(dpram),
        resets_(resets_regs),
        endpoints_(dpram),
        halt_(usb_regs, sysinfo_regs),
        bulk_in_(usb_regs, timer_regs) {}

  UsbDeviceController(const UsbDeviceController&) = delete;
  UsbDeviceController& operator=(const UsbDeviceController&) = delete;

  // Initializes the RP2040 USB controller in Full-Speed device mode and enables D+ pull-up.
  void init() noexcept {
    // 1. Reset USBCTRL peripheral cleanly.
    Resets<AtomicOps> resets_hal(resets_);
    resets_hal.template reset_unreset_block_blocking<ResetBlock::UsbCtrl>();

    // 2. Zero all 4 KB of DPRAM.
    detail::usb_zero_dpram(dpram_);
    bulk_in_.reset();

    // 3. Mux USB controller to internal PHY with soft connect.
    usb_.usb_muxing.write(UsbRegs::UsbMuxing::ToPhy::enable(), UsbRegs::UsbMuxing::Softcon::enable());

    // 4. Force VBUS detect high (Pico VBUS sense is not wired directly to USBCTRL).
    usb_.usb_pwr.write(UsbRegs::UsbPwr::VbusDetect::enable(), UsbRegs::UsbPwr::VbusDetectOverrideEn::enable());

    // 5. Initialize control endpoints (EP0 OUT 0x00, EP0 IN 0x80) and reclaim EPx buffers.
    endpoints_.reopen_control();
    endpoints_.reset_non_control();

    // 6. Enable controller in device mode (HostNdevice = 0).
    usb_.main_ctrl.write(UsbRegs::MainCtrl::ControllerEn::enable());

    // 7. Enable 1-buffer interrupts on EP0 and unmask core device interrupts.
    usb_.sie_ctrl.write(UsbRegs::SieCtrl::Ep0Int1buf::enable());
    usb_.inte.write(UsbRegs::Inte::BuffStatus::enable(), UsbRegs::Inte::BusReset::enable(),
                    UsbRegs::Inte::SetupReq::enable(), UsbRegs::Inte::DevSuspend::enable(),
                    UsbRegs::Inte::DevResumeFromHost::enable());

    // 8. Connect to host by asserting the internal 1.5k pull-up on D+.
    connect();
  }

  void deinit() noexcept {
    disconnect();
    endpoints_.reset_non_control();
    Resets<AtomicOps> resets_hal(resets_);
    resets_hal.template reset_unreset_block_blocking<ResetBlock::UsbCtrl>();
  }

  void connect() noexcept { usb_.sie_ctrl.template set<typename UsbRegs::SieCtrl::PullupEn>(); }

  void disconnect() noexcept { usb_.sie_ctrl.template clear<typename UsbRegs::SieCtrl::PullupEn>(); }

  void remote_wakeup() noexcept {
    usb_.inte.template set<typename UsbRegs::Inte::DevSof>();
    usb_.sie_ctrl.template set<typename UsbRegs::SieCtrl::Resume>();
  }

  void set_sof_enabled(bool enabled) noexcept { bulk_in_.set_sof_enabled(enabled); }

  // Called on SET_ADDRESS request: queue the zero-length status IN packet on EP0.
  // Hardware ADDR_ENDP is updated later in apply_device_address() after the status stage completes.
  void set_address() noexcept { start_transfer(0x80u, nullptr, 0u); }

  void apply_device_address(std::uint8_t dev_addr) noexcept {
    // Masked: it comes from the host, and a bad packet must not trap.
    usb_.addr_endp.write(UsbRegs::AddrEndp::Address::value(dev_addr & 0x7fu));
  }

  bool open_endpoint(std::uint8_t ep_addr, std::uint16_t max_packet_size, UsbTransferType type) noexcept {
    return endpoints_.open(ep_addr, max_packet_size, type);
  }

  bool alloc_iso_endpoint(std::uint8_t ep_addr, std::uint16_t largest_packet_size) noexcept {
    return endpoints_.alloc_iso(ep_addr, largest_packet_size);
  }

  bool activate_iso_endpoint(std::uint8_t ep_addr, std::uint16_t max_packet_size) noexcept {
    return endpoints_.activate_iso(ep_addr, max_packet_size);
  }

  void close_all_non_control_endpoints() noexcept { endpoints_.reset_non_control(); }

  bool start_transfer(std::uint8_t ep_addr, std::uint8_t* buffer, std::uint16_t total_len) noexcept {
    auto& ep = endpoints_.endpoint(ep_addr);
    if (ep.is_busy()) {
      halt_.abort(ep);
    }
    ep.begin_transfer(buffer, total_len);
    bulk_in_.start_first_buffer(ep);
    return true;
  }

  void stall_endpoint(std::uint8_t ep_addr) noexcept { halt_.stall(endpoints_.endpoint(ep_addr), ep_addr); }

  void clear_stall(std::uint8_t ep_addr) noexcept {
    if (detail::usb_ep_num(ep_addr) != 0u) {
      halt_.clear_stall(endpoints_.endpoint(ep_addr));
    }
  }

  // Services all active USBCTRL interrupts and delivers normalized events to `sink`.
  template <typename EventSink>
  void handle_irq(EventSink& sink) noexcept {
    const std::uint32_t status = usb_.ints.read();

    // 1. Start-Of-Frame (RP2040-E15 deferred Bulk IN kick + optional user SOF callback).
    if ((status & UsbRegs::Ints::DevSof::shifted_mask) != 0u) {
      bulk_in_.on_sof(endpoints_);
      const std::uint32_t frame_num = usb_.sof_rd.template read<typename UsbRegs::SofRd::Count>();
      sink.on_sof(frame_num);
    }

    // 2. Buffer completion interrupts (processed BEFORE SETUP so transfers finish in bus order).
    if ((status & UsbRegs::Ints::BuffStatus::shifted_mask) != 0u) {
      handle_buff_status(sink);
    }

    // 3. SETUP packet received on EP0.
    if ((status & UsbRegs::Ints::SetupReq::shifted_mask) != 0u) {
      handle_setup(sink);
    }

    // 4. USB Bus Reset (SE0 >= 2.5 us).
    if ((status & UsbRegs::Ints::BusReset::shifted_mask) != 0u) {
      usb_.addr_endp.write_raw(0u);
      endpoints_.reset_non_control();
      sink.on_bus_reset();
      usb_.sie_status.template clear_flags<typename UsbRegs::SieStatus::BusReset>();
    }

    // 5. Bus Suspend.
    if ((status & UsbRegs::Ints::DevSuspend::shifted_mask) != 0u) {
      sink.on_suspend();
      usb_.sie_status.template clear_flags<typename UsbRegs::SieStatus::Suspended>();
    }

    // 6. Bus Resume from host.
    if ((status & UsbRegs::Ints::DevResumeFromHost::shifted_mask) != 0u) {
      sink.on_resume();
      usb_.sie_status.template clear_flags<typename UsbRegs::SieStatus::Resume>();
    }
  }

  // Diagnostics / host-test inspection helpers.
  [[nodiscard]] const UsbEndpointState& endpoint_state(std::uint8_t ep_addr) const noexcept {
    return endpoints_.state(ep_addr);
  }

  [[nodiscard]] std::size_t dpram_allocated_bytes() const noexcept { return endpoints_.allocated_bytes(); }

  [[nodiscard]] std::uint32_t chip_revision() const noexcept { return halt_.chip_revision(); }

 private:
  template <typename EventSink>
  void handle_setup(EventSink& sink) noexcept {
    std::uint8_t setup[8]{};
    for (std::size_t i = 0u; i < 8u; ++i) {
      setup[i] = dpram_.setup_packet[i];
    }
    halt_.restart_control(endpoints_.at(0u, UsbDirection::Out));
    halt_.restart_control(endpoints_.at(0u, UsbDirection::In));
    sink.on_setup_received(setup);
    usb_.sie_status.template clear_flags<typename UsbRegs::SieStatus::SetupRec>();
  }

  // Takes the finished buffer(s) and goes on with the transfer. True when it is complete.
  bool continue_transfer(UsbDeviceEndpoint& ep) noexcept {
    if (!ep.active) {
      return false;
    }
    if (ep.take_finished_buffers()) {
      return true;
    }
    bulk_in_.start_or_defer(ep);
    return false;
  }

  template <typename EventSink>
  void handle_buff_status(EventSink& sink) noexcept {
    std::uint32_t remaining = usb_.buff_status.read();
    for (std::uint8_t bit_idx = 0u; remaining != 0u && bit_idx < kUsbMaxEndpoints * 2u; ++bit_idx) {
      const std::uint32_t bit = std::uint32_t{1} << bit_idx;
      if ((remaining & bit) != 0u) {
        usb_.buff_status.clear_flags_mask(bit);

        // Even bit = IN, odd bit = OUT (matches BUFF_STATUS layout EP0_IN=bit0, EP0_OUT=bit1, ...).
        const UsbDirection dir = ((bit_idx & 1u) != 0u) ? UsbDirection::Out : UsbDirection::In;
        auto& ep = endpoints_.at(static_cast<std::size_t>(bit_idx >> 1u), dir);

        if (continue_transfer(ep)) {
          const std::uint8_t ep_addr = ep.ep_addr;
          const std::uint32_t xferred = ep.xferred_len;
          ep.reset_transfer();
          sink.on_xfer_complete(ep_addr, xferred);
        }
        remaining &= ~bit;
      }
    }
  }

  UsbRegs& usb_;
  UsbDpram& dpram_;
  ResetsRegs& resets_;

  UsbDeviceEndpointTable endpoints_;
  UsbDeviceEndpointHalt<AtomicOps> halt_;
  UsbBulkInScheduler<AtomicOps> bulk_in_;
};

}  // namespace rp2040::hal

#endif
