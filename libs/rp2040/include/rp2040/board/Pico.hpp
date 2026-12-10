#ifndef CONSULATE_RP2040_BOARD_PICO_HPP
#define CONSULATE_RP2040_BOARD_PICO_HPP

#include <cstdint>

#include "drivers/Led.hpp"
#include "mmio/AtomicOps.hpp"
#include "rp2040/hal/Gpio.hpp"

// Board-level definitions for the standard Raspberry Pi Pico (RP2040).

namespace rp2040::board::pico {

inline constexpr std::uint32_t kXoscHz = 12'000'000u;
inline constexpr std::uint32_t kDefaultSysClockHz = 125'000'000u;

inline constexpr unsigned kLedPin = 25u;
inline constexpr unsigned kDefaultUart0TxPin = 0u;
inline constexpr unsigned kDefaultUart0RxPin = 1u;

template <typename AtomicOps = mmio::Rp2040AtomicOps>
using OnboardLed = drivers::Led<hal::GpioPin<kLedPin, AtomicOps>, drivers::LedPolarity::ActiveHigh>;

template <typename AtomicOps = mmio::Rp2040AtomicOps>
using Uart0TxPin = hal::GpioPin<kDefaultUart0TxPin, AtomicOps>;

template <typename AtomicOps = mmio::Rp2040AtomicOps>
using Uart0RxPin = hal::GpioPin<kDefaultUart0RxPin, AtomicOps>;

}  // namespace rp2040::board::pico

#endif
