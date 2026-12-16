# Consulate shell (`consulate::shell`)

A U-Boot-style interactive shell for a serial console (USB CDC or UART): line editing, history, Tab completion,
quoting, environment variables, nested commands and generated help. Header-only, zero heap, no exceptions, no
`printf`, no libc beyond the `memcpy`/`memmove`/`memset`/`memcmp`/`strlen` the bare-metal runtime already provides.

```
pico> help
Commands:
  led      - control the on-board LED
  temp     - read the die temperature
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
- `$name` and `${name}` expand from the shell's environment. An unset variable expands to nothing. A `$` that cannot
  start a name is literal. `#` at the start of a word begins a comment.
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
| Tab | complete a command or subcommand name |
| Ctrl-U, Ctrl-K, Ctrl-W | kill the line / to the end / the previous word |
| Ctrl-C | abandon the line |

Tab completes at the cursor: a unique match is finished and followed by a space; several matches are extended to their
common prefix; if nothing more can be added, the candidates are listed and the prompt is redrawn. Completing
*arguments* is not supported yet (the shell rings the bell).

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
| Shell code in flash (`demo/shell`, all built-ins, completion, history) | about 8 KB |
| `Shell` object, default `Config` | 1,696 B of RAM |
| `Shell` object, `line_bytes=64, scratch=128, max_args=8, history 128 B x 4, env 4 x 128 B` | 1,080 B of RAM |
| One command `Node` | 44 B (flash for section commands, RAM for `TupleRegistry` commands) |
| Whole `ShellDemoBareMetal` image (shell + USB CDC stack + 3 section commands + 2 stateful commands) | 25,028 B flash, 2,892 B static RAM |

The `Shell` object lives wherever you create it (the demo keeps it on the stack of `main`, so it is not in the static RAM
figure). The built image links with no `malloc`, `printf`, `operator new` or unresolved symbol.

## Design notes

- **Shared code.** The editor, history, environment, tokenizer and the shell's lookup, help and completion code are
  non-template (`LineEditorBase`, `HistoryBase`, `EnvBase`, `ShellBase`). Only thin wrappers that own the arrays are
  templates, so changing a size does not duplicate code in flash.
- **Type erasure.** Each command becomes a uniform `Node` (name, help, usage, argument counts, a function pointer and a
  context pointer), so the shell never sees handler types.
- **No throwing or libc helpers.** `std::string_view::find` and `substr` need `memchr` and an exception, neither of
  which exists in the freestanding runtime, so the shell uses `detail::find_char` and `detail::slice`.
- **Section alignment.** A section node must name its alignment explicitly (`gnu::aligned(alignof(shell::Node))`).
  Without it GCC on x86-64 rounds each object up to 32 bytes, and the registry's view of the section as an array of
  `Node` breaks. `gnu::used` keeps the node through `--gc-sections`; keep it `constexpr` so it stays read-only.
- **Not interrupt-safe.** Call `poll()` / `feed()` from the main loop (or one task), not from an ISR.

## Tests

`tests/core/Test{Tokenizer,Env,History,LineEditor,Shell,ShellSection}.cpp` plus `TestShellSectionOther.cpp` (a second
translation unit contributing section commands) and the compile-fail checks in `TestShellCompileFail.cpp`. The line
editor tests include a small VT100 screen model, so they check that the terminal ends up showing exactly what the
editor holds, with the cursor in the right place.
