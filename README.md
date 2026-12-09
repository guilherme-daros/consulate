# Pico MMIO (`pico::*`) C++23 Header-Only Embedded Library

A zero-overhead, C++23 header-only MMIO register and RP2040 peripheral driver collection structured in the same style as `antimony`.

**Requirements**: C++23 compiler (**GCC >= 14** or **Clang >= 19**), CMake >= 3.28, Ninja.

## Libraries

| Library | CMake Target | Description |
| --- | --- | --- |
| `mmio` | `pico::mmio` | Access policies & concepts (`RO`, `WO`, `RW`, `Fifo`, `W1C`, `RW1C`), RP2040 atomic alias backends, `Field` / `EnumField` / `FlagField`, CRTP `Register` |
| `drivers` | `pico::drivers` | Chip-agnostic HAL concepts (`OutputPin`, `InputPin`) and device drivers (`Led`) |
| `rp2040` | `pico::rp2040` | RP2040 `AddressMap`, silicon register maps (`regs/`), peripheral HAL (`hal/`), and Raspberry Pi Pico board bindings (`board/Pico.hpp`) |
| Everything | `pico::all` | Umbrella interface target linking all libraries |

## Project Layout

```text
playground/
├── CMakeLists.txt
├── .clang-format
├── .clangd
├── docs/
│   ├── architecture.md
│   └── bare-metal-plan.md
├── firmware/
│   └── demo/{blink,uart}/     # Real RP2040 Pico firmware (.uf2)
├── scripts/
│   ├── build
│   └── flash-uf2
├── libs/
│   ├── mmio/
│   │   ├── include/mmio/      # Access.hpp, AtomicOps.hpp, Field.hpp, Register.hpp
│   │   └── examples/          # RegisterApp
│   ├── drivers/
│   │   └── include/drivers/   # Concepts.hpp, Led.hpp
│   └── rp2040/
│       ├── include/rp2040/
│       │   ├── AddressMap.hpp
│       │   ├── regs/          # IoBank0, PadsBank0, Sio, Timer, Uart
│       │   ├── hal/           # Gpio, Timer, Uart
│       │   └── board/         # Pico.hpp
│       └── examples/          # UartDriverApp
└── tests/
    ├── CMakeLists.txt         # GoogleTest unit suites + CTest compile-fail checks
    ├── support/               # Host mock platform helpers
    ├── mmio/                  # TestMmio.cpp, TestCompileFail.cpp
    ├── drivers/               # TestLed.cpp
    └── rp2040/                # TestGpio.cpp, TestTimer.cpp, TestUart.cpp
```

## Build, Run Examples & Test

```bash
# Build host examples and run all unit + compile-fail tests
./scripts/build --tests --examples

# Cross-compile RP2040 firmware (.uf2) using pico-sdk (Option A)
./scripts/build --firmware

# Flash the built .uf2 to a Pico in BOOTSEL mode from WSL2 (auto-detects RPI-RP2/RP2350)
./scripts/flash-uf2 build/pico/demo/uart/UartDemo.uf2 --wait

# Build only a single host example
./scripts/build --example UartDriverApp
./output/UartDriverApp

# Use a specific host compiler or Release mode
./scripts/build --tests --examples --compiler clang++ --release

# Clean build artifacts
./scripts/build --clean
```

See [docs/architecture.md](docs/architecture.md) for design details on the hybrid `requires` + `static_assert` safety model and hardware/host backend separation, and [docs/bare-metal-plan.md](docs/bare-metal-plan.md) for the roadmap from `pico-sdk` bring-up to standalone bare-metal RP2040 firmware.
