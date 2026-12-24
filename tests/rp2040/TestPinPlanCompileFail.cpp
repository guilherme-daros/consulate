#include <array>

#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/NativeUart.hpp"
#include "rp2040/hal/PinPlan.hpp"

#if defined(TEST_FAIL_PIN_SHARED)
// UART0 on GP0/GP1 and a plain pin on GP1.
static_assert(rp2040::hal::pins_are_exclusive<rp2040::hal::NativeUart<0, 0, 1>, rp2040::hal::GpioPin<1>>());
#endif

#if defined(TEST_FAIL_PIN_OUT_OF_RANGE)
struct PastTheLastGpio {
  static constexpr auto kPins = std::array{30u};
};
static_assert(rp2040::hal::pins_are_exclusive<PastTheLastGpio>());
#endif

int main() { return 0; }
