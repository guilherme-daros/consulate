#include <cstdint>

#include "consulate/time/Chrono.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Pwm.hpp"
#include "rp2040/hal/Timer.hpp"

using namespace std::chrono_literals;

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo = info::entries<info::Description<"Fades the LED with PWM">,
                                     info::Port<rp2040::hal::PwmOutput<rp2040::board::pico::kLedPin>>>;

int main() {
  // GP25 (onboard LED) -> compile-time deduced PWM Slice 4, Channel B
  rp2040::hal::PwmOutput<rp2040::board::pico::kLedPin> led_pwm;
  rp2040::hal::Timer timer;

  // 125 MHz / (4 * 65536) ~= 477 Hz PWM carrier (flicker-free LED dimming)
  led_pwm.init({.wrap = 65535u, .div_int = 4u});

  std::uint16_t step = 0;
  bool rising = true;

  while (true) {
    // Quadratic gamma curve for perceptually smooth breathing (0..65025)
    const auto duty = static_cast<std::uint16_t>(step * step);
    led_pwm.set_level(duty);

    if (rising) {
      if (++step == 255u) {
        rising = false;
      }
    } else {
      if (--step == 0u) {
        rising = true;
      }
    }

    timer.busy_wait(10ms);
  }
}
