#ifndef CONSULATE_RP2040_BOARD_PICO_HPP
#define CONSULATE_RP2040_BOARD_PICO_HPP

#include <cstdint>
#include <initializer_list>

#include "drivers/Led.hpp"
#include "mmio/AtomicOps.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/I2s.hpp"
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

// The second block of each kind, on pins that none of the first blocks use, so all six can run at once.
inline constexpr unsigned kDefaultUart1TxPin = 8u;
inline constexpr unsigned kDefaultUart1RxPin = 9u;
inline constexpr unsigned kDefaultI2c1SdaPin = 6u;
inline constexpr unsigned kDefaultI2c1SclPin = 7u;
inline constexpr unsigned kDefaultSpi1SckPin = 10u;
inline constexpr unsigned kDefaultSpi1TxPin = 11u;
inline constexpr unsigned kDefaultSpi1RxPin = 12u;
inline constexpr unsigned kDefaultSpi1CsnPin = 13u;

// I2S audio (the chip has no I2S block, so the pins are free choice). LRCLK is the pin after BCLK.
inline constexpr unsigned kDefaultI2sBclkPin = 2u;
inline constexpr unsigned kDefaultI2sLrclkPin = kDefaultI2sBclkPin + 1u;
inline constexpr unsigned kDefaultI2sDoutPin = 20u;
inline constexpr unsigned kDefaultI2sDinPin = 21u;
inline constexpr unsigned kDefaultI2sMclkPin = 22u;

template <typename AtomicOps = mmio::Rp2040AtomicOps>
using OnboardLed = drivers::Led<hal::GpioPin<kLedPin, AtomicOps>, drivers::LedPolarity::ActiveHigh>;

using Uart0 = hal::NativeUart<0, kDefaultUart0TxPin, kDefaultUart0RxPin>;
using I2c0 = hal::NativeI2c<0, kDefaultI2c0SdaPin, kDefaultI2c0SclPin>;
using Spi0 = hal::NativeSpi<0, kDefaultSpi0SckPin, kDefaultSpi0TxPin, kDefaultSpi0RxPin>;
using Spi0Slave = hal::NativeSpiSlave<0, kDefaultSpi0SckPin, kDefaultSpi0TxPin, kDefaultSpi0RxPin, kDefaultSpi0CsnPin>;

using Uart1 = hal::NativeUart<1, kDefaultUart1TxPin, kDefaultUart1RxPin>;
using I2c1 = hal::NativeI2c<1, kDefaultI2c1SdaPin, kDefaultI2c1SclPin>;
using Spi1 = hal::NativeSpi<1, kDefaultSpi1SckPin, kDefaultSpi1TxPin, kDefaultSpi1RxPin>;
using Spi1Slave = hal::NativeSpiSlave<1, kDefaultSpi1SckPin, kDefaultSpi1TxPin, kDefaultSpi1RxPin, kDefaultSpi1CsnPin>;

// PIO0 state machines 0 (data) and 1 (master clock), DMA channels 0..3.
using I2s0 = hal::I2s<0, 0, kDefaultI2sDoutPin, kDefaultI2sDinPin, kDefaultI2sBclkPin>;
using I2s0MasterClock = hal::I2sMasterClock<0, 1, kDefaultI2sMclkPin>;

namespace detail {
constexpr bool all_distinct(std::initializer_list<unsigned> pins) {
  for (auto a = pins.begin(); a != pins.end(); ++a) {
    for (auto b = a + 1; b != pins.end(); ++b) {
      if (*a == *b) {
        return false;
      }
    }
  }
  return true;
}
}  // namespace detail

// The defaults above are a board plan, so the board checks it: no pin may serve two ports (the LED included).
static_assert(detail::all_distinct({kLedPin,
                                    kDefaultUart0TxPin,
                                    kDefaultUart0RxPin,
                                    kDefaultUart1TxPin,
                                    kDefaultUart1RxPin,
                                    kDefaultI2c0SdaPin,
                                    kDefaultI2c0SclPin,
                                    kDefaultI2c1SdaPin,
                                    kDefaultI2c1SclPin,
                                    kDefaultSpi0RxPin,
                                    kDefaultSpi0CsnPin,
                                    kDefaultSpi0SckPin,
                                    kDefaultSpi0TxPin,
                                    kDefaultSpi1SckPin,
                                    kDefaultSpi1TxPin,
                                    kDefaultSpi1RxPin,
                                    kDefaultSpi1CsnPin,
                                    kDefaultI2sBclkPin,
                                    kDefaultI2sLrclkPin,
                                    kDefaultI2sDoutPin,
                                    kDefaultI2sDinPin,
                                    kDefaultI2sMclkPin}),
              "two default ports of the Pico board share a pin");

}  // namespace rp2040::board::pico

#endif
