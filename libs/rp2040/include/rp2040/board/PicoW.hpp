#ifndef CONSULATE_RP2040_BOARD_PICO_W_HPP
#define CONSULATE_RP2040_BOARD_PICO_W_HPP

#include <array>

#include "cyw43/Cyw43.hpp"
#include "drivers/Led.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/PinPlan.hpp"

// Board-level definitions for the Raspberry Pi Pico W. The header has the same pins as the Pico's, so the ports are the
// Pico's too. What differs is behind the header: GP23, GP24, GP25 and GP29 go to the CYW43439, and the LED, the supply
// mode and the VBUS sense that the Pico has on such pins are on GPIOs of that chip.

namespace rp2040::board::pico_w {

using pico::kDefaultSysClockHz;
using pico::kXoscHz;

using pico::I2c0;
using pico::I2c1;
using pico::I2s0;
using pico::I2s0MasterClock;
using pico::Spi0;
using pico::Spi0Slave;
using pico::Spi1;
using pico::Spi1Slave;
using pico::Uart0;
using pico::Uart1;

// What the CYW43439 is wired to, on pins that do not reach the header, and what its bus (hal/Gspi.hpp) takes of the
// RP2040: PIO1, and the last DMA channels and TIMER alarm, away from where programs start counting. It has the first 6
// words of that block's program memory.
struct Radio {
  static constexpr unsigned kPowerPin = 23u;  // WL_REG_ON
  static constexpr unsigned kDataPin = 24u;   // gSPI data both ways, and the chip's interrupt request
  static constexpr unsigned kCsPin = 25u;
  static constexpr unsigned kClockPin = 29u;  // also VSYS/3 for the ADC, while the bus is idle
  static constexpr auto kPins = std::array{kPowerPin, kDataPin, kCsPin, kClockPin};  // PinPlan.hpp

  static constexpr unsigned kPio = 1u;
  static constexpr unsigned kStateMachine = 0u;
  static constexpr unsigned kDmaChannel = 10u;  // and the next one
  static constexpr unsigned kAlarm = 3u;        // only for Cyw43::wait()
};

// GPIOs of the CYW43439, not of the RP2040.
inline constexpr unsigned kLedWlGpio = 0u;
inline constexpr unsigned kSupplyPwmWlGpio = 1u;  // high: less ripple on 3V3 at light loads, and less efficient
inline constexpr unsigned kVbusSenseWlGpio = 2u;  // high: powered from USB

// Needs rp2040_cyw43 or rp2040_cyw43_bt. init() starts the wireless chip, and blocks while it loads the firmware.
using OnboardLed = drivers::Led<cyw43::Cyw43GpioPin<kLedWlGpio>, drivers::LedPolarity::ActiveHigh>;

// To list in a pin check: the GPIOs that the LED needs, which are those of the whole wireless chip.
using LedPin = Radio;

static_assert(hal::pins_are_exclusive<LedPin, Uart0, Uart1, I2c0, I2c1, Spi0Slave, Spi1Slave, I2s0, I2s0MasterClock>());

}  // namespace rp2040::board::pico_w

#endif
