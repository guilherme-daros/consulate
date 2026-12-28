#ifndef CONSULATE_RP2040_REGS_TYPES_CLOCKS_HPP
#define CONSULATE_RP2040_REGS_TYPES_CLOCKS_HPP

#include <cstddef>
#include <cstdint>

// What the CLOCKS register values mean, and access to a clock's registers by ClockId.

namespace rp2040::regs {

enum class ClockId : std::uint8_t {
  Gpout0 = 0,
  Gpout1 = 1,
  Gpout2 = 2,
  Gpout3 = 3,
  Ref = 4,
  Sys = 5,
  Peri = 6,
  Usb = 7,
  Adc = 8,
  Rtc = 9,
};

inline constexpr std::size_t kClockCount = 10u;

// Glitchless mux sources for CLK_REF (CTRL.SRC [1:0])
enum class ClkRefSrc : std::uint32_t {
  Rosc = 0u,
  Aux = 1u,
  Xosc = 2u,
};

// Aux mux sources for CLK_REF (CTRL.AUXSRC [6:5])
enum class ClkRefAuxSrc : std::uint32_t {
  PllUsb = 0u,
  Gpin0 = 1u,
  Gpin1 = 2u,
};

// Glitchless mux sources for CLK_SYS (CTRL.SRC [0])
enum class ClkSysSrc : std::uint32_t {
  ClkRef = 0u,
  Aux = 1u,
};

// Aux mux sources for CLK_SYS (CTRL.AUXSRC [7:5])
enum class ClkSysAuxSrc : std::uint32_t {
  PllSys = 0u,
  PllUsb = 1u,
  Rosc = 2u,
  Xosc = 3u,
  Gpin0 = 4u,
  Gpin1 = 5u,
};

// Aux mux sources for CLK_PERI (CTRL.AUXSRC [7:5])
enum class ClkPeriAuxSrc : std::uint32_t {
  ClkSys = 0u,
  PllSys = 1u,
  PllUsb = 2u,
  Rosc = 3u,
  Xosc = 4u,
  Gpin0 = 5u,
  Gpin1 = 6u,
};

// Aux mux sources for CLK_USB, CLK_ADC, and CLK_RTC (CTRL.AUXSRC [7:5])
enum class ClkUsbAdcRtcAuxSrc : std::uint32_t {
  PllUsb = 0u,
  PllSys = 1u,
  Rosc = 2u,
  Xosc = 3u,
  Gpin0 = 4u,
  Gpin1 = 5u,
};

// Sources for the clock outputs, CLK_GPOUT0..3 (CTRL.AUXSRC [8:5])
enum class GpoutSrc : std::uint32_t {
  PllSys = 0u,
  Gpin0 = 1u,
  Gpin1 = 2u,
  PllUsb = 3u,
  Rosc = 4u,
  Xosc = 5u,
  ClkSys = 6u,
  ClkUsb = 7u,
  ClkAdc = 8u,
  ClkRtc = 9u,
  ClkRef = 10u,
};

// Frequency counter FC0_SRC selection codes
enum class Fc0Src : std::uint32_t {
  Null = 0x00u,
  PllSys = 0x01u,
  PllUsb = 0x02u,
  Rosc = 0x03u,
  RoscPh = 0x04u,
  Xosc = 0x05u,
  Gpin0 = 0x06u,
  Gpin1 = 0x07u,
  ClkRef = 0x08u,
  ClkSys = 0x09u,
  ClkPeri = 0x0au,
  ClkUsb = 0x0bu,
  ClkAdc = 0x0cu,
  ClkRtc = 0x0du,
};

// Mixed into svd::Clocks: the ten clocks are an array indexed by ClockId.
template <typename Derived, typename AtomicOps>
struct ClockSliceAccess {
  [[nodiscard]] auto& slice(ClockId id) noexcept {
    return static_cast<Derived&>(*this).clk[static_cast<std::size_t>(id)];
  }
  [[nodiscard]] const auto& slice(ClockId id) const noexcept {
    return static_cast<const Derived&>(*this).clk[static_cast<std::size_t>(id)];
  }
};

}  // namespace rp2040::regs

#endif
