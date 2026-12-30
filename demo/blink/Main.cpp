#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Board.hpp"
#include "rp2040/hal/Timer.hpp"

using namespace std::chrono_literals;

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo = info::entries<info::Description<"Blinks the LED">, rp2040::board::LedInfo>;

int main() {
  rp2040::board::current::OnboardLed led;
  rp2040::hal::Timer timer;

  led.init(/*initial_on=*/false);

  while (true) {
    led.toggle();
    timer.busy_wait(500ms);
  }
}
