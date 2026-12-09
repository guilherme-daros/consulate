#include <gtest/gtest.h>

#include "drivers/Concepts.hpp"
#include "drivers/Led.hpp"

namespace {

// Minimal chip-agnostic mock pin proving drivers::Led has zero RP2040 dependency.
struct MockOutputPin {
  bool initialized = false;
  bool level = false;

  void init_output(bool initial_high) noexcept {
    initialized = true;
    level = initial_high;
  }

  void write(bool high) noexcept { level = high; }
  void toggle() noexcept { level = !level; }
  bool read_out() const noexcept { return level; }
};

static_assert(drivers::OutputPin<MockOutputPin>);

}  // namespace

TEST(DriversLedTest, ActiveHighLedControlsMockPin) {
  drivers::Led<MockOutputPin, drivers::LedPolarity::ActiveHigh> led;

  led.init(/*initial_on=*/false);
  EXPECT_TRUE(led.pin().initialized);
  EXPECT_FALSE(led.is_on());
  EXPECT_FALSE(led.pin().level);

  led.on();
  EXPECT_TRUE(led.is_on());
  EXPECT_TRUE(led.pin().level);

  led.toggle();
  EXPECT_FALSE(led.is_on());

  led.set(true);
  EXPECT_TRUE(led.is_on());

  led.off();
  EXPECT_FALSE(led.is_on());
}

TEST(DriversLedTest, ActiveLowLedInvertsPinLevel) {
  drivers::Led<MockOutputPin, drivers::LedPolarity::ActiveLow> led;

  led.init(/*initial_on=*/false);
  EXPECT_FALSE(led.is_on());
  EXPECT_TRUE(led.pin().level);  // Active-low OFF -> pin HIGH

  led.on();
  EXPECT_TRUE(led.is_on());
  EXPECT_FALSE(led.pin().level);  // Active-low ON -> pin LOW

  led.toggle();
  EXPECT_FALSE(led.is_on());
  EXPECT_TRUE(led.pin().level);
}
