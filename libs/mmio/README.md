# `pico::mmio`

Zero-overhead C++23 memory-mapped I/O register and bitfield primitives.

## Headers

- `mmio/Access.hpp` — Access policies (`RO`, `WO`, `RW`, `Fifo`, `W1C`), concepts (`Readable`, `Writable`, `Modifiable`, `WriteOneToClear`), and compile-time mask helpers.
- `mmio/AtomicOps.hpp` — `Rp2040AtomicOps` (RP2040/RP2350 `+0x1000`/`+0x2000`/`+0x3000` atomic aliases) and `SimulatedRp2040AtomicOps` (host RAM test backend).
- `mmio/Field.hpp` — `Field<Reg, Offset, Width>`, `EnumField<Reg, Offset, Width, Enum>`, and `FlagField<Reg, Offset>`.
- `mmio/Register.hpp` — Standard-layout CRTP `Register<Derived, AccessPolicy, AtomicOps, StorageT>`.

## Example

See [examples/RegisterApp/Main.cpp](examples/RegisterApp/Main.cpp).
