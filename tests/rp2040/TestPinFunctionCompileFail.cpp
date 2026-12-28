#include "rp2040/hal/ClockOutput.hpp"
#include "rp2040/hal/Pwm.hpp"

#if defined(TEST_FAIL_PWM_INPUT_CHANNEL_A)
constexpr auto kSlice = rp2040::hal::PwmInput<20>::kSlice;
#endif

#if defined(TEST_FAIL_CLOCK_OUTPUT_PIN)
constexpr auto kClock = rp2040::hal::ClockOutput<22>::kClock;
#endif

int main() { return 0; }
