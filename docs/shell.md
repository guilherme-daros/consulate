# Consulate shell (`consulate::shell`)

A U-Boot-style interactive shell for a serial console (USB CDC or UART): line editing, history, Tab completion,
quoting, environment variables, nested commands and generated help. Header-only, zero heap, no exceptions, no
`printf`, no libc beyond the `memcpy`/`memmove`/`memset`/`memcmp`/`strlen` the bare-metal runtime already provides.

```
pico> help
Commands:
  led      - control the on-board LED
  temp     - read the die temperature
  frac     - set a 4-bit field; 16 or more faults on purpose
  pins     - list the GPIOs that have an owner; `twice` faults on purpose
  md       - memory display (32-bit words)
  ...
pico> set who "my board"
pico> echo hello $who
hello my board
pico> md 0x10000000 8
10000000: 0a0b0c0d ...
```

Headers live in `libs/core/include/consulate/shell/`. The demo is `demo/shell/Main.cpp` (target `ShellDemoBareMetal`, or
`ShellApp` for the UART-bootloaded slot).

Its console is UART0 (GP0 TX, GP1 RX, 115200 8N1) with no flow control. An interrupt keeps the input in a 2 KB buffer
while the shell is busy writing, so several lines can be pasted at once. If more than 2 KB is waiting to be read, bytes
are dropped and lines can be garbled; input can also be lost while the slot table is written (`slot confirm`, a trial
confirming itself), when interrupts are off. The running app has no USB: with a debug probe on those pins, use `scripts/flash --attach --reset`,
which restarts the board over SWD and flashes over the probe's UART. Plain `--attach` may take the probe for the board.

