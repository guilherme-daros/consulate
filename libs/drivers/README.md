# `consulate::drivers`

Chip-agnostic embedded device drivers constrained by C++20/23 HAL concepts.

## Headers

- `drivers/Concepts.hpp` — `OutputPin`, `InputPin`, `DelayTimer`, `PwmChannel`, `SpiBus`, `I2cBus`, and `BusError` concepts (C++23 `embedded-hal` equivalent).
- `drivers/Led.hpp` — Polarity-aware `drivers::Led<PinT, Polarity>` working with any `OutputPin` (RP2040, RP2350, or host mock pins).
