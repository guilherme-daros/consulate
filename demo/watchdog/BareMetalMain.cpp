#include <chrono>
#include <cstdint>

#include "consulate/io/Commands.hpp"
#include "consulate/io/Format.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/Watchdog.hpp"
#include "rp2040/usb/UsbSerial.hpp"

using namespace consulate;

struct consulate::io::DefaultSink {
  using type = rp2040::usb::UsbSerial;
};

struct consulate::io::DefaultSource {
  using type = rp2040::usb::UsbSerial;
};

// Standalone bare-metal RP2040 Watchdog demo (zero pico-sdk, zero newlib).
// Demonstrates persistent SCRATCH0 boot counting across watchdog resets,
// timeout vs software reboot detection, and live countdown readout.

using namespace std::chrono_literals;

namespace {

inline constexpr std::uint32_t kScratchMagic = 0xC0501A7Eu;

void print_banner(const auto& wdt, std::uint32_t boot_count) {
  const char* cause = "POWER-ON / RUN RESET";
  if (wdt.enable_caused_reboot()) {
    cause = "WATCHDOG TIMEOUT (unfed!)";
  } else if (wdt.caused_reboot()) {
    cause = "SOFTWARE WATCHDOG REBOOT";
  }
  io::println();
  io::println("=== Consulate Bare-Metal RP2040 Watchdog Demo ===");
  io::println("Boot #{} | reboot_cause={}", boot_count, cause);
  io::println("Watchdog armed for 3000 ms (fed every 500 ms).");
}

}  // namespace

int main() {
  rp2040::board::pico::OnboardLed led;
  led.init(/*initial_on=*/false);
  rp2040::hal::Timer timer;
  rp2040::hal::Watchdog watchdog;

  // Persist a boot counter in SCRATCH0 (validated by magic in SCRATCH1) across watchdog resets.
  std::uint32_t boot_count = 1u;
  if (watchdog.read_scratch<1>() == kScratchMagic) {
    boot_count = watchdog.read_scratch<0>() + 1u;
  } else {
    watchdog.write_scratch<1>(kScratchMagic);
  }
  watchdog.write_scratch<0>(boot_count);

  rp2040::usb::UsbSerial usb;

  // Arm watchdog for 3 seconds (long enough to observe countdown cleanly).
  watchdog.enable(3000ms, /*pause_on_debug=*/true);

  bool was_connected = false;
  bool simulate_hang = false;

  auto commands = io::CommandTable{
      io::Command{"h", "hang (starve watchdog)",
                  [&] {
                    simulate_hang = true;
                    io::println("Simulating hang — stopped feeding watchdog! Expect reboot in ~3s...");
                  }},
      io::Command{"r", "reboot now",
                  [&] {
                    io::println("Triggering clean software watchdog reboot in 100 ms...");
                    watchdog.reboot(100u);
                  }},
      io::Command{"s", "status",
                  [&] {
                    io::println("boot=#{} remaining={} ms | hanging={}", boot_count, watchdog.time_remaining_ms(),
                                simulate_hang ? "YES" : "NO");
                  }},
      io::HelpCommand{"?"},
  };
  std::uint64_t last_feed_us = timer.now_us();
  std::uint64_t last_log_us = timer.now_us();

  while (true) {
    usb.poll();

    const std::uint64_t now = timer.now_us();
    const bool connected = usb.connected();

    if (connected && !was_connected) {
      was_connected = true;
      print_banner(watchdog, boot_count);
      commands.print_help();
    } else if (!connected && was_connected) {
      was_connected = false;
    }

    commands.poll();

    if (!simulate_hang && (now - last_feed_us) >= 500'000u) {
      last_feed_us = now;
      watchdog.update();
      led.toggle();
    }

    if (connected && (now - last_log_us) >= 1'000'000u) {
      last_log_us = now;
      io::println("[boot #{}] remaining={} ms | state={}", boot_count, watchdog.time_remaining_ms(),
                  simulate_hang ? "STARVING" : "FED");
    }
  }
}
