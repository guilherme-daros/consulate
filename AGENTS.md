# Consulate Workspace Rules

## C++ Style & Conventions
- **Prefer `auto var = Type{...};` / `const auto var = ...;` (Almost Always Auto) for local variable declarations** so variable names align cleanly and scalars cannot be left uninitialized (e.g., `auto timer = rp2040::hal::Timer{};`, `auto uart = BootUart{rp2040::regs::svd::uart<0>(), platform};`, `const auto now_us = timer.now_us();`).
- **Never write empty `<>` template arguments.** Rely on C++20/23 CTAD for variable declarations and temporaries (e.g., `auto timer = rp2040::hal::Timer{};`, `rp2040::hal::Nvic{}.enable<...>();`), use `auto&` / template parameters for helper functions, use concrete `Hw*` aliases (e.g., `rp2040::regs::svd::HwSysinfo`) or explicit template arguments (e.g., `mmio::Rp2040AtomicOps`, `std::coroutine_handle<void>`) when a concrete type is required.
- Format all C/C++ files with `clang-format` using `.clang-format` (Google style, 120-column width).
- All targets must compile cleanly with C++23 under `-Wall -Wextra -Wpedantic -Werror`.
- Standalone bare-metal targets (`DEMO_BACKEND=baremetal`) must remain zero `pico-sdk`, zero `newlib`/`printf`, and zero heap allocation (`-nostdlib -fno-exceptions`).

## Hardware Safety
- Never use RP2040 APB atomic aliases (`+0x1000..+0x3000`) on non-APB buses (`SIO` `0xd0000000`, `PPB` `0xe0000000`, `SSI` `0x18000000`, `USB_DEVICE_DPRAM` `0x50100000`); keep those registers on `mmio::access::{Fifo, WO, RO}`.
- Any code executing while XIP Flash is disabled (erase/program) must live in `.time_critical.*` (SRAM) with interrupts disabled (`ScopedIrqDisable`).

## Host Scripts
- Scripts print through `scripts/internal/ui.py` (steps with `[ ok ]`/`[fail]` tags, `error:` with a `hint:`, tables), never bare `print` for status. ASCII only, no emoji or box-drawing characters. Colour is for status only and must degrade to plain text; add `ui.add_arguments(parser)` for `-v`, `-q` and `--no-color`.
- Standard library only. Keep the strings the tests match (`tests/scripts/`) stable, and give every error a hint when there is something to try.
