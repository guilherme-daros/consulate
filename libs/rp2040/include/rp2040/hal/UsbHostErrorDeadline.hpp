#ifndef CONSULATE_RP2040_HAL_USB_HOST_ERROR_DEADLINE_HPP
#define CONSULATE_RP2040_HAL_USB_HOST_ERROR_DEADLINE_HPP

#include <cstdint>

#include "rp2040/hal/UsbHostSie.hpp"
#include "rp2040/regs/svd/Usb.hpp"

namespace rp2040::hal {

// The deadline of an error that may be EPX's or an interrupt slot's.
template <typename AtomicOps>
class UsbHostErrorDeadline {
 public:
  using UsbRegs = regs::svd::Usb<AtomicOps>;

  UsbHostErrorDeadline(UsbRegs& usb_regs, const UsbHostSie<AtomicOps>& sie) noexcept : usb_(usb_regs), sie_(sie) {}

  // Forgets the error without touching INTE: for when the whole controller is set up or taken down.
  void reset() noexcept { pending_ = false; }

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
    if (!pending_) {
      pending_ = true;
      frame_ = static_cast<std::uint16_t>(sie_.frame_number());
      usb_.inte.template set<typename UsbRegs::Inte::HostSof>();
    }
    return false;
  }

  void clear() noexcept {
    if (pending_) {
      pending_ = false;
      usb_.inte.template clear<typename UsbRegs::Inte::HostSof>();
    }
  }

  // True when passed() must be asked: a deadline runs, or the SOF interrupt fired. `status` is INTS.
  [[nodiscard]] bool needs_check(std::uint32_t status) const noexcept {
    return pending_ || (status & UsbRegs::Ints::HostSof::shifted_mask) != 0u;
  }

  // Reading SOF_RD acknowledges the SOF interrupt, so it is read whenever that interrupt fired: one that nobody
  // acknowledges would re-enter the handler forever and starve the stack.
  [[nodiscard]] bool passed(bool epx_active) noexcept {
    const auto elapsed = (sie_.frame_number() - frame_) & kFrameMask;
    if (!pending_ || !epx_active) {
      clear();  // nothing is waiting for a deadline any more (or a stray SOF is switched off)
      usb_.inte.template clear<typename UsbRegs::Inte::HostSof>();
      return false;
    }
    return elapsed >= kErrorFrames;
  }

 private:
  static constexpr std::uint32_t kErrorFrames = 50u;  // 50 ms: longer than any healthy control stage
  static constexpr std::uint32_t kFrameMask = 0x7ffu;

  UsbRegs& usb_;
  const UsbHostSie<AtomicOps>& sie_;
  bool pending_ = false;  // an EPX-or-slot error is waiting for its deadline
  std::uint16_t frame_ = 0u;
};

}  // namespace rp2040::hal

#endif
