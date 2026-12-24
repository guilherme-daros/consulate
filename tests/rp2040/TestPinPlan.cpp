#include <gtest/gtest.h>

#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/PinPlan.hpp"
#include "rp2040/hal/Pwm.hpp"

namespace {

namespace hal = rp2040::hal;
namespace pico = rp2040::board::pico;

static_assert(hal::pins_are_exclusive<>());
static_assert(hal::pins_are_exclusive<pico::Uart0, pico::Uart1, pico::I2c0, pico::I2c1, pico::Spi0, pico::Spi1,
                                      pico::I2s0, pico::I2s0MasterClock, pico::LedPin>());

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
