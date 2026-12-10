# Bare-Metal RP2040 Migration Plan (Option A → Option B)

This document tracks moving `playground/` from host-only simulation to running on a real Raspberry Pi Pico (RP2040) — starting with **Option A** (booting via `pico-sdk`) and migrating incrementally to **Option B** (100% standalone C++23 bare-metal firmware with zero `pico-sdk` dependency).

---

## 1. What Actually Happens on RP2040 Boot

Before dropping `pico-sdk`, it helps to know the exact 4-step chain between power-on and `main()`:

1. **On-chip Bootrom (`0x00000000`)**
   - Reads the first **256 bytes** of external QSPI flash (`0x10000000`) into SRAM5 (`0x20041f00`).
   - Checks the **CRC32** stored in the last 4 bytes of that 256-byte block. If invalid, falls back to USB BOOTSEL mass-storage mode.
   - Jumps to the loaded `boot2` code.
2. **Stage-2 Bootloader (`boot2`, `0x10000000..0x100000ff`)**
   - Configures the RP2040 SSI/XIP controller for the board's flash chip (Winbond W25Q16JV on Raspberry Pi Pico) so flash becomes memory-mapped at `0x10000000`.
   - Sets `PPB->VTOR = 0x10000100`, loads initial stack pointer (`SP`) from `0x10000100`, and branches to the Reset handler at `0x10000104`.
3. **Startup / `crt0` (`0x10000100+`)**
   - Copies initialized `.data` from Flash (LMA) to SRAM (VMA).
   - Zeroes `.bss`.
   - Invokes global C++ constructors in `.init_array`.
   - Calls `main()`.
4. **C++ Hardware Bring-Up**
   - Releases peripherals from reset (`RESETS`).
   - Starts `XOSC` (12 MHz) and optionally `PLL_SYS` (125 MHz), then routes `clk_sys` and `clk_peri` (`CLOCKS`).
   - Configures GPIO pin muxing and electrical pads (`IO_BANK0`, `PADS_BANK0`).
   - Initializes peripheral drivers (`hal::Uart`, `hal::Timer`, etc.).

---

## 2. Phased Plan & Progress

### Phase 0 — Option A Baseline (Real Hardware Bring-Up via `pico-sdk`) — **Done**

**Goal:** Prove `pico::mmio` (`Rp2040AtomicOps`) and `pico::rp2040` work on real silicon using the sibling `pico-sdk` clone for boot2, clocks, resets, and `.uf2` generation.

- [x] Standalone `firmware/CMakeLists.txt` importing `../pico-sdk/pico_sdk_init.cmake` and `pico::rp2040`, building into `build/pico/` via `./scripts/build --firmware`.
- [x] `firmware/demo/uart` (`UartDemo`): `PicoUart0Platform`, USB CDC console (`pico_enable_stdio_usb`), onboard LED, and interactive PL011 `UART0` internal loopback (`set_loopback(true)`).
- [x] `firmware/demo/blink` (`BlinkDemo`): Minimal 1 Hz GP25 blink using `rp2040::board::pico::OnboardLed` and `rp2040::hal::Timer` with zero `pico-sdk` `#include`s (links only `pico_runtime`).
- [x] WSL2 flashing helper `scripts/flash-uf2` (auto-detects `RPI-RP2`/`RP2350`, mounts via `drvfs`, verifies `INFO_UF2.TXT`, copies `.uf2`, and unmounts).

---

### Phase 1 — Replace `pico-sdk` Hardware Calls One Block at a Time — **Done**

**Goal:** Eliminate every `pico-sdk` hardware driver call from firmware while still relying on `pico-sdk` only for boot2/crt0/UF2 (and optional USB stdio in console demos). Register maps live in `rp2040/regs/`, drivers in `rp2040/hal/`, base addresses in `rp2040/AddressMap.hpp`, and unit tests in `tests/rp2040/`.

