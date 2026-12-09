# Architecture Overview

## Layered Design

The codebase mirrors the separation between hardware register access and higher-level peripheral drivers in `pico-sdk`:

1. **MMIO Core (`libs/mmio`)** — Hardware-agnostic typed register primitives:
   - `Access.hpp`: Access policy tags (`RO`, `WO`, `RW`, `Fifo`, `W1C`) and C++20 concepts (`Readable`, `Writable`, `Modifiable`, `WriteOneToClear`).
   - `AtomicOps.hpp`: Zero-size backend policies implementing RP2040/RP2350 atomic register aliases (`+0x1000` XOR, `+0x2000` SET, `+0x3000` CLR, `hw_write_masked`) plus a host-RAM simulation backend (`SimulatedRp2040AtomicOps`).
   - `Field.hpp`: Typed bitfield descriptors (`Field`, `EnumField`, `FlagField`) with compile-time bounds validation.
   - `Register.hpp`: Standard-layout CRTP `Register` wrapping a single `volatile StorageT raw_` with zero extra bytes.

2. **RP2040 Peripherals (`libs/rp2040`)** — Silicon-specific register maps & drivers:
   - `Uart.hpp`: Byte-exact PL011 UART register block (`UartHw`, `sizeof == 0x4c`) verified against `pico-sdk`'s `uart_hw_t` via `sizeof`/`offsetof` `static_assert`s.
   - `UartDriver.hpp`: Driver mirroring `pico-sdk`'s `hardware_uart` (`init`, `set_baudrate`, `set_format`, `set_hw_flow`, `set_irqs_enabled`, `clear_irqs`, blocking TX/RX) with an RAII `LcrGuard` for PL011's 15-baud-period drain requirement.

## Hybrid Compile-Time Safety Model

`mmio::Register` combines two C++20/23 mechanisms:

- **`requires` clauses on named access concepts** (`Readable`, `Writable`, `Modifiable`, `WriteOneToClear`) enforce *register capabilities*. Invalid methods are removed from overload resolution, enabling accurate concept/SFINAE introspection and cleaner IDE autocomplete.
- **`static_assert` checks inside method bodies** enforce *argument invariants* (cross-register field mismatches, duplicate or overlapping bitmasks, multi-bit fields passed to `set()`/`toggle()`/`clear_flags()`), yielding clear custom compiler diagnostics.

## Host Testability

Both `UartHw` and `UartDriver` accept zero-size/injected policies (`AtomicOps` and `Platform`). Production firmware instantiates `Rp2040AtomicOps` bound directly to MMIO addresses (`0x40034000`, `0x40038000`); host unit tests instantiate `SimulatedRp2040AtomicOps` + `SimulatedPlatform` to verify exact register values, bitmasks, baudrate math, and PL011 drain delays without hardware.
