#include <chrono>
#include <cstdint>

#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/Watchdog.hpp"
#include "rp2040/usb/UsbSerial.hpp"

// Standalone bare-metal RP2040 Watchdog demo (zero pico-sdk, zero newlib).
// Demonstrates persistent SCRATCH0 boot counting across watchdog resets,
// timeout vs software reboot detection, and live countdown readout.

using namespace std::chrono_literals;

namespace {

inline constexpr std::uint32_t kScratchMagic = 0xC0501A7Eu;

void print_banner(const rp2040::usb::UsbSerial& usb, const auto& wdt, std::uint32_t boot_count) {
  usb.writeln();
  usb.writeln("=== Consulate Bare-Metal RP2040 Watchdog Demo ===");
  usb.write_all("Boot #");
  usb.write_uint(boot_count);
  usb.write_all(" | reboot_cause=");
  if (wdt.enable_caused_reboot()) {
    usb.writeln("WATCHDOG TIMEOUT (unfed!)");
  } else if (wdt.caused_reboot()) {
    usb.writeln("SOFTWARE WATCHDOG REBOOT");
  } else {
    usb.writeln("POWER-ON / RUN RESET");
  }
  usb.writeln("Watchdog armed for 3000 ms (fed every 500 ms).");
  usb.writeln("Commands: [h]ang (starve watchdog), [r]eboot now, [s]tatus");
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
  std::uint64_t last_feed_us = timer.now_us();
  std::uint64_t last_log_us = timer.now_us();

  while (true) {
    usb.poll();

    const std::uint64_t now = timer.now_us();
    const bool connected = usb.connected();

    if (connected && !was_connected) {
      was_connected = true;
      print_banner(usb, watchdog, boot_count);
    } else if (!connected && was_connected) {
      was_connected = false;
    }

    while (const auto byte = usb.read_byte()) {
      switch (*byte) {
        case 'h':
        case 'H':
          simulate_hang = true;
          usb.writeln("Simulating hang — stopped feeding watchdog! Expect reboot in ~3s...");
          break;
        case 'r':
        case 'R':
          usb.writeln("Triggering clean software watchdog reboot in 100 ms...");
          watchdog.reboot(100u);
          break;
        case 's':
        case 'S':
          usb.write_all("boot=#");
          usb.write_uint(boot_count);
          usb.write_all(" remaining=");
          usb.write_uint(watchdog.time_remaining_ms());
          usb.write_all(" ms | hanging=");
          usb.writeln(simulate_hang ? "YES" : "NO");
          break;
        default:
          break;
      }
    }

    if (!simulate_hang && (now - last_feed_us) >= 500'000u) {
      last_feed_us = now;
      watchdog.update();
      led.toggle();
    }

    if (connected && (now - last_log_us) >= 1'000'000u) {
      last_log_us = now;
      usb.write_all("[boot #");
      usb.write_uint(boot_count);
      usb.write_all("] remaining=");
      usb.write_uint(watchdog.time_remaining_ms());
      usb.write_all(" ms | state=");
      usb.writeln(simulate_hang ? "STARVING" : "FED");
    }
  }
}
