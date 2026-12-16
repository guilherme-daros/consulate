#include <chrono>
#include <cstdint>

#include "consulate/io/EdgeDetector.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/shell/MemoryDump.hpp"
#include "consulate/shell/Section.hpp"
#include "consulate/shell/Shell.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/boot/FaultReport.hpp"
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

// The RP2040 address ranges that answer a read. Anything else (for example 0x4000, just past the 16 KB boot ROM)
// raises a bus fault. The ranges are coarse: a few gaps inside the peripheral blocks can still fault, which the
// HardFault handler below turns into a report and a reboot. `help md` lists them.
constexpr auto kReadableMemory = shell::MemoryMap{
    shell::MemoryRegion{"rom", 0x0000'0000u, 0x0000'3fffu},  shell::MemoryRegion{"xip", 0x1000'0000u, 0x15ff'ffffu},
    shell::MemoryRegion{"sram", 0x2000'0000u, 0x2004'1fffu}, shell::MemoryRegion{"apb", 0x4000'0000u, 0x4007'ffffu},
    shell::MemoryRegion{"ahb", 0x5000'0000u, 0x503f'ffffu},  shell::MemoryRegion{"sio", 0xd000'0000u, 0xd000'01ffu},
    shell::MemoryRegion{"ppb", 0xe000'0000u, 0xe00f'ffffu},
};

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
constexpr shell::Node md_node{"md",
                              "memory display (32-bit words)",
                              kReadableMemory.usage(),
                              1,
                              2,
                              &shell::invoke_function<shell::memory_display<kReadableMemory>>,
                              nullptr,
                              nullptr,
                              0u};

[[gnu::used, gnu::section("consulate_cmds"), gnu::aligned(alignof(shell::Node))]]
constexpr shell::Node uptime_node{"uptime", "time since boot", "", 0, 0, &shell::invoke_function<cmd_uptime>,
                                  nullptr,  nullptr,           0u};

[[gnu::used, gnu::section("consulate_cmds"), gnu::aligned(alignof(shell::Node))]]
constexpr shell::Node reset_node{"reset", "reboot the chip", "", 0, 0, &shell::invoke_function<cmd_reset>,
                                 nullptr, nullptr,           0u};

}  // namespace

// ---- HardFault handling ---------------------------------------------------------------------------------------------

namespace {

// Runs on the faulting context's stack frame: r0, r1, r2, r3, r12, lr, pc, xPSR. Saves the PC and LR where the next
// boot can find them and reboots through the watchdog. It does not touch USB, which may be what faulted.
[[noreturn]] void report_fault_and_reboot(const std::uint32_t* frame) {
  auto watchdog = rp2040::hal::Watchdog{};
  rp2040::boot::record_fault(watchdog, {.pc = frame[6], .lr = frame[5]});
  watchdog.reboot(0u);
  while (true) {
    asm volatile("wfi");
  }
}

}  // namespace

// Overrides the weak HardFault_Handler of the startup code. A Cortex-M0+ pushes r0-r3, r12, lr, pc and xPSR on entry;
// bit 2 of EXC_RETURN (in lr) says whether that frame is on the main or the process stack. The trampoline passes the
// frame to the C++ function above.
extern "C" [[gnu::naked, gnu::used]] void HardFault_Handler() {
  asm volatile(
      "movs r0, #4\n"
      "mov r1, lr\n"
      "tst r0, r1\n"
      "bne 1f\n"
      "mrs r0, msp\n"
      "b 2f\n"
      "1:\n"
      "mrs r0, psp\n"
      "2:\n"
      "bl %c0\n"
      :
      : "i"(&report_fault_and_reboot));
}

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

  // A HardFault ends in a watchdog reboot; say so once a terminal is listening.
  auto fault = rp2040::boot::take_fault(rp2040::hal::Watchdog{});

  // Terminals (and tools such as ModemManager that probe new serial ports) often send noise just as they attach, and a
  // previous session may have left a half-typed line behind. So for a moment after the link comes up the input is
  // thrown away; only then does the banner and the first prompt appear.
  constexpr auto kSettleTime = 300ms;
  auto link = io::EdgeDetector{};
  auto settle = time::Periodic{kSettleTime, timer.now_us()};
  auto settling = false;
  auto waiting_blink = time::Periodic{500ms, timer.now_us()};

  while (true) {
    usb.poll();
    const auto connected = usb.connected();

    if (link.update(connected) == io::Edge::Rising) {
      settle = time::Periodic{kSettleTime, timer.now_us()};
      settling = true;
      sh.reset_line();
    }
    if (!connected) {
      settling = false;
    }

    // Slow LED heartbeat while waiting for a terminal to connect.
    if (!connected && waiting_blink.due(timer.now_us())) {
      led.toggle();
    }

    if (settling) {
      while (usb.read_byte().has_value()) {
      }
      if (settle.due(timer.now_us())) {
        settling = false;
        io::println();
        io::println("Consulate RP2040 shell - type 'help' (Tab completes, Up/Down browse history)");
        if (fault.has_value()) {
          io::println("*** HardFault at pc=0x{:08x} lr=0x{:08x}; the board was rebooted", fault->pc, fault->lr);
          fault.reset();
        }
        sh.print_prompt();
      }
    } else if (connected) {
      sh.poll();
    }
  }
}
