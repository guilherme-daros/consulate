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

### Phase 2 — Standalone ARM Cross-Compilation Toolchain & Freestanding Runtime

**Goal:** Build ARM Cortex-M0+ binaries directly without `pico-sdk`'s CMake machinery, while preserving `build/host/` for unit & compile-fail tests.

- Add `cmake/toolchains/rp2040.cmake`:
  - `CMAKE_SYSTEM_NAME Generic`, `CMAKE_SYSTEM_PROCESSOR arm`
  - `arm-none-eabi-gcc` / `arm-none-eabi-g++` / `arm-none-eabi-objcopy` / `arm-none-eabi-size`
  - Flags: `-mcpu=cortex-m0plus -mthumb -fno-exceptions -fno-rtti -fno-threadsafe-statics -ffunction-sections -fdata-sections`
  - Linker flags: `-Wl,--gc-sections -nostartfiles --specs=nosys.specs` (or `-nostdlib` once freestanding stubs are in place)
- Add `libs/rp2040/runtime/Freestanding.cpp`:
  - `__cxa_pure_virtual` trap handler
  - Optional compile-time/link-time guard forbidding accidental `operator new` heap allocations
  - `__aeabi_*` / `memcpy` / `memset` (from `libgcc`/newlib-nano or RP2040 Bootrom table lookup)

---

### Phase 3 — Standalone `boot2`, Linker Script & C++ `Startup.cpp`

**Goal:** Remove `pico-sdk` completely from the build and link graph.

1. **Stage-2 Bootloader (`libs/rp2040/boot/`)**
   - Include a minimal `boot2_w25q080.S` (standard Pico flash, Quad-SPI) and a fallback `boot2_generic_03h.S` (works on any SPI flash).
   - Add `scripts/pad_boot2.py` (~35 lines) padding the assembled `boot2` binary to 252 bytes and appending the RP2040 CRC32 checksum (polynomial `0x04c11db7`, init `0xffffffff`, non-reflected) into section `.boot2`.
2. **Linker Script (`libs/rp2040/boot/rp2040.ld`)**
   - Memory regions:
     - `FLASH (rx) : ORIGIN = 0x10000000, LENGTH = 2048K`
     - `RAM   (rwx): ORIGIN = 0x20000000, LENGTH = 256K` (contiguous striped SRAM0–3; SRAM4/5 optional)
   - Section order:
     1. `.boot2` at `0x10000000` (exact 256 bytes, `ASSERT(. == 0x10000100)`)
     2. `.vectors` at `0x10000100` (256-byte aligned Cortex-M0+ vector table: Initial SP + 15 core exceptions + 32 RP2040 IRQs)
     3. `.text`, `.rodata`, `.preinit_array`, `.init_array`
     4. `.data` (VMA in `RAM`, LMA in `FLASH`, exporting `_sdata`, `_edata`, `_sidata`)
     5. `.bss` (exporting `_sbss`, `_ebss`)
     6. `_estack = ORIGIN(RAM) + LENGTH(RAM)`
3. **C++ Startup (`libs/rp2040/boot/Startup.cpp`)**
   - Define the vector table as a `constexpr` array placed in `.vectors` (`__attribute__((section(".vectors"), used))`).
   - Implement `Reset_Handler()` in C++: copy `.data`, zero `.bss`, iterate `[__init_array_start, __init_array_end)`, call `main()`, and loop on `wfi` if `main()` returns.
   - Provide weak default handlers for `NMI`, `HardFault`, `SVCall`, `PendSV`, `SysTick`, and all 32 RP2040 IRQs.

- **Milestone:** `arm-none-eabi-size` reports a clean bare-metal `.elf` (< 4 KB for blink + UART) with zero `pico-sdk` objects linked.

---

### Phase 4 — Standalone UF2 Conversion & Flashing

**Goal:** Produce drag-and-drop `.uf2` images without `picotool` and support one-command SWD flashing.

- Add `scripts/elf2uf2.py` (~70 lines, zero external dependencies):
  - Reads `PT_LOAD` segments from the `.elf`, splits into 256-byte payload blocks, wraps each in a 512-byte UF2 block with RP2040 family ID `0xe48bff56`, and writes `<target>.uf2` as a CMake `POST_BUILD` step.
- Reuse `scripts/flash-uf2` for WSL2 BOOTSEL flashing, plus an optional OpenOCD SWD flash helper (`scripts/flash`):
  ```bash
  openocd -f interface/cmsis-dap.cfg -f target/rp2040.cfg \
    -c "adapter speed 5000" \
    -c "program build/pico/demo/blink/BlinkDemo.elf verify reset exit"
  ```

---

### Phase 5 — SVD Code Generation & Scaling Across Peripherals

**Goal:** Stop hand-writing register maps and scale cleanly to the entire RP2040 (and eventually RP2350).

- Write `scripts/svd2mmio.py` parsing the official `rp2040.svd` XML into `libs/rp2040/include/rp2040/regs/*.hpp`:
  - Emits `mmio::Register` structs with exact padding, `access::RO` / `WO` / `RW` / `W1C` / `RW1C` / `Fifo` policies, `Field` / `FlagField` / `EnumField` aliases, and `sizeof` / `offsetof` `static_assert`s.
  - Covers `SPI`, `I2C`, `PWM`, `ADC`, `DMA`, `PIO`, `WATCHDOG`, `RTC`, `USBCTRL`, `NVIC`.

---

### Phase 6 — Higher-Level C++ HAL & Async Runtime

**Goal:** Build the ergonomic C++ layer on top of the generated register blocks:

- **Ownership & RAII**: move-only `Pin<N>` with `rp2040/PinMap.hpp` compile-time pin-mux validation, `DmaChannel`, `PioStateMachine`, `SpinLockGuard`, `IrqGuard`.
- **Type-safe I/O**: `std::expected<T, Error>` + `std::span<std::byte>` across UART, SPI, I2C, and Flash.
- **Zero-allocation C++20/23 coroutines**: static `WFI`/`WFE` executor waking tasks from NVIC IRQs (`co_await uart.read(buf)`, `co_await timer.sleep(10ms)`).
- **Optional 3rd-party C stacks**: link generic upstream `lwip`, `mbedtls`, `btstack`, `tinyusb`, and `cyw43-driver`, supplying only their small RP2040 port glue against our C++ HAL.

---

## 3. Verification Checklist (Host + Hardware)

| Stage | Status | Host Verification (`ctest`) | Real Pico Hardware Verification |
| --- | --- | --- | --- |
| Phase 0 (Option A) | Done | 27/27 tests pass (`mmio`, `drivers`, `rp2040`, `compile_fail`) | `BlinkDemo` & `UartDemo` flash via `scripts/flash-uf2`; USB CDC + UART0 loopback works |
| Phase 1 (GPIO + Timer) | Done | `TestLed`, `TestGpio`, `TestTimer` pass | GP25 LED blinks at 1 Hz with zero `pico-sdk` includes in `BlinkDemo` |
| Phase 1 (Resets + Clocks/PLL) | Done | 47/47 tests pass (`TestResets`, `TestClocks`, `TestNvic`, `TestRingBuffer`, etc.) | Zero `hardware/*` includes across all 5 demos (`output/*.uf2`) |
| Phase 2–4 (Standalone Bare-Metal) | Pending | Cross-build compiles with `-Wall -Wextra -Wpedantic -Werror` | Cold boot from flash via `.uf2` (no `pico-sdk` linked); `< 4 KB` binary |
| Phase 5–6 (SVD + HAL) | Pending | Generated headers compile standalone + layout `static_assert`s | Loopback tests for SPI/I2C/UART/DMA on board |
