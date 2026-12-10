#ifndef CONSULATE_RP2040_REGS_RESETS_HPP
#define CONSULATE_RP2040_REGS_RESETS_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// RP2040 RESETS register block matching pico-sdk:
//   - src/rp2040/hardware_regs/include/hardware/regs/resets.h
//   - src/rp2040/hardware_structs/include/hardware/structs/resets.h

namespace rp2040::regs {

enum class ResetBlock : std::uint8_t {
  Adc = 0,
  BusCtrl = 1,
  Dma = 2,
  I2c0 = 3,
  I2c1 = 4,
  IoBank0 = 5,
  IoQspi = 6,
  Jtag = 7,
  PadsBank0 = 8,
  PadsQspi = 9,
  Pio0 = 10,
  Pio1 = 11,
  PllSys = 12,
  PllUsb = 13,
  Pwm = 14,
  Rtc = 15,
  Spi0 = 16,
  Spi1 = 17,
  SysCfg = 18,
  SysInfo = 19,
  TbMan = 20,
  Timer = 21,
  Uart0 = 22,
  Uart1 = 23,
  UsbCtrl = 24,
};

inline constexpr std::uint32_t kAllResetsMask = (std::uint32_t{1} << 25u) - 1u;

[[nodiscard]] constexpr std::uint32_t reset_bit(ResetBlock block) noexcept {
  return std::uint32_t{1} << static_cast<std::uint8_t>(block);
}

template <ResetBlock... Blocks>
inline constexpr std::uint32_t kResetMask = (reset_bit(Blocks) | ... | std::uint32_t{0});

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Resets {
  struct Reset : mmio::Register<Reset, mmio::access::RW, AtomicOps> {
    using Adc = mmio::FlagField<Reset, 0>;
    using BusCtrl = mmio::FlagField<Reset, 1>;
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
    using SysCfg = mmio::FlagField<Reset, 18>;
    using SysInfo = mmio::FlagField<Reset, 19>;
    using TbMan = mmio::FlagField<Reset, 20>;
    using Timer = mmio::FlagField<Reset, 21>;
    using Uart0 = mmio::FlagField<Reset, 22>;
    using Uart1 = mmio::FlagField<Reset, 23>;
    using UsbCtrl = mmio::FlagField<Reset, 24>;
  };

  struct Wdsel : mmio::Register<Wdsel, mmio::access::RW, AtomicOps> {};
  struct ResetDone : mmio::Register<ResetDone, mmio::access::RO, AtomicOps> {};

  Reset reset;           // 0x00
  Wdsel wdsel;           // 0x04
  ResetDone reset_done;  // 0x08
};

inline Resets<mmio::Rp2040AtomicOps>& resets() noexcept {
  return addr::mmio_at<Resets<mmio::Rp2040AtomicOps>, addr::kResets>();
}

using HwResets = Resets<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwResets>);
static_assert(sizeof(HwResets) == 0x000c);
static_assert(offsetof(HwResets, reset) == 0x0000);
static_assert(offsetof(HwResets, wdsel) == 0x0004);
static_assert(offsetof(HwResets, reset_done) == 0x0008);

}  // namespace rp2040::regs

#endif
