# `consulate::mmio`

Zero-overhead C++23 memory-mapped I/O register and bitfield primitives.

## Headers

- `mmio/Access.hpp` — Access policies (`RO`, `WO`, `RW`, `Fifo`, `W1C`), concepts (`Readable`, `Writable`, `Modifiable`, `WriteOneToClear`), and compile-time mask helpers.
- `mmio/Trap.hpp` — a value too wide for its bitfield stops the CPU (`udf` on ARM) instead of being cut off, with the register address, field, operation and value in `r0..r3`; `rp2040::boot::bad_value()` reads them back from a fault report. An image without a fault handler (`FAULT_REPORT`) just hangs. The check is on the register's storage type: a 64-bit argument to `value()` loses its top half first.
- `mmio/AtomicOps.hpp` — `Rp2040AtomicOps` (RP2040/RP2350 `+0x1000`/`+0x2000`/`+0x3000` atomic aliases) and `SimulatedRp2040AtomicOps` (host RAM test backend).
- `mmio/Field.hpp` — `Field<Reg, Offset, Width>`, `EnumField<Reg, Offset, Width, Enum>`, and `FlagField<Reg, Offset>`.
- `mmio/Register.hpp` — Standard-layout CRTP `Register<Derived, AccessPolicy, AtomicOps, StorageT>`, at most 32 bits wide.
