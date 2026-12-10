# Pico MMIO (`pico::*`) C++23 Header-Only Embedded Library

A zero-overhead, C++23 header-only MMIO register and RP2040 peripheral driver collection structured in the same style as `antimony`.

**Requirements**: C++23 compiler (**GCC >= 14** or **Clang >= 19**), CMake >= 3.28, Ninja.

## Libraries

| Library | CMake Target | Description |
| --- | --- | --- |
| `mmio` | `pico::mmio` | Access policies & concepts (`RO`, `WO`, `RW`, `Fifo`, `W1C`, `RW1C`), RP2040 atomic alias backends, `Field` / `EnumField` / `FlagField`, CRTP `Register` |
| `util` | `pico::util` | Lock-free SPSC `RingBuffer` and zero-heap C++23 `Async` coroutine runtime |
| `drivers` | `pico::drivers` | Chip-agnostic HAL concepts (`OutputPin`, `InputPin`, `DelayTimer`, `PwmChannel`, `SpiBus`, `I2cBus`) and device drivers (`Led`) |
| `rp2040` | `pico::rp2040` | RP2040 `AddressMap`, `PinMap`, hand-written + SVD silicon register maps (`regs/`), peripheral HAL (`hal/`), standalone boot/USB runtime, and Pico board bindings (`board/Pico.hpp`) |
| Everything | `pico::all` | Umbrella interface target linking all libraries |

## Project Layout

```text
playground/
├── CMakeLists.txt
├── .clang-format
├── .clangd
├── cmake/
│   ├── toolchains/rp2040.cmake
│   ├── backend_baremetal.cmake
│   └── backend_picosdk.cmake
├── docs/
│   ├── architecture.md
│   └── bare-metal-plan.md
├── demo/                      # Unified RP2040 demos (both baremetal & pico-sdk backends)
│   ├── CMakeLists.txt
│   ├── {blink,pwm,async_blink}/Main.cpp
│   └── {usb_serial,uart,irq,adc}/{BareMetalMain.cpp,PicoSdkMain.cpp}
├── scripts/
│   ├── build
│   ├── flash-uf2
│   ├── attach-serial
│   ├── svd2mmio.py
│   ├── pad_boot2.py
│   └── elf2uf2.py
├── libs/
│   ├── mmio/include/mmio/     # Access.hpp, AtomicOps.hpp, Field.hpp, Register.hpp
│   ├── util/include/util/     # RingBuffer.hpp, Async.hpp
│   ├── drivers/include/drivers/ # Concepts.hpp, Led.hpp
│   └── rp2040/
│       ├── include/rp2040/
│       │   ├── AddressMap.hpp, PinMap.hpp
│       │   ├── regs/          # Hand-written + 31 SVD-generated peripheral maps
│       │   ├── hal/           # Adc, Clocks, Dma, Gpio, I2c, Nvic, Pio, Pwm, Resets, Spi, SpinLock, Timer, Uart, UsbDevice
│       │   └── board/         # Pico.hpp
│       ├── boot/, runtime/    # boot2_w25q080.S, rp2040.ld, Startup.cpp, Freestanding.cpp
│       └── usb/               # Upstream TinyUSB C++23 DCD, CDC descriptors, UsbSerial
└── tests/                     # GoogleTest unit suites + CTest compile-fail checks
```

## Build & Test

```bash
# Build and run all host unit + compile-fail tests
./scripts/build --tests

# Cross-compile standalone bare-metal RP2040 demos (*DemoBareMetal.uf2, zero pico-sdk)
./scripts/build --baremetal

# Cross-compile pico-sdk comparison demos (*DemoPicoSdk.uf2)
./scripts/build --picosdk

# Flash any built .uf2 to a Pico in BOOTSEL mode from WSL2 and attach serial monitor
./scripts/flash-uf2 output/UsbSerialDemoBareMetal.uf2 --wait
./scripts/attach-serial --wait --monitor

# Use a specific host compiler or Release mode
./scripts/build --tests --compiler clang++ --release

# Clean build artifacts
./scripts/build --clean
```

See [docs/architecture.md](docs/architecture.md) for design details on the hybrid `requires` + `static_assert` safety model and hardware/host backend separation, and [docs/bare-metal-plan.md](docs/bare-metal-plan.md) for the roadmap from `pico-sdk` bring-up to standalone bare-metal RP2040 firmware.
