#include <gtest/gtest.h>

#include <array>

#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/PinPlan.hpp"
#include "rp2040/hal/Pwm.hpp"

namespace {

namespace hal = rp2040::hal;
namespace pico = rp2040::board::pico;

static_assert(hal::pins_are_exclusive());
static_assert(hal::pins_are_exclusive<pico::Uart0, pico::Uart1, pico::I2c0, pico::I2c1, pico::Spi0, pico::Spi1,
                                      pico::I2s0, pico::I2s0MasterClock, pico::LedPin>());

// Every port lists exactly its pins: one left out would make the check pass silently.
static_assert(hal::GpioPin<7>::kPins == std::array{7u});
static_assert(hal::PwmOutput<25>::kPins == std::array{25u});
static_assert(pico::Uart0::kPins == std::array{0u, 1u});
static_assert(pico::I2c0::kPins == std::array{4u, 5u});
static_assert(pico::Spi0::kPins == std::array{18u, 19u, 16u});
static_assert(pico::Spi0Slave::kPins == std::array{18u, 19u, 16u, 17u});
static_assert(pico::I2s0::kPins == std::array{20u, 21u, 2u, 3u});
static_assert(pico::I2s0MasterClock::kPins == std::array{22u});

static_assert(hal::first_shared_pin<pico::Uart0, pico::I2c0>() == hal::kNoSharedPin);
static_assert(hal::first_shared_pin<pico::Uart0, hal::GpioPin<1>>() == 1u);
static_assert(hal::first_shared_pin<pico::I2c0, pico::I2c0>() == 4u, "the same port listed twice is a conflict");
static_assert(hal::first_shared_pin<pico::Spi0, pico::Spi0Slave>() == 18u);
static_assert(hal::first_shared_pin<pico::LedPin, hal::PwmOutput<pico::kLedPin>>() == pico::kLedPin);
// I2S takes BCLK and the pin after it (LRCLK).
static_assert(hal::first_shared_pin<pico::I2s0, hal::GpioPin<pico::kDefaultI2sLrclkPin>>() ==
              pico::kDefaultI2sLrclkPin);
static_assert(hal::first_shared_pin<pico::I2s0MasterClock, hal::GpioPin<pico::kDefaultI2sMclkPin>>() ==
              pico::kDefaultI2sMclkPin);

TEST(PinPlan, ReportsTheFirstSharedPinInListingOrder) {
  constexpr auto shared = hal::first_shared_pin<hal::GpioPin<7>, hal::GpioPin<3>, hal::GpioPin<3>, hal::GpioPin<7>>();
  EXPECT_EQ(shared, 3u);
}

}  // namespace
