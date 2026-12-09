# Pico MMIO (`pico::*`) C++23 Header-Only Embedded Library

A zero-overhead, C++23 header-only MMIO register and RP2040 peripheral driver collection structured in the same style as `antimony`.

**Requirements**: C++23 compiler (**GCC >= 14** or **Clang >= 19**), CMake >= 3.28, Ninja.

## Libraries

| Library | CMake Target | Description |
| --- | --- | --- |
| `mmio` | `pico::mmio` | Access policies & concepts (`RO`, `WO`, `RW`, `Fifo`, `W1C`), RP2040 atomic alias backends, `Field` / `EnumField` / `FlagField`, CRTP `Register` |
| `rp2040` | `pico::rp2040` | RP2040 PL011 `UartHw` MMIO register map (exact `uart_hw_t` layout) and RAII-guarded `UartDriver` |
| Everything | `pico::all` | Umbrella interface target linking all libraries |

## Project Layout

```text
playground/
├── CMakeLists.txt
├── .clang-format
├── .clangd
├── docs/
│   └── architecture.md
├── scripts/
│   └── build
├── libs/
│   ├── mmio/
│   │   ├── README.md
│   │   ├── include/mmio/      # Access.hpp, AtomicOps.hpp, Field.hpp, Register.hpp
│   │   └── examples/          # RegisterApp
│   └── rp2040/
│       ├── README.md
│       ├── include/rp2040/    # Uart.hpp, UartDriver.hpp
│       └── examples/          # UartDriverApp
└── tests/
    ├── CMakeLists.txt         # GoogleTest unit suites + CTest compile-fail checks
    ├── support/               # Host mock platform helpers
    ├── mmio/                  # TestMmio.cpp, TestCompileFail.cpp
    └── rp2040/                # TestUart.cpp
```

## Build, Run Examples & Test

```bash
# Build host examples and run all unit + compile-fail tests
./scripts/build --tests --examples

# Cross-compile RP2040 firmware (.uf2) using pico-sdk (Option A)
./scripts/build --firmware

# Flash the built .uf2 to a Pico in BOOTSEL mode from WSL2 (auto-detects RPI-RP2/RP2350)
./scripts/flash-uf2 build/pico/uart_demo/UartDemo.uf2 --wait

# Build only a single host example
./scripts/build --example UartDriverApp
./output/UartDriverApp

# Use a specific host compiler or Release mode
./scripts/build --tests --examples --compiler clang++ --release

# Clean build artifacts
./scripts/build --clean
```

See [docs/architecture.md](docs/architecture.md) for design details on the hybrid `requires` + `static_assert` safety model and hardware/host backend separation, and [docs/bare-metal-plan.md](docs/bare-metal-plan.md) for the roadmap from `pico-sdk` bring-up to standalone bare-metal RP2040 firmware.
