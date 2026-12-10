#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Timer.hpp"

using namespace std::chrono_literals;

int main() {
  rp2040::board::pico::OnboardLed led;
  rp2040::hal::Timer timer;

  led.init(/*initial_on=*/false);

  while (true) {
    led.toggle();
    timer.busy_wait(500ms);
  }
}
