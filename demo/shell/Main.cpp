#include <chrono>
#include <cstdint>

#include "consulate/io/EdgeDetector.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/shell/Section.hpp"
#include "consulate/shell/Shell.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Adc.hpp"
#include "rp2040/hal/Resets.hpp"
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

// Standalone bare-metal RP2040 interactive shell over USB CDC (U-Boot style).
// Zero pico-sdk, zero newlib, zero printf, zero heap allocation.
//
//   - Line editing (arrows, Home/End, Ctrl-A/E/U/K/W/C), history (Up/Down) and Tab completion
//   - Quoting, `$variable` expansion and `set` / `printenv` / `unset` / `echo` / `history` / `help` built-ins
//   - Two registration styles side by side:
//       * `constexpr shell::Node` in the `consulate_cmds` section: stateless commands declared anywhere,
//         collected by the linker into flash
//       * `shell::TupleRegistry`:    commands that capture state (the LED, the ADC), stored by value
//
// Connect with `./scripts/attach-serial --monitor` (or `tio /dev/ttyACM0`).

namespace {

// ---- Section commands (no captured state) ---------------------------------------------------------------------------

// md <addr> [count]: dump `count` 32-bit words, four per line. Like U-Boot's `md`, it reads whatever address it is
// given. An unmapped address ends in a bus fault, and this demo has no fault handler or watchdog, so the board then
// stays stuck until it is reset or power-cycled. Reading a peripheral FIFO or clear-on-read register (UART DR, SIO
// FIFO) has its usual side effects.
int cmd_md(shell::Args args, io::OutputStream out) {
  const auto address = shell::parse_integer<std::uint32_t>(args[0]);
  if (!address.has_value() || (*address % 4u) != 0u) {
    return shell::invalid_value(out, "addr", args[0], "a 4-byte aligned address, e.g. 0x10000000");
  }
  auto count = std::uint32_t{16u};
  if (args.size() > 1u) {
    const auto parsed = shell::parse_integer<std::uint32_t>(args[1], 1u, 256u);
    if (!parsed.has_value()) {
      return shell::invalid_value(out, "count", args[1], "1..256");
    }
    count = *parsed;
  }
  if (std::uint64_t{*address} + std::uint64_t{count} * 4u > std::uint64_t{0x1'0000'0000u}) {
    return shell::invalid_value(out, args.size() > 1u ? "count" : "address", args[args.size() - 1u],
                                "a range ending at or below 0xFFFFFFFF");
  }
  for (auto index = std::uint32_t{0u}; index < count; ++index) {
    const auto word_address = *address + index * 4u;
    if (index % 4u == 0u) {
      io::print(out, "{:08x}:", word_address);
    }
    const auto value = *reinterpret_cast<const volatile std::uint32_t*>(word_address);
    io::print(out, " {:08x}", value);
    if (index % 4u == 3u || index + 1u == count) {
      out.write("\r\n");
    }
  }
  return shell::kOk;
}

int cmd_uptime(shell::Args, io::OutputStream out) {
  const auto seconds = rp2040::hal::Timer{}.now_us() / 1'000'000u;
  io::print(out, "up {}s\r\n", static_cast<std::uint32_t>(seconds));
  return shell::kOk;
}

int cmd_reset(shell::Args, io::OutputStream out) {
  out.write("Resetting...\r\n");
  rp2040::hal::Watchdog{}.reboot(50u);
  return shell::kOk;
}

// Each node is a `constexpr` object in the `consulate_cmds` section (see consulate/shell/Section.hpp for what each
// attribute does).
[[gnu::used, gnu::section("consulate_cmds"), gnu::aligned(alignof(shell::Node))]]
constexpr shell::Node md_node{"md", "memory display (32-bit words)", "<addr> [count]", 1,
                              2,    &shell::invoke_function<cmd_md>, nullptr,          nullptr,
                              0u};

[[gnu::used, gnu::section("consulate_cmds"), gnu::aligned(alignof(shell::Node))]]
constexpr shell::Node uptime_node{"uptime", "time since boot", "", 0, 0, &shell::invoke_function<cmd_uptime>,
                                  nullptr,  nullptr,           0u};

[[gnu::used, gnu::section("consulate_cmds"), gnu::aligned(alignof(shell::Node))]]
constexpr shell::Node reset_node{"reset", "reboot the chip", "", 0, 0, &shell::invoke_function<cmd_reset>,
                                 nullptr, nullptr,           0u};

}  // namespace

int main() {
  auto led = rp2040::board::pico::OnboardLed{};
  led.init(/*initial_on=*/false);
  auto timer = rp2040::hal::Timer{};

  auto resets = rp2040::hal::Resets{};
  resets.reset_unreset_block_blocking<rp2040::hal::ResetBlock::Adc>();
  auto adc = rp2040::hal::Adc{};
  adc.enable().set_temp_sensor_enabled(true);

  auto usb = rp2040::usb::UsbSerial{};

  // ---- Commands that need the LED / ADC (captured by reference) ----
  auto board = shell::TupleRegistry{
      shell::Command{"led", "control the on-board LED", "<on|off|toggle>", 1, 1,
                     [&](shell::Args args, io::OutputStream out) {
                       const auto choice = shell::parse_choice(args[0], {"on", "off", "toggle"});
                       if (!choice.has_value()) {
                         return shell::kUsage;
                       }
                       switch (*choice) {
                         case 0u:
                           led.set(true);
                           break;
                         case 1u:
                           led.set(false);
                           break;
                         default:
                           led.toggle();
                           break;
                       }
                       io::print(out, "LED is {}\r\n", led.is_on() ? "ON" : "OFF");
                       return shell::kOk;
                     }},
      shell::Command{"temp", "read the die temperature", "", 0, 0,
                     [&](shell::Args, io::OutputStream out) {
                       const auto raw = adc.read_input(rp2040::hal::AdcInput::TempSensor);
                       io::print(out, "temp={:.2f} C (raw={})\r\n", io::Fixed<1>{adc.raw_to_temp_c_x10(raw)}, raw);
                     }},
  };
  auto section = shell::SectionRegistry{};
  auto sh = shell::Shell{board, section};
  sh.set_prompt("pico> ");

  auto link = io::EdgeDetector{};
  auto waiting_blink = time::Periodic{500ms, timer.now_us()};

  while (true) {
    usb.poll();
    const auto connected = usb.connected();

    if (link.update(connected) == io::Edge::Rising) {
      io::println();
      io::println("Consulate RP2040 shell - type 'help' (Tab completes, Up/Down browse history)");
      sh.print_prompt();
    }

    // Slow LED heartbeat while waiting for a terminal to connect.
    if (!connected && waiting_blink.due(timer.now_us())) {
      led.toggle();
    }

    if (connected) {
      sh.poll();
    }
  }
}
