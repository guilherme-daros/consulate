#ifndef CONSULATE_RP2040_PINMAP_HPP
#define CONSULATE_RP2040_PINMAP_HPP

#include <cstdint>

#include "rp2040/regs/svd/IoBank0.hpp"
#include "rp2040/regs/types/IoBank0.hpp"

// Compile-time RP2040 GPIO 0..29 peripheral function mapping (RP2040 Datasheet Table 280).

namespace rp2040::pinmap {

enum class PwmChannel : std::uint8_t { A = 0, B = 1 };

constexpr bool is_valid_gpio(unsigned pin) noexcept { return pin < regs::kNumBank0Gpios; }

// PWM (F4): 8 slices (0..7), channels A (even pins) and B (odd pins)
constexpr unsigned pwm_slice(unsigned pin) noexcept { return (pin >> 1u) & 7u; }
constexpr PwmChannel pwm_channel(unsigned pin) noexcept { return (pin & 1u) == 0u ? PwmChannel::A : PwmChannel::B; }

// UART (F2): UART0 on 0..3, 12..19, 28..29; UART1 on 4..11, 20..27
constexpr unsigned uart_instance(unsigned pin) noexcept { return ((pin + 4u) >> 3u) & 1u; }
constexpr bool is_uart_tx(unsigned pin, unsigned uart_idx) noexcept {
  return is_valid_gpio(pin) && uart_instance(pin) == uart_idx && (pin % 4u) == 0u;
}
constexpr bool is_uart_rx(unsigned pin, unsigned uart_idx) noexcept {
  return is_valid_gpio(pin) && uart_instance(pin) == uart_idx && (pin % 4u) == 1u;
}
constexpr bool is_uart_cts(unsigned pin, unsigned uart_idx) noexcept {
  return is_valid_gpio(pin) && uart_instance(pin) == uart_idx && (pin % 4u) == 2u;
}
constexpr bool is_uart_rts(unsigned pin, unsigned uart_idx) noexcept {
  return is_valid_gpio(pin) && uart_instance(pin) == uart_idx && (pin % 4u) == 3u;
}

// I2C (F3): I2C0 on even pairs (0/1, 4/5, ...), I2C1 on odd pairs (2/3, 6/7, ...)
constexpr unsigned i2c_instance(unsigned pin) noexcept { return (pin >> 1u) & 1u; }
constexpr bool is_i2c_sda(unsigned pin, unsigned i2c_idx) noexcept {
  return is_valid_gpio(pin) && i2c_instance(pin) == i2c_idx && (pin % 2u) == 0u;
}
constexpr bool is_i2c_scl(unsigned pin, unsigned i2c_idx) noexcept {
  return is_valid_gpio(pin) && i2c_instance(pin) == i2c_idx && (pin % 2u) == 1u;
}

// SPI (F1): SPI0 on 0..7, 16..23; SPI1 on 8..15, 24..29
constexpr unsigned spi_instance(unsigned pin) noexcept { return (pin >> 3u) & 1u; }
constexpr bool is_spi_rx(unsigned pin, unsigned spi_idx) noexcept {
  return is_valid_gpio(pin) && spi_instance(pin) == spi_idx && (pin % 4u) == 0u;
}
constexpr bool is_spi_csn(unsigned pin, unsigned spi_idx) noexcept {
  return is_valid_gpio(pin) && spi_instance(pin) == spi_idx && (pin % 4u) == 1u;
}
constexpr bool is_spi_sck(unsigned pin, unsigned spi_idx) noexcept {
  return is_valid_gpio(pin) && spi_instance(pin) == spi_idx && (pin % 4u) == 2u;
}
constexpr bool is_spi_tx(unsigned pin, unsigned spi_idx) noexcept {
  return is_valid_gpio(pin) && spi_instance(pin) == spi_idx && (pin % 4u) == 3u;
}

// ADC: GPIO 26..29 map to ADC channels 0..3
constexpr bool is_adc_pin(unsigned pin) noexcept { return pin >= 26u && pin <= 29u; }
constexpr unsigned adc_channel(unsigned pin) noexcept { return pin - 26u; }

// Clocks (F8): outputs CLK_GPOUT0..3 on GPIO 21, 23, 24 and 25; inputs CLK_GPIN0 and 1 on GPIO 20 and 22
constexpr bool is_clock_out_pin(unsigned pin) noexcept { return pin == 21u || (pin >= 23u && pin <= 25u); }
constexpr unsigned clock_out_index(unsigned pin) noexcept { return pin == 21u ? 0u : pin - 22u; }

}  // namespace rp2040::pinmap

#endif
