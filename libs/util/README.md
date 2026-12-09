# `pico::util`

Chip-agnostic embedded C++23 utilities with zero heap allocation.

## Headers

- `util/RingBuffer.hpp` — Lock-free single-producer / single-consumer `util::RingBuffer<T, Capacity>` designed for ISR-to-main communication (including ARM Cortex-M0+ without `LDREX`/`STREX`).
