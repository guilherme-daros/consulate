#include <gtest/gtest.h>

#include <expected>
#include <utility>
#include <vector>

#include "drivers/Led.hpp"
#include "rp2040/board/PicoW.hpp"
#include "rp2040/hal/PinPlan.hpp"
#include "rp2040/wifi/Cyw43.hpp"

namespace {

namespace board = rp2040::board;
using rp2040::wifi::Cyw43Error;

struct FakeRadio {
  static constexpr unsigned kGpioCount = 3u;
  static inline bool works = true;
  static inline bool running = false;
  static inline std::vector<std::pair<unsigned, bool>> writes;

  static void reset(bool chip_works) {
    works = chip_works;
    running = false;
    writes.clear();
  }

  static std::expected<void, Cyw43Error> start() noexcept {
    if (!works) {
      return std::unexpected(Cyw43Error::NoResponse);
    }
    running = true;
    return {};
  }
  static bool started() noexcept { return running; }
  static std::expected<void, Cyw43Error> write_gpio(unsigned gpio, bool high) noexcept {
    writes.emplace_back(gpio, high);
    return {};
  }
};

using Pin = rp2040::wifi::Cyw43GpioPin<board::pico_w::kLedWlGpio, FakeRadio>;
using Writes = std::vector<std::pair<unsigned, bool>>;

}  // namespace

TEST(Rp2040PicoWTest, LedInitStartsTheChipAndSetsTheLevel) {
  FakeRadio::reset(true);
  auto led = drivers::Led<Pin>{};
  led.init();
  EXPECT_TRUE(FakeRadio::running);
  led.toggle();
  EXPECT_TRUE(led.is_on());
  led.off();
  EXPECT_EQ(FakeRadio::writes, (Writes{{0u, false}, {0u, true}, {0u, false}}));
}

TEST(Rp2040PicoWTest, WritingTheSameLevelAgainAsksNothingOfTheChip) {
  FakeRadio::reset(true);
  auto led = drivers::Led<Pin>{};
  led.init(true);
  led.on();
  led.on();
  EXPECT_EQ(FakeRadio::writes, (Writes{{0u, true}}));
}

TEST(Rp2040PicoWTest, LedWithoutAChipOnlyRemembersItsLevel) {
  FakeRadio::reset(false);
  auto led = drivers::Led<Pin>{};
  led.init();
  led.toggle();
  EXPECT_TRUE(led.is_on());
  EXPECT_TRUE(FakeRadio::writes.empty());
}

TEST(Rp2040PicoWTest, TheChipsPinsAreReserved) {
  using rp2040::hal::first_shared_pin;
  using rp2040::hal::GpioPin;
  static_assert(first_shared_pin<board::pico_w::LedPin, GpioPin<25>>() == 25u);  // the Pico's LED
  static_assert(first_shared_pin<board::pico_w::LedPin, GpioPin<29>>() == 29u);
  static_assert(first_shared_pin<board::pico_w::LedPin, GpioPin<22>, GpioPin<26>>() == rp2040::hal::kNoSharedPin);
}
