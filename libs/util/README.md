# `consulate::util`

Chip-agnostic embedded C++23 utilities with zero heap allocation.

## Headers

- `util/RingBuffer.hpp` — Lock-free single-producer / single-consumer `util::RingBuffer<T, Capacity>` designed for ISR-to-main communication (including ARM Cortex-M0+ without `LDREX`/`STREX`).
- `util/Async.hpp` — Zero-heap-allocation C++23 coroutine runtime (`StaticFramePool`, `StaticTask`, `Signal`, `yield()`, `Executor`) for bare-metal `WFI` multitasking (`-nostdlib -fno-exceptions`).
