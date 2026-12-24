#ifndef CONSULATE_RP2040_REGS_TYPES_RESETS_HPP
#define CONSULATE_RP2040_REGS_TYPES_RESETS_HPP

#include <cstddef>
#include <cstdint>

// The blocks behind each bit of the RESETS registers.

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

}  // namespace rp2040::regs

#endif
