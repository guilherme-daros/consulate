#ifndef CONSULATE_RP2040_HAL_PLLCONFIG_HPP
#define CONSULATE_RP2040_HAL_PLLCONFIG_HPP

#include <cstdint>

#include "rp2040/hal/ClockTypes.hpp"

// The dividers of a PLL, checked against the datasheet's limits, and the two standard Pico settings.

namespace rp2040::hal {

inline constexpr std::uint32_t kPllVcoMinHz = 750'000'000u;
inline constexpr std::uint32_t kPllVcoMaxHz = 1'600'000'000u;
inline constexpr std::uint32_t kPllRefMinHz = 5'000'000u;

struct PllConfig {
  std::uint32_t xosc_hz = kDefaultXoscHz;
  std::uint32_t refdiv = 1u;
  std::uint32_t fbdiv = 125u;
  std::uint32_t postdiv1 = 6u;
  std::uint32_t postdiv2 = 2u;

  [[nodiscard]] constexpr std::uint32_t ref_hz() const noexcept { return (refdiv == 0u) ? 0u : (xosc_hz / refdiv); }

  [[nodiscard]] constexpr std::uint64_t vco_hz_u64() const noexcept {
    return static_cast<std::uint64_t>(ref_hz()) * static_cast<std::uint64_t>(fbdiv);
  }

  [[nodiscard]] constexpr std::uint32_t vco_hz() const noexcept { return static_cast<std::uint32_t>(vco_hz_u64()); }

  [[nodiscard]] constexpr std::uint32_t output_hz() const noexcept {
    if (postdiv1 == 0u || postdiv2 == 0u) {
      return 0u;
    }
    return static_cast<std::uint32_t>(vco_hz_u64() / (static_cast<std::uint64_t>(postdiv1) * postdiv2));
  }

  // Validates all RP2040 datasheet PLL constraints at compile time or runtime.
  [[nodiscard]] constexpr bool is_valid() const noexcept {
    return within(xosc_hz, 1'000'000u, 50'000'000u) && within(refdiv, 1u, 63u) && within(fbdiv, 16u, 320u) &&
           within(postdiv1, 1u, 7u) && within(postdiv2, 1u, 7u) && postdiv1 >= postdiv2 && ref_hz() >= kPllRefMinHz &&
           within(vco_hz_u64(), kPllVcoMinHz, kPllVcoMaxHz) && ref_hz() <= vco_hz_u64() / 16u;
  }

  [[nodiscard]] static constexpr bool within(std::uint64_t value, std::uint32_t lowest,
                                             std::uint32_t highest) noexcept {
    return value >= lowest && value <= highest;
  }
};

// Standard Raspberry Pi Pico PLL presets (12 MHz XOSC):
//   PLL_SYS: 12 MHz / 1 * 125 = 1500 MHz VCO -> / (6 * 2) = 125 MHz
//   PLL_USB: 12 MHz / 1 * 100 = 1200 MHz VCO -> / (5 * 5) =  48 MHz
inline constexpr PllConfig kPllSys125MHz{
    .xosc_hz = kDefaultXoscHz,
    .refdiv = 1u,
    .fbdiv = 125u,
    .postdiv1 = 6u,
    .postdiv2 = 2u,
};
inline constexpr PllConfig kPllUsb48MHz{
    .xosc_hz = kDefaultXoscHz,
    .refdiv = 1u,
    .fbdiv = 100u,
    .postdiv1 = 5u,
    .postdiv2 = 5u,
};

static_assert(kPllSys125MHz.is_valid());
static_assert(kPllSys125MHz.vco_hz() == 1'500'000'000u);
static_assert(kPllSys125MHz.output_hz() == 125'000'000u);

static_assert(kPllUsb48MHz.is_valid());
static_assert(kPllUsb48MHz.vco_hz() == 1'200'000'000u);
static_assert(kPllUsb48MHz.output_hz() == 48'000'000u);

}  // namespace rp2040::hal

#endif
