#include <cstdint>

#include "consulate/io/Commands.hpp"
#include "consulate/io/EdgeDetector.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/time/Chrono.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/StatusLed.hpp"
#include "rp2040/hal/Bootrom.hpp"
#include "rp2040/hal/Flash.hpp"
#include "rp2040/hal/System.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/Watchdog.hpp"
#include "rp2040/usb/UsbSerial.hpp"

using namespace consulate;
using namespace std::chrono_literals;

struct consulate::io::DefaultSink {
  using type = rp2040::usb::UsbSerial;
};

struct consulate::io::DefaultSource {
  using type = rp2040::usb::UsbSerial;
};

// Standalone bare-metal RP2040 system info demo: chip identity, reset cause, flash unique ID, ring-oscillator random
// numbers and double-tap-to-BOOTSEL (two resets within half a second, e.g. a button from RUN to GND).

namespace {

void print_info() {
  const auto system = rp2040::hal::System{};
  const auto chip = system.chip_info();
  io::println("Chip: manufacturer={:#05x} part={} revision={} {} gitref={:#010x}", chip.manufacturer, chip.part,
              chip.revision, chip.fpga ? "FPGA" : "ASIC", chip.git_ref);

  const auto id = rp2040::hal::Flash{}.read_unique_id();
  if (id.has_value()) {
    const auto& b = *id;
    io::println("Flash unique ID: {:02x}{:02x}{:02x}{:02x}{:02x}{:02x}{:02x}{:02x}", b[0], b[1], b[2], b[3], b[4], b[5],
                b[6], b[7]);
  } else {
    io::println("Flash unique ID: read failed");
  }
}

void print_reset_cause() {
  const auto cause = rp2040::hal::System{}.reset_cause();
  const auto watchdog = rp2040::hal::Watchdog{};
  io::println("Last chip reset: power-on={} run-pin={} debugger={}", cause.power_on ? "yes" : "no",
              cause.run_pin ? "yes" : "no", cause.psm_restart ? "yes" : "no");
  io::println("Watchdog rebooted since: {}", watchdog.caused_reboot() ? "yes" : "no");
}

}  // namespace

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo = info::entries<info::Description<"Chip and board identity, reset cause and random numbers">,
                                     info::Pins<"LED", rp2040::board::StatusLedPin>>;

int main() {
  // First thing, so that the second tap is seen however early it comes.
  const auto tapped = rp2040::hal::detect_double_tap(rp2040::hal::__double_tap_slot, [] {
    rp2040::hal::Timer{}.busy_wait_us(rp2040::hal::kDoubleTapWindowUs);
  });
  if (tapped && !rp2040::hal::Watchdog{}.caused_reboot()) {
    rp2040::hal::bootrom::reset_usb_boot(1u << rp2040::board::kStatusLedPin);
  }

  auto led = rp2040::board::StatusLed{};
  led.init(/*initial_on=*/false);
  const auto timer = rp2040::hal::Timer{};
  auto usb = rp2040::usb::UsbSerial{};

  auto commands = io::CommandTable{
      io::Command{"i", "chip identity and flash unique ID",
                  [] {
                    print_info();
                  }},
      io::Command{"c", "what caused the last reset",
                  [] {
                    print_reset_cause();
                  }},
      io::Command{"r", "four random numbers",
                  [] {
                    const auto system = rp2040::hal::System{};
                    for (auto i = 0; i < 4; ++i) {
                      io::println("{:#010x}", system.random_u32());
                    }
                  }},
      io::Command{"w", "reboot through the watchdog",
                  [&] {
                    io::println("Rebooting...");
                    auto watchdog = rp2040::hal::Watchdog{};
                    watchdog.reboot(100u);
                  }},
      io::HelpCommand{"h"},
  };

  auto link = io::EdgeDetector{};
  auto heartbeat = time::Periodic{500ms, timer.now_us()};

  while (true) {
    usb.poll();

    if (link.update(usb.connected()) == io::Edge::Rising) {
      io::println();
      io::println("Consulate RP2040 system demo (tap reset twice for BOOTSEL)");
      print_info();
      print_reset_cause();
      commands.print_help();
    }

    commands.poll();

    if (heartbeat.due(timer.now_us())) {
      led.toggle();
    }
  }
}
