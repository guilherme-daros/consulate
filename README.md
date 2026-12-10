# Consulate (`consulate::*`)

A freestanding, zero-overhead C++23 bare-metal embedded framework — typed MMIO registers, SVD-generated peripheral maps, C++23 HAL drivers, zero-heap coroutines, standalone USB CDC, and a USB/UART bootloader for RP2040.

**Requirements**: C++23 compiler (**GCC >= 14** or **Clang >= 19**), CMake >= 3.28, Ninja.

## Libraries

| Library | CMake Target | Description |
| --- | --- | --- |
| `mmio` | `consulate::mmio` | Access policies & concepts (`RO`, `WO`, `RW`, `Fifo`, `W1C`, `RW1C`), RP2040 atomic alias backends, `Field` / `EnumField` / `FlagField`, CRTP `Register` |
| `util` | `consulate::util` | Lock-free SPSC `RingBuffer` and zero-heap C++23 `Async` coroutine runtime |
| `drivers` | `consulate::drivers` | Chip-agnostic HAL concepts (`OutputPin`, `InputPin`, `DelayTimer`, `PwmChannel`, `SpiBus`, `I2cBus`) and device drivers (`Led`) |
| `rp2040` | `consulate::rp2040` | RP2040 `AddressMap`, `PinMap`, hand-written + SVD silicon register maps (`regs/`), peripheral HAL (`hal/`), standalone boot/USB runtime, and Pico board bindings (`board/Pico.hpp`) |
| Everything | `consulate::all` | Umbrella interface target linking all libraries |

## Project Layout

```text
consulate/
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
│   ├── {usb_serial,uart,irq,adc}/{BareMetalMain.cpp,PicoSdkMain.cpp}
│   └── uart_bootloader/Main.cpp  # Standalone RP2040 UART Bootloader (0x10000000..0x10007FFF)
├── scripts/
│   ├── build
│   ├── flash-uf2
│   ├── attach-serial
│   ├── uart-flash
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
│       │   ├── hal/           # Adc, Bootrom, Clocks, Dma, Flash, Gpio, I2c, Nvic, Pio, Pwm, Resets, Spi, SpinLock, Timer, Uart, UsbDevice
│       │   ├── boot/          # UartBootProtocol.hpp
│       │   └── board/         # Pico.hpp
│       ├── boot/, runtime/    # boot2_w25q080.S, rp2040.ld, rp2040_app.ld, Startup.cpp, Freestanding.cpp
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

# Or flash the standalone UART Bootloader once via USB, then upload apps over UART0 (GP0/GP1)
./scripts/flash-uf2 output/UartBootloaderDemoBareMetal.uf2 --wait
./scripts/uart-flash /dev/ttyUSB0 output/BlinkApp.bin --wait

# Use a specific host compiler or Release mode
./scripts/build --tests --compiler clang++ --release

# Clean build artifacts
./scripts/build --clean
```

See [docs/architecture.md](docs/architecture.md) for design details on the hybrid `requires` + `static_assert` safety model and hardware/host backend separation, and [docs/bare-metal-plan.md](docs/bare-metal-plan.md) for the roadmap from `pico-sdk` bring-up to standalone bare-metal RP2040 firmware.
