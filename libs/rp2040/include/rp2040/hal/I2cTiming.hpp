#ifndef CONSULATE_RP2040_HAL_I2CTIMING_HPP
#define CONSULATE_RP2040_HAL_I2CTIMING_HPP

#include <algorithm>
#include <cstdint>

// The bus settings of an I2C block and the clock counts they turn into.

namespace rp2040::hal {

struct I2cConfig {
  std::uint32_t baudrate_hz = 100'000u;
  std::uint32_t sys_clock_hz = 125'000'000u;
  // Only used by the init()/init_slave() overloads that take the pins: enable the pads' internal pull-ups on SDA/SCL
  // (about 50-80 kOhm, fine for short buses; turn off when the board has its own pull-ups).
  bool internal_pull_ups = true;
};

struct I2cTiming {
  std::uint16_t hcnt = 0u;
  std::uint16_t lcnt = 0u;
  std::uint8_t spklen = 1u;
  std::uint16_t sda_tx_hold = 1u;
  std::uint32_t actual_hz = 0u;
};

// Matches pico-sdk hardware_i2c SCL high/low/spike-filter/SDA-hold calculation.
[[nodiscard]] constexpr I2cTiming compute_i2c_timing(std::uint32_t sys_clock_hz, std::uint32_t baudrate_hz) noexcept {
  if (sys_clock_hz == 0u || baudrate_hz == 0u) {
    return {};
  }
  const std::uint32_t period = (sys_clock_hz + baudrate_hz / 2u) / baudrate_hz;
  const std::uint32_t lcnt = (period * 3u) / 5u;  // 60% low
  const std::uint32_t hcnt = period - lcnt;       // 40% high
  if (hcnt > 0xffffu || lcnt > 0xffffu || hcnt < 8u || lcnt < 8u) {
    return {};
  }
  const std::uint32_t sda_hold = (baudrate_hz < 1'000'000u)
                                     ? (((sys_clock_hz * 3u) / 10'000'000u) + 1u)     // ~300 ns for Standard/Fast
                                     : (((sys_clock_hz * 12u) / 100'000'000u) + 1u);  // ~120 ns for Fast+

  return I2cTiming{
      .hcnt = static_cast<std::uint16_t>(hcnt),
      .lcnt = static_cast<std::uint16_t>(lcnt),
      .spklen = static_cast<std::uint8_t>(std::clamp<std::uint32_t>(lcnt / 16u, 1u, 0xffu)),
      .sda_tx_hold = static_cast<std::uint16_t>(std::min(sda_hold, lcnt - 2u)),
      .actual_hz = sys_clock_hz / period,
  };
}

}  // namespace rp2040::hal

#endif