- [x] **GPIO, Pads & SIO** (`regs/{IoBank0,PadsBank0,Sio}.hpp`, `PinMap.hpp`, `hal/Gpio.hpp`, chip-agnostic `drivers/Led.hpp`, `board/Pico.hpp`)
  - `IO_BANK0` (`0x40014000`), `PADS_BANK0` (`0x4001c000`), `SIO` (`0xd0000000` with dedicated `WO` atomic SET/CLR/XOR registers).
  - Compile-time checked `hal::GpioPin<N>` satisfying `drivers::OutputPin` / `drivers::InputPin`, plus `hal::GpioPort` (masked SIO ops, bank voltage, per-core & dormant-wake IRQs, `dispatch_irqs`).
- [x] **Timer** (`regs/Timer.hpp`, `hal/Timer.hpp`, `mmio::access::RW1C`)
  - `TIMER` (`0x40054000`, `0x44` bytes) with rollover-safe 64-bit `now_us()`, `std::chrono`-native `busy_wait(duration)`, compile-time checked alarms `0..3`, `RW1C` interrupt clearing, and `hal::SteadyClock`.
- [x] **PWM, ADC & NVIC** (`regs/{Pwm,Adc,Nvic}.hpp`, `hal/{Pwm,Adc,Nvic}.hpp`, `util/RingBuffer.hpp`)
  - `PWM` (`0x40050000`), `ADC` (`0x4004c000`), Cortex-M0+ `NVIC`/`SCB` (`0xe000e100`/`0xe000ed00`) with `SCB.VTOR` RAM vector installation and `ScopedIrqDisable`, plus lock-free `util::RingBuffer<T, Capacity>` for ISR-to-main queues.
- [x] **Resets** (`regs/Resets.hpp`, `hal/Resets.hpp`, `addr::kResets = 0x4000c000`)
  - Registers: `RESET` (`RW`), `WDSEL` (`RW`), `RESET_DONE` (`RO`).
  - Driver helpers: `reset_block<Blocks...>()`, `unreset_block_blocking<Blocks...>()`, `reset_unreset_block_blocking<Blocks...>()`, and runtime/mask equivalents.
- [x] **Clocks, Crystal, PLL & Watchdog Tick** (`regs/{Xosc,Pll,Clocks,Watchdog}.hpp`, `hal/Clocks.hpp`)
  - `XOSC` (`0x40024000`), `PLL_SYS` (`0x40028000`), `PLL_USB` (`0x4002c000`), `CLOCKS` (`0x40008000`), `WATCHDOG` (`0x40058000`, `TICK` at `+0x2c`).
  - `constexpr`-validated `PllConfig` (`kPllSys125MHz`: 1500 MHz VCO → 125 MHz; `kPllUsb48MHz`: 1200 MHz VCO → 48 MHz; VCO `[750, 1600]` MHz, `FREF >= 5` MHz, `POSTDIV1 >= POSTDIV2` checked at compile time).
  - Full `init_default_125mhz()` bring-up (`XOSC` → `PLL_SYS`/`PLL_USB` → glitchless `CLK_REF`/`CLK_SYS` → `CLK_USB`/`CLK_ADC`/`CLK_RTC`/`CLK_PERI` → 1 MHz `WATCHDOG_TICK`), live register-based frequency readback (`sys_clock_hz()`, `peri_clock_hz()`, etc.), and `FC0` hardware frequency counter (`measure_khz()`).

- **Milestone Achieved:** Zero `#include "hardware/..."` from `pico-sdk` across all 5 firmware demos (`BlinkDemo`, `PwmDemo`, `UartDemo`, `IrqDemo`, `AdcDemo`).

---

### Phase 2 — Standalone ARM Cross-Compilation Toolchain & Freestanding Runtime — **Done**

**Goal:** Build ARM Cortex-M0+ binaries directly without `pico-sdk`'s CMake machinery, while preserving `build/host/` for unit & compile-fail tests.

- [x] `cmake/toolchains/rp2040.cmake`:
  - `CMAKE_SYSTEM_NAME Generic`, `CMAKE_SYSTEM_PROCESSOR arm`, `arm-none-eabi-{gcc,g++,objcopy,objdump,size}`.
  - Flags: `-mcpu=cortex-m0plus -mthumb -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-use-cxa-atexit -ffunction-sections -fdata-sections -nostdlib -Wl,--gc-sections`.
