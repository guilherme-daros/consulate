#include <cstdint>
#include <optional>
#include <string_view>

#include "consulate/io/Format.hpp"
#include "consulate/shell/MemoryDump.hpp"
#include "consulate/shell/Section.hpp"
#include "consulate/shell/Shell.hpp"
#include "consulate/sync/RingBuffer.hpp"
#include "consulate/time/Chrono.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/boot/AppSlot.hpp"
#include "rp2040/boot/FaultReport.hpp"
#include "rp2040/hal/Adc.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/PinClaims.hpp"
#include "rp2040/hal/Pwm.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/Uart.hpp"
#include "rp2040/hal/Watchdog.hpp"
#include "rp2040/regs/types/Resets.hpp"

using namespace consulate;

namespace {

// What the UART has received and the shell has not read yet. The shell is busy while it writes, far longer than the
// UART's 32-byte FIFO lasts, so an interrupt moves the input here. A paste longer than this can still lose its end.
sync::RingBuffer<std::uint8_t, 2048> g_received;

// The console: UART0 on GP0 (TX) / GP1 (RX), 115200 8N1, as the bootloader's.
struct Console {
  static constexpr std::string_view kLineEnding = "\r\n";

  static rp2040::board::pico::Uart0& uart() noexcept {
    static auto instance = rp2040::board::pico::Uart0{};
    return instance;
  }
  static void write(std::string_view text) noexcept { uart().puts(text); }

  static std::optional<std::uint8_t> read_byte() noexcept { return g_received.try_pop(); }

  // The interrupt handler. Bytes that arrived damaged are dropped, as is what no longer fits.
  static void on_received() noexcept {
    while (uart().is_readable()) {
      const auto frame = uart().read_frame_blocking();
      if (!frame.has_error()) {
        (void)g_received.try_push(frame.data);
      }
    }
  }

  // Raises the interrupt when the FIFO fills past an eighth, or when a few bytes have sat in it for a moment.
  static void listen() noexcept {
    auto nvic = rp2040::hal::Nvic{};
    nvic.set_handler<rp2040::hal::Irq::Uart0>(on_received);
    uart().set_irqs_enabled(/*rx_has_data=*/true, /*tx_needs_data=*/false);
    nvic.enable<rp2040::hal::Irq::Uart0>();
  }
};

}  // namespace

struct consulate::io::DefaultSink {
  using type = Console;
};

struct consulate::io::DefaultSource {
  using type = Console;
};

// Standalone bare-metal RP2040 interactive shell over UART0 (U-Boot style).
// Zero pico-sdk, zero newlib, zero printf, zero heap allocation.
//
//   - Line editing (arrows, Home/End, Ctrl-A/E/U/K/W/C), history (Up/Down) and Tab completion
//   - Quoting, `$variable` expansion and `set` / `printenv` / `unset` / `echo` / `history` / `help` built-ins
//   - Two registration styles side by side:
//       * `constexpr shell::Node` in the `consulate_cmds` section: stateless commands declared anywhere,
//         collected by the linker into flash
//       * `shell::TupleRegistry`:    commands that capture state (the LED, the ADC), stored by value
//
// Connect a USB-serial adapter or debug probe to GP0 / GP1 and run `./scripts/monitor <its port>`. Press Enter for a
// prompt if the program was already running.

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

// ---- Application slots (see rp2040/boot/SlotTable.hpp) ----
//
// The bootloader activates an update as a trial; this app confirms itself once a command has succeeded (so the console
// works both ways), or by hand with `slot confirm`. Bytes alone do not count: the flashing scripts' probes and noise on
// the line arrive as bytes too. Booting it without ever running a command lets the bootloader roll back.

constexpr std::string_view state_name(rp2040::boot::SlotState state) {
  using rp2040::boot::SlotState;
  switch (state) {
    case SlotState::Empty:
      return "empty";
    case SlotState::Written:
      return "written";
    case SlotState::Trial:
      return "trial";
    case SlotState::Confirmed:
      return "confirmed";
    case SlotState::Bad:
      return "bad";
  }
  return "?";
}

int cmd_slot(shell::Args args, io::OutputStream out) {
  const auto choice = shell::parse_choice(args[0], {"status", "confirm", "rollback"});
  if (!choice.has_value()) {
    return shell::kUsage;
  }
  const auto table = rp2040::boot::read_table();
  if (!table.has_value()) {
    out.write("no slot table (this image was not started by the bootloader)\r\n");
    return shell::kFail;
  }
  const auto running = rp2040::boot::slot_containing(*table, rp2040::boot::running_image_address());
  switch (*choice) {
    case 0u:
      for (auto i = std::uint8_t{0u}; i < table->slot_count; ++i) {
        const auto& slot = table->slots[i];
        io::print(out, "{} 0x{:08x} {:>4}K {:<9}", static_cast<char>('A' + i),
                  static_cast<std::uint32_t>(rp2040::hal::kFlashXipBase) + slot.offset, slot.size / 1024u,
                  state_name(slot.state));
        if (slot.state == rp2040::boot::SlotState::Trial) {
          io::print(out, " ({} boots left)", slot.boots_left);
        }
        io::print(out, "{}{}{}\r\n", i == table->active ? " active" : "", i == table->fallback ? " fallback" : "",
                  running == i ? " <- running" : "");
      }
      return shell::kOk;
    case 1u:
      if (!rp2040::boot::confirm()) {
        out.write("cannot confirm: this is not the active slot, or it is not in trial\r\n");
        return shell::kFail;
      }
      out.write("confirmed\r\n");
      return shell::kOk;
    default:
      if (!rp2040::boot::rollback()) {
        out.write("cannot roll back: no confirmed slot to return to, or this is not the active slot\r\n");
        return shell::kFail;
      }
      out.write("rolled back; rebooting\r\n");
      rp2040::hal::Watchdog{}.reboot(50u);
      return shell::kOk;
  }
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
constexpr shell::Node slot_node{"slot",
                                "application slots: show the table, confirm this update, or go back",
                                "<status|confirm|rollback>",
                                1,
                                1,
                                &shell::invoke_function<cmd_slot>,
                                nullptr,
                                nullptr,
                                0u};

[[gnu::used, gnu::section("consulate_cmds"), gnu::aligned(alignof(shell::Node))]]
constexpr shell::Node reset_node{"reset", "reboot the chip", "", 0, 0, &shell::invoke_function<cmd_reset>,
                                 nullptr, nullptr,           0u};

}  // namespace

