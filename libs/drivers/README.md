# `pico::drivers`

Chip-agnostic embedded device drivers constrained by C++20/23 HAL concepts.

## Headers

- `drivers/Concepts.hpp` — `drivers::OutputPin` and `drivers::InputPin` concepts.
- `drivers/Led.hpp` — Polarity-aware `drivers::Led<PinT, Polarity>` working with any `OutputPin` (RP2040, RP2350, or host mock pins).
