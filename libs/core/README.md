# `consulate::core`

Chip-agnostic embedded C++23 core primitives with zero heap allocation (`-nostdlib -fno-exceptions`).

## Headers & Namespaces

- `consulate/io/Format.hpp` (`consulate::io`) — Zero-heap `consteval`-checked `print`, `println`, `format_to`, `BufferSink`, `Fixed<Decimals>`, and extensible `Formatter<T>` for any serial/buffer sink.
- `consulate/time/Periodic.hpp` (`consulate::time`) — `Periodic{period, now_us}` with `due(now_us)`: fixed-rate "every N" helper for polling loops (no drift, fires once per call, resynchronizes after a stall instead of bursting). Takes a plain timestamp, so it is chip-agnostic and testable with a fake clock.
- `consulate/io/EdgeDetector.hpp` (`consulate::io`) — `EdgeDetector::update(level)` returns `Edge::None/Rising/Falling`; replaces `was_connected` flags (USB connect, button presses).
- `consulate/io/Commands.hpp` (`consulate::io`) — Zero-heap single-key command console: `CommandTable` of `Command{keys, help, handler}` entries (case-insensitive letters, `void()` or `void(char)` handlers), `poll(source)` over any `read_byte()` source, a compile-time `DefaultSource` (like `DefaultSink`) for argument-less `poll()`, a built-in `HelpCommand`, and a help line generated from the table so it cannot drift from the real key bindings.
- `consulate/sync/RingBuffer.hpp` (`consulate::sync`) — Lock-free single-producer / single-consumer `RingBuffer<T, Capacity>` designed for ISR-to-main communication (including ARM Cortex-M0+ without `LDREX`/`STREX`).
- `consulate/async/Async.hpp` (`consulate::async`) — Zero-heap-allocation C++23 coroutine runtime (`StaticFramePool`, `StaticTask`, `Signal`, `yield()`, `Executor`) for bare-metal `WFI` multitasking.