The demo's `md` comes from `consulate/shell/MemoryDump.hpp`, which is not tied to any board. The board lists the regions
that answer a read as a `constexpr shell::MemoryMap` (name, first and last address); `md` refuses everything else,
because on most MCUs a read of an unmapped address (say `0x4000`, just past the RP2040's boot ROM) is a bus fault. The
map also builds the command's usage text at compile time, so `help md` prints the regions:

```
pico> help md
md - memory display (32-bit words)
Usage: md <addr> [count]
  readable memory:
    rom  0x00000000-0x00003fff
    xip  0x10000000-0x15ffffff
    sram 0x20000000-0x20041fff
    ...
```

The text is stored in the map object (a namespace-scope `constexpr`), and `MemoryMap<N, UsageBytes>` fails to compile if
it does not fit (the default 384 bytes holds about eight regions). Regions are coarse, so a hole inside a peripheral
block can still fault. The demo therefore opts into the library's HardFault handler (see "HardFault reports" below).

## HardFault reports

Any RP2040 image can opt into a HardFault handler by adding `FAULT_REPORT` to `add_rp2040_demo(...)` or
`add_rp2040_bootloaded_app(...)` in `demo/CMakeLists.txt` (it links `libs/rp2040/boot/FaultHandler.cpp`; without it a
fault spins in the startup code's default handler). The handler stores the stacked `r0-r3`, `r12`, `lr`, `pc`, `xpsr`
and the stack pointer in a 64-byte SRAM block at a fixed address (`__fault_slot`, 0x2003FFC0, reserved by both linker
scripts), then reboots through the watchdog. It touches neither USB nor UART, which may be what faulted. SRAM survives a
watchdog reset but not a power cycle, and a magic value plus a check word keep leftover garbage from being reported.

The next image to run reports it:

- The shell demo prints it on UART0 when it starts (`*** HardFault; the board was rebooted`, then the registers).
- The UART bootloader (`UartBootloaderDemoBareMetal`, which opts in too) serves it to the host with the `Fault` command
  (0x07), and `scripts/flash` prints it on connect, so an app that crashes and reboots into the bootloader shows
  up at the next flash. Erasing the app slot clears it, since it described the old image. An app that does not read the
  record leaves it for the next image, so a stale report can show again until it is erased or read.

To find the line, run `arm-none-eabi-addr2line -f -e <image>.elf <pc>`; the other registers show which one held the bad
address. The M0+ has no fault-address register. A fault inside the handler, or a stack too broken to push the frame,
locks the core up without running it, and a hang is not a fault (that needs a watchdog).

A number too large for its register field also ends here: `mmio` stops the CPU instead of cutting the value off, and
leaves the details in `r0`-`r3` (`rp2040/AtomicOps.hpp`). The shell and `scripts/flash` then add a line such as
`value 16 does not fit bits 3:0 of register 0x40050090 (write)`, which is what the demo's `frac 16` command gives. For
these, look up `lr` as well as `pc`: `pc` may be in the register's own `write()` or `modify()`, with the caller in `lr`.
Values combined by hand with `shifted()` do not know their register, so only the bits are named. An image without
`FAULT_REPORT` just hangs.

The same goes for a GPIO that is claimed while it has an owner (`rp2040/hal/PinClaims.hpp`): the line is
`GP25 was claimed at 0x1000xxxx while it already had an owner`. Look up that address: it is in the code that made the
second pin, or in the constructor of the port that has it. `pins twice` gives it.

## Putting a shell together

```cpp
struct consulate::io::DefaultSink   { using type = rp2040::usb::UsbSerial; };
struct consulate::io::DefaultSource { using type = rp2040::usb::UsbSerial; };

auto board = shell::TupleRegistry{
    shell::Command{"led", "control the LED", "<on|off|toggle>", 1, 1,
                   [&](shell::Args args, io::OutputStream out) {
                     ...
                     return shell::kOk;
                   }},
};
auto section = shell::SectionRegistry{};          // `constexpr` nodes in the consulate_cmds section
auto sh = shell::Shell{board, section};           // registries are searched in order, then the built-ins
sh.set_prompt("pico> ");
sh.print_prompt();
for (;;) {
  sh.poll();                                      // drains DefaultSource, runs complete lines
}
```

Without the compile-time defaults, pass a source and a sink: `sh.poll(source, sink)`. To drive the shell yourself (a
test, a boot script, a network console) use `sh.feed(byte, out)` or `sh.execute("led on", out)`.

## Commands

A command is `shell::Command{name, help, usage, min_args, max_args, handler}`.

- `usage` is the argument synopsis shown in `Usage: led <on|off|toggle>`; leave it empty for no arguments.
- The shell checks the argument count against `min_args` / `max_args` before calling the handler, and prints the usage
  line itself when it is wrong.
- A handler may be `R(Args, io::OutputStream)`, `R(Args)` or `R()`, with `R` being `void` or `int`. `Args` is a
  `std::span<const std::string_view>` of the arguments only (not the command name). Write output to the stream, with
  `out.write(...)` or `io::print(out, "{}", value)`; end lines with `\r\n`.
- Return `shell::kOk` (0) for success, `shell::kUsage` to make the shell print the usage line (for example after a
  bad argument), or any other non-zero value for a silent failure.

Nested commands use `shell::Group{name, help, children...}`; groups nest to any depth: `i2c probe 0`, `sys clock get`.
A bare group (or an unknown subcommand) lists its subcommands.

Argument helpers: `shell::parse_integer<T>(text, min, max)` (decimal, `0x` hex, `0b` binary, optional sign, range
checked against `T` and the bounds), `shell::parse_choice(text, {"on", "off"})` and
`shell::invalid_value(out, "pin", text, "0..29")`, which prints `Invalid value '99' for 'pin' (expected 0..29)`.

### Two ways to register commands

| | `TupleRegistry` | `SectionRegistry` + a `constexpr shell::Node` |
| --- | --- | --- |
| Where commands are written | One list, in one place | Anywhere, in any source file |
| Handler | Anything callable, captures included | A plain function (no context) |
| Storage | By value in a tuple; the `Node` table is built at run time (44 B per command in RAM on RP2040) | `constexpr` `Node` in flash (44 B per command, no RAM, no start-up code) |
| Linker support | None | Needs `__start_consulate_cmds` / `__stop_consulate_cmds` |

Mix them freely: `shell::Shell{board, section}` searches `board` first, then `section`, then the built-in commands. The
first registry that has a name wins, so a registry command can replace a built-in such as `echo`.

```cpp
static int uptime(shell::Args, io::OutputStream out) { ...; return shell::kOk; }
[[gnu::used, gnu::section("consulate_cmds"), gnu::aligned(alignof(shell::Node))]]
constexpr shell::Node uptime_node{"uptime", "time since boot", "", 0, 0, &shell::invoke_function<uptime>, nullptr, nullptr, 0u};
```

The linker scripts `libs/rp2040/boot/rp2040.ld` and `rp2040_app.ld` define the section. On a host build, GNU ld and
lld define the symbols automatically for a section whose name is a C identifier, so the same code is unit-tested
(`tests/core/TestShellSection.cpp` declares commands from two translation units). If no command is declared, the
registry is empty. Section order is link order, so command listings from `SectionRegistry` are not in source order.

## Line syntax

`led on`, `set msg "hello  $USER"`, `echo 'literal $x'`, `a\ b`, `# comment`.

- Words are separated by spaces or tabs. `'single quotes'` keep everything literally; `"double quotes"` keep spaces and
  expand variables, with `\"`, `\\`, `\$` as escapes; outside quotes `\x` yields `x`.
- `$name` and `${name}` expand from the shell's environment. An unset or empty variable expands to nothing, and a word
  that is only such an expansion disappears, as in POSIX shells (`echo $NOPE x` has one argument). Quote it to keep an
  empty argument (`"$NOPE"`, `""`). A `$` that cannot start a name is literal. `#` at the start of a word begins a
  comment.
- Errors (`unterminated quote`, `too many arguments`, `line too long after expansion`, ...) are printed as
  `Error: ...`; the line is not run.

## Editing keys

| Key | Action |
| --- | --- |
| printable ASCII | insert at the cursor (bell if the line is full) |
| Enter (CR, LF or CRLF) | run the line |
| Backspace / DEL, Delete | erase before / at the cursor |
| Left, Right, Home, End, Ctrl-B/F/A/E | move the cursor |
| Up, Down, Ctrl-P, Ctrl-N | browse history; Down past the newest restores what was being typed |
| Tab | complete a command, subcommand or argument |
| Ctrl-U, Ctrl-K, Ctrl-W | kill the line / to the end / the previous word |
| Ctrl-C | abandon the line |

Tab completes at the cursor: a unique match is finished and followed by a space; several matches are extended to their
common prefix; if nothing more can be added, the candidates are listed and the prompt is redrawn. When there is nothing
to offer, the shell rings the bell.

Arguments complete from the command's `usage` synopsis, so there is nothing extra to declare: items are separated by
blanks, and an item that lists alternatives with `|` (no spaces around it) offers them. With `<pin> [in|out]`, Tab offers
nothing for the pin, then `in` and `out`. Only `<>` and `[]` group, placeholders such as `<n>` in `<n>|all` are left out,
and only the first line of the synopsis is read. `help` completes command names, and `set`, `unset` and `printenv`
variable names. Quoting and variables count as they do when the line runs; there is no completion inside quotes or a
comment. Values known only at run time (other than those) cannot be completed yet.

Bytes of 0x80 and above are ignored, so the editor works in columns. A malformed escape sequence is dropped and the
byte that broke it is handled normally, so line noise cannot wedge the editor.

## Built-in commands

`help [command [subcommand]]` (alias `?`), `history`, `set <name> [value]`, `unset <name>`, `printenv [name]`,
`echo [args...]`.

## Sizing

All storage is sized at compile time by `shell::Config`:

```cpp
auto sh = shell::make_shell<shell::Config{.line_bytes = 64, .history_entries = 4}>(board, section);
```

| Field | Default | Meaning |
| --- | --- | --- |
| `line_bytes` | 128 | longest line that can be typed |
| `scratch_bytes` | 256 | room for the line after quote removal and `$var` expansion |
| `max_args` | 16 | most words on a line, command name included |
| `history_bytes` / `history_entries` | 256 / 8 | text of, and number of, remembered lines (oldest evicted first) |
| `env_slots` / `env_bytes` | 8 / 256 | number of variables / text of all names and values |

Measured on the RP2040 (Cortex-M0+, GCC 14, `-Os`):

| | |
| --- | --- |
| Shell code in flash (`demo/shell`, all built-ins, completion, history) | about 10 KB |
| `Shell` object, default `Config`, one registry (+8 B per extra registry) | 1,700 B of RAM |
| `Shell` object, `line_bytes=64, scratch=128, max_args=8, history 128 B x 4, env 4 x 128 B`, one registry | 1,084 B of RAM |
| One command `Node` | 44 B (flash for section commands, RAM for `TupleRegistry` commands) |
| Whole `ShellDemoBareMetal` image (shell + UART + 3 section commands + 2 stateful commands) | 27,320 B flash, 2,560 B static RAM |

The `Shell` object lives wherever you create it (the demo keeps it on the stack of `main`, so it is not in the static RAM
figure). The built image links with no `malloc`, `printf`, `operator new` or unresolved symbol.

## Design notes

- **Shared code.** The editor, history, environment, tokenizer and the shell's lookup, help and completion code are
  non-template (`LineEditorBase`, `HistoryBase`, `EnvBase`, `ShellBase`). Only thin wrappers that own the arrays are
  templates, so changing a size does not duplicate code in flash.
- **Type erasure.** Each command becomes a uniform `Node` (name, help, usage, argument counts, a function pointer and a
  context pointer), so the shell never sees handler types.
- **No throwing or libc helpers.** `std::string_view::find`, `substr` and `starts_with` need `memchr` and an
  exception, neither of which exists in the freestanding runtime, so the shell uses `detail::find_char`,
  `detail::slice` and `detail::starts_with`.
- **Section nodes.** A node needs `gnu::section("consulate_cmds")` and an explicit `gnu::aligned(alignof(shell::Node))`.
  Without the alignment GCC on x86-64 rounds each object up to 32 bytes and the registry's view of the section as an
  array of `Node` breaks (it usually reports no commands if the section is not a whole number of nodes long; this is
  a heuristic, not a guarantee). `gnu::used` only stops the compiler discarding the object; what keeps the section
  through `--gc-sections` is `KEEP` in the RP2040 linker scripts, or GNU ld's default of keeping a section that a
  `__start_` symbol refers to. A host link with
  `-Wl,-z,start-stop-gc` would drop it. Declare nodes `constexpr` (read-only on firmware; a position-independent host
  executable may still place the section in a writable segment, which is harmless).
- **Not interrupt-safe.** Call `poll()` / `feed()` from the main loop (or one task), not from an ISR.
- **Not re-entrant.** The tokens passed to a handler live in storage that `execute()` reuses, so a handler that calls
  `execute()` is refused (`kFail`, "a command cannot run another line").
- **Registries must be named objects.** The shell keeps spans into its registries, so `Shell{TupleRegistry{...}}` and
  `make_shell<C>(TupleRegistry{...})` are rejected at compile time (a deleted overload), also when a temporary is
  passed next to named registries. This includes a temporary `SectionRegistry`.
- **Checks that are not made.** `min_args <= max_args` is not verified for any command. `Config` is checked for
  `max_args >= 1` and `scratch_bytes >= line_bytes` only.
- **Aliasing in `Env::set`.** A value that points into the environment's own storage (say `set("a", *get("b"))`) is
  copied correctly when it lies wholly before, inside or after the value being replaced. A view that straddles those
  regions is refused with `EnvError::Aliased` and nothing changes. So is a view into the unused part of the pool. Views
  returned by `get`, `key_at` and `value_at` are invalidated by `unset` and `clear`.

## Tests

`tests/core/Test{Tokenizer,Env,History,LineEditor,Shell,ShellSection}.cpp` plus `TestShellSectionOther.cpp` (a second
translation unit contributing section commands) and the compile-fail checks in `TestShellCompileFail.cpp`. The line
editor tests include a small VT100 screen model, so they check that the terminal ends up showing exactly what the
editor holds, with the cursor in the right place.
