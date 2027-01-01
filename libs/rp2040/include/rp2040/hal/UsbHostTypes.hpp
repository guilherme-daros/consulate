#ifndef CONSULATE_RP2040_HAL_USB_HOST_TYPES_HPP
#define CONSULATE_RP2040_HAL_USB_HOST_TYPES_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "rp2040/AddressMap.hpp"
#include "rp2040/hal/UsbDevice.hpp"
#include "rp2040/regs/svd/Usb.hpp"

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

}  // namespace rp2040::hal

#endif
