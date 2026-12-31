#include <cstdint>
#include <cstdio>

#include "consulate/time/Chrono.hpp"
#include "pico/stdlib.h"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/Watchdog.hpp"

// RP2040 Watchdog demo running on top of pico-sdk USB stdio
// (side-by-side counterpart to demo/watchdog/BareMetalMain.cpp).

using namespace std::chrono_literals;

namespace {

inline constexpr std::uint32_t kScratchMagic = 0xC0501A7Eu;

void print_banner(const auto& wdt, std::uint32_t boot_count) {
  std::printf("\r\n=== Consulate pico-sdk RP2040 Watchdog Demo ===\r\n");
  const char* cause = "POWER-ON / RUN RESET";
  if (wdt.enable_caused_reboot()) {
    cause = "WATCHDOG TIMEOUT (unfed!)";
  } else if (wdt.caused_reboot()) {
    cause = "SOFTWARE WATCHDOG REBOOT";
  }
  std::printf("Boot #%lu | reboot_cause=%s\r\n", static_cast<unsigned long>(boot_count), cause);
  std::printf("Watchdog armed for 3000 ms (fed every 500 ms).\r\n");
  std::printf("Commands: [h]ang (starve watchdog), [r]eboot now, [s]tatus\r\n");
}

void run_command(int ch, auto& watchdog, std::uint32_t boot_count, bool& simulate_hang) {
  switch (ch) {
    case 'h':
    case 'H':
      simulate_hang = true;
      std::printf("Simulating hang — stopped feeding watchdog! Expect reboot in ~3s...\r\n");
      break;
    case 'r':
    case 'R':
      std::printf("Triggering clean software watchdog reboot in 100 ms...\r\n");
      watchdog.reboot(100u);
      break;
    case 's':
    case 'S':
      std::printf("boot=#%lu remaining=%lu ms | hanging=%s\r\n", static_cast<unsigned long>(boot_count),
                  static_cast<unsigned long>(watchdog.time_remaining_ms()), simulate_hang ? "YES" : "NO");
      break;
    default:
      break;
  }
}

// Counts the boots in SCRATCH0, which watchdog resets leave alone; SCRATCH1 tells whether there is a count.
std::uint32_t count_boot(auto& watchdog) {
  std::uint32_t boot_count = 1u;
  if (watchdog.template read_scratch<1>() == kScratchMagic) {
    boot_count = watchdog.template read_scratch<0>() + 1u;
  } else {
    watchdog.template write_scratch<1>(kScratchMagic);
  }
  watchdog.template write_scratch<0>(boot_count);
  return boot_count;
}

}  // namespace

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo = info::entries<info::Description<"Watchdog resets and the boot count that survives them">,
                                     info::Pins<"LED", rp2040::board::pico::LedPin>>;

int main() {
  stdio_init_all();

  rp2040::board::pico::OnboardLed led;
  led.init(/*initial_on=*/false);
  rp2040::hal::Timer timer;
  rp2040::hal::Watchdog watchdog;

  const std::uint32_t boot_count = count_boot(watchdog);

  watchdog.enable(3000ms, /*pause_on_debug=*/true);

  bool was_connected = false;
  bool simulate_hang = false;
  std::uint64_t last_feed_us = timer.now_us();
  std::uint64_t last_log_us = timer.now_us();

  while (true) {
    const std::uint64_t now = timer.now_us();
    const bool connected = stdio_usb_connected();

    if (connected && !was_connected) {
      print_banner(watchdog, boot_count);
    }
    was_connected = connected;

    for (int ch = getchar_timeout_us(0); ch != PICO_ERROR_TIMEOUT; ch = getchar_timeout_us(0)) {
      run_command(ch, watchdog, boot_count, simulate_hang);
    }

    if (!simulate_hang && (now - last_feed_us) >= 500'000u) {
      last_feed_us = now;
      watchdog.update();
      led.toggle();
    }

    if (connected && (now - last_log_us) >= 1'000'000u) {
      last_log_us = now;
      std::printf("[boot #%lu] remaining=%lu ms | state=%s\r\n", static_cast<unsigned long>(boot_count),
                  static_cast<unsigned long>(watchdog.time_remaining_ms()), simulate_hang ? "STARVING" : "FED");
    }

    tight_loop_contents();
  }
}
