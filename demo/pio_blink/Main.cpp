// The LED blinked by a PIO state machine, with the CPU only counting the edges it sees on the pin.
//   [1] 1 Hz   [t] 100 Hz   [k] 10 kHz (LED looks half lit)
// Each command then counts rising edges for one second and ends in ok or FAIL.

#include <cstdint>

#include "blink.pio.hpp"
#include "consulate/io/Commands.hpp"
#include "consulate/io/EdgeDetector.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/time/Chrono.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/board/StatusLed.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/Pio.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/regs/types/Resets.hpp"
#include "rp2040/usb/UsbSerial.hpp"

struct consulate::io::DefaultSink {
  using type = rp2040::usb::UsbSerial;
};

namespace io = consulate::io;
using namespace std::chrono_literals;

namespace {

constexpr auto kSettleUs = std::uint64_t{500'000u};
constexpr auto kPin = rp2040::board::kStatusLedPin;

using Sm = rp2040::hal::PioStateMachine<0, 0>;

void blink(Sm& sm, std::uint8_t offset, std::uint32_t hz) {
  auto pin = rp2040::hal::GpioPin<kPin>{};
  auto cfg = rp2040::hal::pio_program_config(pio_programs::kBlink, offset);
  cfg.set_base = kPin;
  cfg.set_count = 1u;
  sm.configure(cfg, offset);
  sm.set_consecutive_pindirs(kPin, 1u, true);
  sm.set_pins(kPin, 1u, false);
  Sm::take_pin(pin);
  sm.set_enabled(true);  // waits for the delay count with the pin low

  // Start watching before the count goes in, or the first edge is over before the first look.
  const auto timer = rp2040::hal::Timer{};
  auto was_high = pin.read_in();
  auto edges = std::uint32_t{0u};
  const auto start = timer.now_us();
  (void)sm.try_put(rp2040::board::pico::kDefaultSysClockHz / (2u * hz) - 3u);
  while (timer.now_us() - start < 1'000'000u) {
    const auto high = pin.read_in();
    edges += (high && !was_high) ? 1u : 0u;
    was_high = high;
  }
  const auto ok = edges >= 1u && edges + 1u >= hz && edges <= hz + 1u;
  io::println("  {} Hz: {} rising edges in 1 s {}", hz, edges, ok ? "ok" : "FAIL");
}

}  // namespace

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo = info::entries<info::Description<"Blinks the LED from a PIO state machine">,
                                     info::Pins<"LED", rp2040::hal::GpioPin<kPin>>>;

int main() {
  rp2040::hal::Resets{}.reset_unreset_block_blocking<rp2040::hal::ResetBlock::Pio0>();
  auto block = rp2040::hal::PioBlock<0>{};
  auto sm = Sm{};
  const auto offset = block.load_program(pio_programs::kBlink).value_or(0u);
  auto timer = rp2040::hal::Timer{};
  auto usb = rp2040::usb::UsbSerial{};

  auto commands = io::CommandTable{
      io::Command{"1", "blink at 1 Hz",
                  [&] {
                    blink(sm, offset, 1u);
                  }},
      io::Command{"t", "blink at 100 Hz",
                  [&] {
                    blink(sm, offset, 100u);
                  }},
      io::Command{"k", "blink at 10 kHz",
                  [&] {
                    blink(sm, offset, 10'000u);
                  }},
      io::HelpCommand{"h"},
  };

  auto link = io::EdgeDetector{};
  auto greet_at = std::uint64_t{0u};  // 0 = nothing pending

  while (true) {
    usb.poll();
    const auto connected = usb.connected();
    if (link.update(connected) == io::Edge::Rising) {
      greet_at = timer.now_us() + kSettleUs;
    }
    if (!connected || greet_at != 0u) {
      while (usb.read_byte()) {
      }
    } else {
      commands.poll(usb);
    }
    if (connected && greet_at != 0u && timer.now_us() >= greet_at) {
      greet_at = 0u;
      io::println();
      io::println("=== Consulate PIO Blink Demo ===");
      commands.print_help();
    }
  }
}