- [x] `libs/rp2040/runtime/Freestanding.cpp`:
  - `__cxa_pure_virtual` trap handler, `__dso_handle`, and freestanding `memcpy`/`memset` (with `-fno-tree-loop-distribute-patterns`).

---

### Phase 3 — Standalone `boot2`, Linker Script & C++ `Startup.cpp` — **Done**

**Goal:** Remove `pico-sdk` completely from the build and link graph.

1. [x] **Stage-2 Bootloader (`libs/rp2040/boot/`)**
   - Self-contained `boot2_w25q080.S` + `boot2.ld` (Winbond W25Q16JV / W25Q080 Quad-SPI XIP at `clk_sys / 2`, zero `pico-sdk` includes).
   - `scripts/pad_boot2.py` pads the assembled `boot2` binary to 252 bytes and appends the RP2040 CRC32 checksum into `.boot2` (verified byte-for-byte identical across all 256 bytes to `pico-sdk`'s `bs2_default`).
2. [x] **Linker Script (`libs/rp2040/boot/rp2040.ld`)**
   - `FLASH (0x10000000, 2048K)` and `RAM (0x20000000, 256K)` with `.boot2` (asserted exact 256 bytes), 256-byte-aligned `.vectors` at `0x10000100`, `.text`/`.rodata`, `.init_array`, `.data` (`> RAM AT > FLASH`), `.bss`, and `_estack = 0x20040000`.
3. [x] **C++ Startup (`libs/rp2040/boot/Startup.cpp`)**
   - 48-entry Cortex-M0+ vector table in `.vectors` + 256-byte-aligned RAM relocation (`SCB.VTOR`) so `rp2040::hal::Nvic::set_handler()` works dynamically.
   - `Reset_Handler()` copies `.data`, zeroes `.bss`, relocates `VTOR`, runs `Clocks{}.init_default_125mhz()`, releases `IO_BANK0`/`PADS_BANK0`/`TIMER`/`PWM` from reset, executes `.init_array`, and enters `main()`.

- **Milestone Achieved:** `baremetal/CMakeLists.txt` builds into `build/baremetal/` via `./scripts/build --baremetal` with zero `pico-sdk` dependency:
  - `BlinkDemoBareMetal.elf`: **1,364 bytes** Flash, **192 bytes** RAM
  - `PwmDemoBareMetal.elf`: **1,432 bytes** Flash, **192 bytes** RAM

---

### Phase 4 — Standalone UF2 Conversion & Flashing — **Done**

**Goal:** Produce drag-and-drop `.uf2` images without `picotool` and support one-command flashing.

- [x] `scripts/elf2uf2.py` (pure Python, zero dependencies): reads `PT_LOAD` ELF32 segments by physical LMA (`p_paddr`), splits into 256-byte pages, wraps each in a 512-byte UF2 block with RP2040 family ID `0xe48bff56`, and emits `output/BlinkDemoBareMetal.uf2` & `output/PwmDemoBareMetal.uf2` (verified with `picotool info -a`).
- [x] Flashes directly via `./scripts/flash-uf2 output/BlinkDemoBareMetal.uf2 --wait`.

---

### Phase 5 — SVD Code Generation & Scaling Across Peripherals — **Done**

**Goal:** Stop hand-writing register maps and scale cleanly to the entire RP2040 (and eventually RP2350).

- [x] `scripts/svd2mmio.py` parses `pico-sdk/src/rp2040/hardware_regs/RP2040.svd` into `libs/rp2040/include/rp2040/regs/svd/*.hpp` (31 peripheral groups covering all 36 RP2040 peripheral instances, plus `regs/svd/All.hpp`):
  - Automatically infers `access::{RO, WO, RW, Fifo, W1C, RW1C}` (enforcing `Fifo` on non-APB buses `SIO`, `PPB`, `SSI`, `USB_DEVICE_DPRAM`).
  - Emits typed `FlagField`, `Field`, and `EnumField` descriptors, exact gap padding, `derivedFrom` multi-instance accessors (`spi<0/1>()`, `i2c<0/1>()`, `pio<0/1>()`, `uart<0/1>()`), and `sizeof`/`offsetof` `static_assert`s for every register.

---

### Phase 6 — Higher-Level C++ HAL & Async Runtime — **Done**

**Goal:** Build the ergonomic C++23 layer on top of the generated register blocks:

- [x] **Broader portable concepts (`libs/drivers/Concepts.hpp`)**: `OutputPin`, `InputPin`, `DelayTimer`, `PwmChannel`, `SpiBus`, `I2cBus`, and `BusError`.
- [x] **Ownership & RAII**: move-only `hal::DmaChannel<0..11>`, `hal::PioBlock<0..1>` + move-only `hal::PioStateMachine<Idx, 0..3>`, `hal::SpinLock<0..31>` + move-only `hal::SpinLockGuard` (combining `ScopedIrqDisable` + SIO hardware spinlock).
- [x] **Type-safe `std::expected` + `std::span<std::byte>` I/O**: `hal::Spi<0..1>` (`drivers::SpiBus`) and `hal::I2c<0..1>` (`drivers::I2cBus`) built directly on `regs::svd::{Spi,I2c}`.
- [x] **Zero-allocation C++23 coroutine `WFI` runtime (`libs/util/Async.hpp`)**: `StaticFramePool`, `StaticTask`, `Signal`, `yield()`, and `Executor` — demonstrated in `AsyncBlinkBareMetal.uf2` (2 concurrent coroutines woken by Hardware Alarm 0 IRQ out of `WFI` in **2,080 B Flash / 716 B RAM**, zero `malloc`, zero `pico-sdk`).
- [ ] **Optional 3rd-party C stacks (future extension)**: link upstream `tinyusb`, `lwip`, `mbedtls`, `btstack`, or `cyw43-driver` against `regs::svd::Usb` + `hal::Spi`.

---

## 3. Verification Checklist (Host + Hardware)

| Stage | Status | Host Verification (`ctest`) | Real Pico Hardware Verification |
| --- | --- | --- | --- |
| Phase 0 (Option A) | Done | 27/27 tests pass (`mmio`, `drivers`, `rp2040`, `compile_fail`) | `BlinkDemo` & `UartDemo` flash via `scripts/flash-uf2`; USB CDC + UART0 loopback works |
| Phase 1 (GPIO + Timer) | Done | `TestLed`, `TestGpio`, `TestTimer` pass | GP25 LED blinks at 1 Hz with zero `pico-sdk` includes in `BlinkDemo` |
| Phase 1 (Resets + Clocks/PLL) | Done | 47/47 tests pass (`TestResets`, `TestClocks`, `TestNvic`, `TestRingBuffer`, etc.) | Zero `hardware/*` includes across all 5 demos (`output/*.uf2`) |
| Phase 2–4 (Standalone Bare-Metal) | Done | `build/baremetal/` compiles with `-Wall -Wextra -Wpedantic -Werror`; `boot2` byte-identical to Pico SDK; UF2s verified with `picotool info` | `BlinkDemoBareMetal.uf2` (1,364 B Flash / 192 B RAM) & `PwmDemoBareMetal.uf2` (1,432 B Flash / 192 B RAM) ready to flash via `scripts/flash-uf2` |
| Phase 5–6 (SVD + HAL + Async) | Done | 31 SVD headers + SPI/I2C/DMA/PIO/SpinLock/Async tests pass under `-Werror` | `AsyncBlinkBareMetal.uf2` (2,308 B Flash / 720 B RAM) runs 2 zero-heap C++23 coroutines woken by Timer Alarm 0 IRQ out of `WFI` |
| Standalone USB CDC (TinyUSB + C++23 DCD) | Done | `UsbDeviceController` host tests (5 tests, 60/60 total) + zero `malloc`/`printf`/`pico-sdk` symbols verified | `UsbSerialBareMetal.uf2` (13.2 KB), `UartDemoBareMetal.uf2` (12.7 KB), `IrqDemoBareMetal.uf2` (11.0 KB), and `AdcDemoBareMetal.uf2` (11.8 KB) enumerate as USB CDC-ACM (`2e8a:000a`) using upstream TinyUSB `0.18.0` + our C++23 RP2040 DCD |