// What the HardFault handler recorded: enough to find the faulting line (`arm-none-eabi-addr2line -e <elf> <pc>`) and
// to see which register held the bad address.
static void print_fault(const rp2040::boot::FaultReport& fault) {
  io::println("*** HardFault; the board was rebooted");
  if (const auto bad = rp2040::boot::bad_value(fault); bad.has_value()) {
    if (bad->op == mmio::BadValueOp::Shifted) {
      io::println("    value {} does not fit bits {}:{} (shifted(): register unknown)", bad->value, bad->high_bit,
                  bad->low_bit);
    } else {
      io::println("    value {} does not fit bits {}:{} of register 0x{:08x} ({})", bad->value, bad->high_bit,
                  bad->low_bit, bad->address, rp2040::boot::name(bad->op));
    }
  }
  if (const auto conflict = rp2040::boot::pin_claimed_twice(fault); conflict.has_value()) {
    io::println("    GP{} was claimed at 0x{:08x} while it already had an owner", conflict->pin, conflict->claimed_at);
  }
  io::println("    pc=0x{:08x} lr=0x{:08x} sp=0x{:08x} xpsr=0x{:08x}", fault.pc, fault.lr, fault.sp, fault.xpsr);
  io::println("    r0=0x{:08x} r1=0x{:08x} r2=0x{:08x} r3=0x{:08x} r12=0x{:08x}", fault.r0, fault.r1, fault.r2,
              fault.r3, fault.r12);
}

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo =
    info::entries<info::Description<"Command shell over UART0">, info::Pins<"LED", rp2040::board::pico::LedPin>,
                  info::Port<rp2040::board::pico::Uart0>>;

int main() {
  auto led = rp2040::board::pico::OnboardLed{};
  led.init(/*initial_on=*/false);
  (void)Console::uart().init({.baudrate = 115200u, .rx_pull_up = true});
  Console::listen();

  auto resets = rp2040::hal::Resets{};
  resets.reset_unreset_block_blocking<rp2040::hal::ResetBlock::Adc>();
  auto adc = rp2040::hal::Adc{};
  adc.enable().set_temp_sensor_enabled(true);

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
      // To see the fault report: a PWM divider fraction is 4 bits, so 16 and up trap (on slice 7, which drives
      // nothing).
      shell::Command{"frac", "set a 4-bit field; 16 or more faults on purpose", "<0..255>", 1, 1,
                     [](shell::Args args, io::OutputStream out) {
                       const auto value = shell::parse_integer<std::uint8_t>(args[0]);
                       if (!value.has_value()) {
                         return shell::kUsage;
                       }
                       rp2040::hal::PwmSlice<7>{}.set_clkdiv(1u, *value);
                       io::print(out, "frac={}\r\n", *value);
                       return shell::kOk;
                     }},
      shell::Command{"pins", "list the GPIOs that have an owner; `twice` faults on purpose", "[twice]", 0, 1,
                     [](shell::Args args, io::OutputStream out) {
                       if (args.size() == 1u) {
                         if (args[0] != "twice") {
                           return shell::kUsage;
                         }
                         [[maybe_unused]] const auto second = rp2040::board::pico::OnboardLed{};  // main() has one
                       }
                       const auto claimed = rp2040::hal::claimed_pins();
                       for (auto pin = 0u; pin < rp2040::regs::kNumBank0Gpios; ++pin) {
                         if ((claimed >> pin & 1u) != 0u) {
                           io::print(out, "GP{} ", pin);
                         }
                       }
                       io::print(out, "\r\n");
                       return shell::kOk;
                     }},
  };
  auto section = shell::SectionRegistry{};
  auto sh = shell::Shell{board, section};
  sh.set_prompt("pico> ");

  io::println();
  io::println("Consulate RP2040 shell - type 'help' (Tab completes, Up/Down browse history)");
  // A HardFault ends in a watchdog reboot (the FAULT_REPORT handler in rp2040/boot/FaultHandler.cpp); say so.
  if (const auto fault = rp2040::boot::take_fault(rp2040::boot::__fault_slot); fault.has_value()) {
    print_fault(*fault);
  }
  sh.print_prompt();

  auto confirm_checked = false;
  while (true) {
    sh.poll();
    // A command someone typed has succeeded: that is this demo's idea of "healthy" after an update.
    if (sh.commands_succeeded() > 0u && !confirm_checked) {
      confirm_checked = true;
      if (const auto table = rp2040::boot::read_table();
          table.has_value() && table->slots[table->active].state == rp2040::boot::SlotState::Trial &&
          rp2040::boot::confirm()) {
        io::println();
        io::println("This update is confirmed (type 'slot status').");
        sh.print_prompt();
      }
    }
  }
}
