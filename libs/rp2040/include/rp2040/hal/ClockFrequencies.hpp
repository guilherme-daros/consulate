#ifndef CONSULATE_RP2040_HAL_CLOCKFREQUENCIES_HPP
#define CONSULATE_RP2040_HAL_CLOCKFREQUENCIES_HPP

#include <cstdint>
#include <optional>

#include "rp2040/AtomicOps.hpp"
#include "rp2040/hal/ClockTypes.hpp"
#include "rp2040/hal/Pll.hpp"
#include "rp2040/regs/svd/Clocks.hpp"
#include "rp2040/regs/svd/Pll.hpp"

// Computes how fast each clock runs from what the registers say now. 0 for a clock that is off or comes from a pin.
// Use it through Clocks.

namespace rp2040::hal {

namespace detail {

// clk_ref, clk_usb and clk_adc: a whole divider of 2 bits.
[[nodiscard]] constexpr std::uint32_t divided_by_2_bits(std::uint32_t src_hz, std::uint32_t div) noexcept {
  const std::uint32_t div_int = div & 0x3u;
  return (div_int <= 1u) ? src_hz : (src_hz / div_int);
}

// clk_sys and clk_rtc: 24 whole bits and 8 of fraction. 0 stands for 65536.
[[nodiscard]] constexpr std::uint32_t divided_by_24_8(std::uint32_t src_hz, std::uint32_t div_24_8) noexcept {
  if (div_24_8 == 0u) {
    return src_hz >> 16u;
  }
  return static_cast<std::uint32_t>((static_cast<std::uint64_t>(src_hz) << 8u) / div_24_8);
}

}  // namespace detail

template <typename AtomicOps = rp2040::HwAtomicOps>
class ClockFrequencies {
 public:
  using Regs = regs::svd::Clocks<AtomicOps>;
  using PllRegs = regs::svd::Pll<AtomicOps>;
  using Slice = typename Regs::ClockSlice;

  constexpr ClockFrequencies(const Regs& clocks_regs, const PllRegs& pll_sys_regs, const PllRegs& pll_usb_regs) noexcept
      : clocks_(clocks_regs), pll_sys_(pll_sys_regs), pll_usb_(pll_usb_regs) {}

  [[nodiscard]] std::uint32_t ref_hz(std::uint32_t xosc_hz) const noexcept {
    using Ctrl = typename Slice::Ctrl;
    using Div = typename Slice::Div;
    const auto& s = clocks_.slice(ClockId::Ref);
    const std::uint32_t sel = s.selected.read();

    std::uint32_t src_hz = kNominalRoscHz;
    if ((sel & (1u << static_cast<std::uint32_t>(ClkRefSrc::Xosc))) != 0u) {
      src_hz = xosc_hz;
    } else if ((sel & (1u << static_cast<std::uint32_t>(ClkRefSrc::Aux))) != 0u) {
      const auto aux = static_cast<ClkRefAuxSrc>(s.ctrl.template read<typename Ctrl::Auxsrc>());
      src_hz = (aux == ClkRefAuxSrc::PllUsb) ? detail::pll_output_hz(pll_usb_, xosc_hz) : 0u;
    }

    return detail::divided_by_2_bits(src_hz, s.div.template read<typename Div::Int_>());
  }

  [[nodiscard]] std::uint32_t sys_hz(std::uint32_t xosc_hz) const noexcept {
    const auto& s = clocks_.slice(ClockId::Sys);
    const bool from_aux = (s.selected.read() & (1u << static_cast<std::uint32_t>(ClkSysSrc::Aux))) != 0u;
    const std::uint32_t src_hz = from_aux ? sys_aux_hz(s, xosc_hz) : ref_hz(xosc_hz);
    return detail::divided_by_24_8(src_hz, s.div.read());
  }

  [[nodiscard]] std::uint32_t peri_hz(std::uint32_t xosc_hz) const noexcept {
    using Ctrl = typename Slice::Ctrl;
    const auto& s = clocks_.slice(ClockId::Peri);
    if (!s.ctrl.template read<typename Ctrl::Enable>()) {
      return 0u;
    }
    const auto aux = static_cast<ClkPeriAuxSrc>(s.ctrl.template read<typename Ctrl::Auxsrc>());
    switch (aux) {
      case ClkPeriAuxSrc::ClkSys:
        return sys_hz(xosc_hz);
      case ClkPeriAuxSrc::PllSys:
        return detail::pll_output_hz(pll_sys_, xosc_hz);
      case ClkPeriAuxSrc::PllUsb:
        return detail::pll_output_hz(pll_usb_, xosc_hz);
      case ClkPeriAuxSrc::Rosc:
        return kNominalRoscHz;
      case ClkPeriAuxSrc::Xosc:
        return xosc_hz;
      default:
        return 0u;
    }
  }

  // For clk_usb and clk_adc.
  [[nodiscard]] std::uint32_t usb_adc_hz(ClockId id, std::uint32_t xosc_hz) const noexcept {
    const auto& s = clocks_.slice(id);
    if (!s.ctrl.template read<typename Slice::Ctrl::Enable>()) {
      return 0u;
    }
    const std::uint32_t src_hz = usb_adc_rtc_aux_hz(s, xosc_hz).value_or(0u);
    return detail::divided_by_2_bits(src_hz, s.div.template read<typename Slice::Div::Int_>());
  }

  [[nodiscard]] std::uint32_t rtc_hz(std::uint32_t xosc_hz) const noexcept {
    const auto& s = clocks_.slice(ClockId::Rtc);
    if (!s.ctrl.template read<typename Slice::Ctrl::Enable>()) {
      return 0u;
    }
    const auto src_hz = usb_adc_rtc_aux_hz(s, xosc_hz);
    if (!src_hz) {
      return 0u;
    }
    return detail::divided_by_24_8(*src_hz, s.div.read());
  }

 private:
  [[nodiscard]] std::uint32_t sys_aux_hz(const Slice& s, std::uint32_t xosc_hz) const noexcept {
    switch (static_cast<ClkSysAuxSrc>(s.ctrl.template read<typename Slice::Ctrl::Auxsrc>())) {
      case ClkSysAuxSrc::PllSys:
        return detail::pll_output_hz(pll_sys_, xosc_hz);
      case ClkSysAuxSrc::PllUsb:
        return detail::pll_output_hz(pll_usb_, xosc_hz);
      case ClkSysAuxSrc::Rosc:
        return kNominalRoscHz;
      case ClkSysAuxSrc::Xosc:
        return xosc_hz;
      default:
        return 0u;
    }
  }

  // Nothing if the source is a pin, whose frequency the chip does not know.
  [[nodiscard]] std::optional<std::uint32_t> usb_adc_rtc_aux_hz(const Slice& s, std::uint32_t xosc_hz) const noexcept {
    switch (static_cast<ClkUsbAdcRtcAuxSrc>(s.ctrl.template read<typename Slice::Ctrl::Auxsrc>())) {
      case ClkUsbAdcRtcAuxSrc::PllUsb:
        return detail::pll_output_hz(pll_usb_, xosc_hz);
      case ClkUsbAdcRtcAuxSrc::PllSys:
        return detail::pll_output_hz(pll_sys_, xosc_hz);
      case ClkUsbAdcRtcAuxSrc::Rosc:
        return kNominalRoscHz;
      case ClkUsbAdcRtcAuxSrc::Xosc:
        return xosc_hz;
      default:
        return std::nullopt;
    }
  }

  const Regs& clocks_;
  const PllRegs& pll_sys_;
  const PllRegs& pll_usb_;
};

}  // namespace rp2040::hal

#endif
