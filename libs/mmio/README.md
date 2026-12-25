# `consulate::mmio`

Zero-overhead C++23 memory-mapped I/O register and bitfield primitives.

## Headers

- `mmio/Access.hpp` — Access policies (`RO`, `WO`, `RW`, `Fifo`, `W1C`), concepts (`Readable`, `Writable`, `Modifiable`, `WriteOneToClear`), and compile-time mask helpers.
- `mmio/Ops.hpp` — `RegisterOps`, the concept for how a register reaches its memory, and `MemoryOps`, which treats registers as plain memory (host tests). This library knows no chip: the chip library supplies the ops for real hardware, with its atomic bit updates, its widest bus access, and what happens when a value is too wide for its bitfield (`bad_value()`, which must stop rather than write a cut-off value). The check is on the register's storage type: a 64-bit argument to `value()` loses its top half first.
- `mmio/Field.hpp` — `Field<Reg, Offset, Width>`, `EnumField<Reg, Offset, Width, Enum>`, and `FlagField<Reg, Offset>`.
- `mmio/Register.hpp` — Standard-layout CRTP `Register<Derived, AccessPolicy, AtomicOps, StorageT>`. The ops have no default, and a register is at most as wide as they allow.
