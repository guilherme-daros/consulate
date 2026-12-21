#ifndef CONSULATE_RP2040_BOARD_PICO_HPP
#define CONSULATE_RP2040_BOARD_PICO_HPP

#include <cstdint>

#include "drivers/Led.hpp"
#include "mmio/AtomicOps.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/NativeI2c.hpp"
#include "rp2040/hal/NativeSpi.hpp"
#include "rp2040/hal/NativeUart.hpp"

// Board-level definitions for the standard Raspberry Pi Pico (RP2040): which pins the default UART/I2C/SPI use (the
// same ones pico-sdk defaults to). The chip-level rules about which pins a block may use stay in hal/; the simulated
// board the host tests use (tests/support/SimulatedBoard.hpp) takes these same pin numbers, so tests and firmware
// agree.

namespace rp2040::board::pico {

inline constexpr std::uint32_t kXoscHz = 12'000'000u;
inline constexpr std::uint32_t kDefaultSysClockHz = 125'000'000u;

inline constexpr unsigned kLedPin = 25u;
inline constexpr unsigned kDefaultUart0TxPin = 0u;
inline constexpr unsigned kDefaultUart0RxPin = 1u;
inline constexpr unsigned kDefaultI2c0SdaPin = 4u;
inline constexpr unsigned kDefaultI2c0SclPin = 5u;
inline constexpr unsigned kDefaultSpi0RxPin = 16u;
inline constexpr unsigned kDefaultSpi0CsnPin = 17u;
inline constexpr unsigned kDefaultSpi0SckPin = 18u;
inline constexpr unsigned kDefaultSpi0TxPin = 19u;

template <typename AtomicOps = mmio::Rp2040AtomicOps>
using OnboardLed = drivers::Led<hal::GpioPin<kLedPin, AtomicOps>, drivers::LedPolarity::ActiveHigh>;

using Uart0 = hal::NativeUart<0, kDefaultUart0TxPin, kDefaultUart0RxPin>;
using I2c0 = hal::NativeI2c<0, kDefaultI2c0SdaPin, kDefaultI2c0SclPin>;
using Spi0 = hal::NativeSpi<0, kDefaultSpi0SckPin, kDefaultSpi0TxPin, kDefaultSpi0RxPin>;
using Spi0Slave = hal::NativeSpiSlave<0, kDefaultSpi0SckPin, kDefaultSpi0TxPin, kDefaultSpi0RxPin, kDefaultSpi0CsnPin>;

}  // namespace rp2040::board::pico

#endif
