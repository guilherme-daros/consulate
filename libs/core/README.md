# `consulate::core`

Chip-agnostic embedded C++23 core primitives with zero heap allocation (`-nostdlib -fno-exceptions`).

## Headers & Namespaces

- `consulate/io/Format.hpp` (`consulate::io`) — Zero-heap `consteval`-checked `print`, `println`, `format_to`, `BufferSink`, `Fixed<Decimals>`, and extensible `Formatter<T>` for any serial/buffer sink.
- `consulate/sync/RingBuffer.hpp` (`consulate::sync`) — Lock-free single-producer / single-consumer `RingBuffer<T, Capacity>` designed for ISR-to-main communication (including ARM Cortex-M0+ without `LDREX`/`STREX`).
- `consulate/async/Async.hpp` (`consulate::async`) — Zero-heap-allocation C++23 coroutine runtime (`StaticFramePool`, `StaticTask`, `Signal`, `yield()`, `Executor`) for bare-metal `WFI` multitasking.
