#ifndef CONSULATE_RP2040_REGS_SVD_RESETS_HPP
#define CONSULATE_RP2040_REGS_SVD_RESETS_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: RESETS

namespace rp2040::regs::svd {

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Resets {
  struct Reset : mmio::Register<Reset, mmio::access::RW, AtomicOps> {
    using Adc = mmio::FlagField<Reset, 0>;
    using Busctrl = mmio::FlagField<Reset, 1>;
    using Dma = mmio::FlagField<Reset, 2>;
    using I2c0 = mmio::FlagField<Reset, 3>;
    using I2c1 = mmio::FlagField<Reset, 4>;
    using IoBank0 = mmio::FlagField<Reset, 5>;
    using IoQspi = mmio::FlagField<Reset, 6>;
    using Jtag = mmio::FlagField<Reset, 7>;
    using PadsBank0 = mmio::FlagField<Reset, 8>;
    using PadsQspi = mmio::FlagField<Reset, 9>;
    using Pio0 = mmio::FlagField<Reset, 10>;
    using Pio1 = mmio::FlagField<Reset, 11>;
    using PllSys = mmio::FlagField<Reset, 12>;
    using PllUsb = mmio::FlagField<Reset, 13>;
    using Pwm = mmio::FlagField<Reset, 14>;
    using Rtc = mmio::FlagField<Reset, 15>;
    using Spi0 = mmio::FlagField<Reset, 16>;
    using Spi1 = mmio::FlagField<Reset, 17>;
    using Syscfg = mmio::FlagField<Reset, 18>;
    using Sysinfo = mmio::FlagField<Reset, 19>;
    using Tbman = mmio::FlagField<Reset, 20>;
    using Timer = mmio::FlagField<Reset, 21>;
    using Uart0 = mmio::FlagField<Reset, 22>;
    using Uart1 = mmio::FlagField<Reset, 23>;
    using Usbctrl = mmio::FlagField<Reset, 24>;
  };
  struct Wdsel : mmio::Register<Wdsel, mmio::access::RW, AtomicOps> {
    using Adc = mmio::FlagField<Wdsel, 0>;
    using Busctrl = mmio::FlagField<Wdsel, 1>;
    using Dma = mmio::FlagField<Wdsel, 2>;
    using I2c0 = mmio::FlagField<Wdsel, 3>;
    using I2c1 = mmio::FlagField<Wdsel, 4>;
    using IoBank0 = mmio::FlagField<Wdsel, 5>;
    using IoQspi = mmio::FlagField<Wdsel, 6>;
    using Jtag = mmio::FlagField<Wdsel, 7>;
    using PadsBank0 = mmio::FlagField<Wdsel, 8>;
    using PadsQspi = mmio::FlagField<Wdsel, 9>;
    using Pio0 = mmio::FlagField<Wdsel, 10>;
    using Pio1 = mmio::FlagField<Wdsel, 11>;
    using PllSys = mmio::FlagField<Wdsel, 12>;
    using PllUsb = mmio::FlagField<Wdsel, 13>;
    using Pwm = mmio::FlagField<Wdsel, 14>;
    using Rtc = mmio::FlagField<Wdsel, 15>;
    using Spi0 = mmio::FlagField<Wdsel, 16>;
    using Spi1 = mmio::FlagField<Wdsel, 17>;
    using Syscfg = mmio::FlagField<Wdsel, 18>;
    using Sysinfo = mmio::FlagField<Wdsel, 19>;
    using Tbman = mmio::FlagField<Wdsel, 20>;
    using Timer = mmio::FlagField<Wdsel, 21>;
    using Uart0 = mmio::FlagField<Wdsel, 22>;
    using Uart1 = mmio::FlagField<Wdsel, 23>;
    using Usbctrl = mmio::FlagField<Wdsel, 24>;
  };
  struct ResetDone : mmio::Register<ResetDone, mmio::access::RO, AtomicOps> {
    using Adc = mmio::FlagField<ResetDone, 0>;
    using Busctrl = mmio::FlagField<ResetDone, 1>;
    using Dma = mmio::FlagField<ResetDone, 2>;
    using I2c0 = mmio::FlagField<ResetDone, 3>;
    using I2c1 = mmio::FlagField<ResetDone, 4>;
    using IoBank0 = mmio::FlagField<ResetDone, 5>;
    using IoQspi = mmio::FlagField<ResetDone, 6>;
    using Jtag = mmio::FlagField<ResetDone, 7>;
    using PadsBank0 = mmio::FlagField<ResetDone, 8>;
    using PadsQspi = mmio::FlagField<ResetDone, 9>;
    using Pio0 = mmio::FlagField<ResetDone, 10>;
    using Pio1 = mmio::FlagField<ResetDone, 11>;
    using PllSys = mmio::FlagField<ResetDone, 12>;
    using PllUsb = mmio::FlagField<ResetDone, 13>;
    using Pwm = mmio::FlagField<ResetDone, 14>;
    using Rtc = mmio::FlagField<ResetDone, 15>;
    using Spi0 = mmio::FlagField<ResetDone, 16>;
    using Spi1 = mmio::FlagField<ResetDone, 17>;
    using Syscfg = mmio::FlagField<ResetDone, 18>;
    using Sysinfo = mmio::FlagField<ResetDone, 19>;
    using Tbman = mmio::FlagField<ResetDone, 20>;
    using Timer = mmio::FlagField<ResetDone, 21>;
    using Uart0 = mmio::FlagField<ResetDone, 22>;
    using Uart1 = mmio::FlagField<ResetDone, 23>;
    using Usbctrl = mmio::FlagField<ResetDone, 24>;
  };

  Reset reset;  // 0x0000
  Wdsel wdsel;  // 0x0004
  ResetDone reset_done;  // 0x0008
};

inline constexpr std::uintptr_t kResetsBase = 0x4000c000u;
inline Resets<mmio::Rp2040AtomicOps>& resets() noexcept {
  return addr::mmio_at<Resets<mmio::Rp2040AtomicOps>, kResetsBase>();
}

using HwResets = Resets<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwResets>);
static_assert(sizeof(HwResets) == 0x000c);
static_assert(offsetof(HwResets, reset) == 0x0000);
static_assert(offsetof(HwResets, wdsel) == 0x0004);
static_assert(offsetof(HwResets, reset_done) == 0x0008);

}  // namespace rp2040::regs::svd

#endif
