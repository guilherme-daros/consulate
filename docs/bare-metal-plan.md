# Bare-Metal RP2040 Migration Plan (Option A → Option B)

This document describes how to move `playground/` from host-only simulation to running on a real Raspberry Pi Pico (RP2040) — starting with **Option A** (booting via `pico-sdk`) and migrating incrementally to **Option B** (100% standalone C++23 bare-metal firmware with zero `pico-sdk` dependency).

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
   - Initializes peripheral drivers (`UartDriver`, `Timer`, etc.).

---

## 2. Phased Plan

### Phase 0 — Option A Baseline (Real Hardware Bring-Up via `pico-sdk`)

**Goal:** Prove `pico::mmio` (`Rp2040AtomicOps`) and `rp2040::UartDriver` work on real silicon immediately, using the already-cloned `pico-sdk` for boot2, clocks, resets, pin-mux, and `.uf2` generation.

- Add a `firmware/uart_blink/` target that includes `pico_sdk_init.cmake` (`PICO_SDK_PATH=../pico-sdk`) and links `pico::rp2040` alongside `hardware_clocks`, `hardware_resets`, `hardware_timer`, and `hardware_gpio`.
- Implement a thin `PicoUart0Platform` (~20 lines) mapping `UartDriver`'s `Platform` interface directly to `pico-sdk`:
  - `clock_hz()` → `clock_get_hz(clk_peri)`
  - `reset()` / `unreset()` → `reset_block_num(RESET_UART0)` / `unreset_block_num_wait_blocking(RESET_UART0)`
  - `busy_wait_us(us)` → `busy_wait_us(us)`
  - `tight_loop()` → `tight_loop_contents()`
- Configure GP0/GP1 with `gpio_set_function(0/1, GPIO_FUNC_UART)`, bind `rp2040::uart0()`, and transmit over 115200 8N1.
- **Milestone:** Flash `.uf2` via BOOTSEL and see output on a USB-UART adapter attached to GP0/GP1.

---

### Phase 1 — Replace `pico-sdk` Hardware Calls One Block at a Time

**Goal:** Eliminate every `pico-sdk` hardware driver call from firmware while still relying on `pico-sdk` only for boot2/crt0/UF2. Each new peripheral is added under `libs/rp2040/include/rp2040/` with host unit tests in `tests/rp2040/`.

1. **Resets (`Resets.hpp`, `RESETS_BASE = 0x4000c000`)**
   - Registers: `RESET` (`RW`), `WDSEL` (`RW`), `RESET_DONE` (`RO`).
   - Driver helper: `reset_block<Blocks...>()` (atomic `set`), `unreset_block_blocking<Blocks...>()` (atomic `clear` + poll `RESET_DONE`).
2. **GPIO & Pads (`IoBank0.hpp`, `PadsBank0.hpp`, `Sio.hpp`)**
   - `IO_BANK0_BASE = 0x40014000`, `PADS_BANK0_BASE = 0x4001c000`, `SIO_BASE = 0xd0000000`.
   - Typed `Pin<N>` wrapper setting `FUNCSEL` (e.g. `FuncSel::Uart`, `FuncSel::Sio`), pull-ups/downs, drive strength, slew rate, and SIO atomic `GPIO_OUT_SET` / `GPIO_OUT_CLR` / `GPIO_OUT_XOR` (blink GP25 LED!).
3. **Timer (`Timer.hpp`, `TIMER_BASE = 0x40054000`)**
   - Registers: `TIMELR`/`TIMEHR` (latched 64-bit read), `TIMERAWL`/`TIMERAWH` (unlatched), `ALARM0..3`, `INTR` (`W1C`), `INTE` (`RW`).
   - `rp2040::SteadyClock` compatible with `std::chrono`, plus `busy_wait(std::chrono::microseconds)` replacing `pico-sdk`'s `busy_wait_us`.
4. **Clocks, Crystal & PLL (`Xosc.hpp`, `Pll.hpp`, `Clocks.hpp`)**
   - `XOSC_BASE = 0x40024000`, `PLL_SYS_BASE = 0x40028000`, `CLOCKS_BASE = 0x40008000`.
   - Start 12 MHz `XOSC` (wait `STATUS.STABLE`).
   - Configure `PLL_SYS` with `constexpr`-checked parameters (`REFDIV=1`, `FBDIV=125` → 1500 MHz VCO, `POSTDIV1=6`, `POSTDIV2=2` → 125 MHz; verify VCO in `[750, 1600]` MHz at compile time).
   - Switch `CLK_REF` → `XOSC`, `CLK_SYS` → `PLL_SYS`, `CLK_PERI` → `CLK_SYS` (or `XOSC`), and configure `WATCHDOG_TICK` (`12` cycles → 1 MHz tick for `TIMER`).

- **Milestone:** `NativeRp2040Platform` uses **only** `pico::rp2040` headers — zero `#include "hardware/..."` from `pico-sdk`.

---

### Phase 2 — Standalone ARM Cross-Compilation Toolchain & Freestanding Runtime

**Goal:** Build ARM Cortex-M0+ binaries directly from `playground/CMakeLists.txt` without `pico-sdk`'s CMake machinery, while preserving the host GCC/Clang build for unit & compile-fail tests.

- Add `cmake/toolchains/rp2040.cmake`:
  - `CMAKE_SYSTEM_NAME Generic`, `CMAKE_SYSTEM_PROCESSOR arm`
  - `arm-none-eabi-gcc` / `arm-none-eabi-g++` / `arm-none-eabi-objcopy` / `arm-none-eabi-size`
  - Flags: `-mcpu=cortex-m0plus -mthumb -fno-exceptions -fno-rtti -fno-threadsafe-statics -ffunction-sections -fdata-sections`
  - Linker flags: `-Wl,--gc-sections -nostartfiles --specs=nosys.specs` (or `-nostdlib` once freestanding stubs are in place)
- Add `libs/rp2040/runtime/Freestanding.cpp`:
  - `__cxa_pure_virtual` trap handler
  - Optional compile-time/link-time guard forbidding accidental `operator new` heap allocations
  - `__aeabi_*` / `memcpy` / `memset` (either from `libgcc`/newlib-nano or RP2040 Bootrom table lookup)
- Extend `scripts/build` with `--target host|rp2040` (using `build/host/` and `build/pico/` directories).

---

### Phase 3 — Standalone `boot2`, Linker Script & C++ `Startup.cpp`

**Goal:** Remove `pico-sdk` completely from the build and link graph.

1. **Stage-2 Bootloader (`libs/rp2040/boot/`)**
   - Include a minimal `boot2_w25q080.S` (standard Pico flash, Quad-SPI) and a fallback `boot2_generic_03h.S` (works on any SPI flash).
   - Add a small Python script (`scripts/pad_boot2.py`, ~35 lines) that pads the assembled `boot2` binary to 252 bytes and appends the RP2040 CRC32 checksum (polynomial `0x04c11db7`, init `0xffffffff`, non-reflected), emitting a linkable object/assembly file in section `.boot2`.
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
   - Implement `Reset_Handler()` in C++: copy `.data`, zero `.bss`, iterate `[__init_array_start, __init_array_end)`, call `main()`, and loop on `wfi` if `main()` ever returns.
   - Provide weak default handlers for `NMI`, `HardFault`, `SVCall`, `PendSV`, `SysTick`, and all 32 RP2040 IRQs.

- **Milestone:** `arm-none-eabi-size` reports a clean, tiny bare-metal `.elf` (< 4 KB for blink + UART) with zero `pico-sdk` objects linked.

---

### Phase 4 — Standalone UF2 Conversion & Flashing

**Goal:** Produce drag-and-drop `.uf2` images and support one-command SWD flashing.

- Add `scripts/elf2uf2.py` (~70 lines, zero external dependencies):
  - Reads `PT_LOAD` segments from the `.elf` (using `arm-none-eabi-objcopy -O binary` or Python ELF parsing), splits into 256-byte payload blocks, wraps each in a 512-byte UF2 block with RP2040 family ID `0xe48bff56`, and writes `<target>.uf2` as a CMake `POST_BUILD` step.
- Optional OpenOCD flash helper (`scripts/flash`):
  ```bash
  openocd -f interface/cmsis-dap.cfg -f target/rp2040.cfg \
    -c "adapter speed 5000" \
    -c "program build/pico/output/BlinkUart.elf verify reset exit"
  ```
- **Milestone:** Drag-and-drop `.uf2` (or `openocd`) boots the Pico cleanly from cold power-on, blinks GP25, and streams UART0 at 115200 8N1.

---

### Phase 5 — SVD Code Generation & Scaling Across Peripherals

**Goal:** Stop hand-writing register maps and scale cleanly to the entire RP2040 (and eventually RP2350).

- Write `scripts/svd2mmio.py` parsing the official `rp2040.svd` XML into `libs/rp2040/include/rp2040/regs/*.hpp`:
  - Emits `mmio::Register` structs with exact padding, `access::RO` / `RW` / `W1C` / `Fifo` policies, `Field` / `FlagField` / `EnumField` aliases, and `sizeof` / `offsetof` `static_assert`s.
  - Covers `SPI`, `I2C`, `PWM`, `ADC`, `DMA`, `PIO`, `WATCHDOG`, `RTC`, `USBCTRL`, `SIO`, `NVIC`.

---

### Phase 6 — Higher-Level C++ HAL & Async Runtime

**Goal:** Build the ergonomic C++ layer on top of the generated register blocks:

- **Ownership & RAII**: move-only `Pin<N>` (compile-time pin-mux validation), `DmaChannel`, `PioStateMachine`, `SpinLockGuard`, `IrqGuard`.
- **Type-safe I/O**: `std::expected<T, Error>` + `std::span<std::byte>` across UART, SPI, I2C, and Flash.
- **Zero-allocation C++20/23 coroutines**: static `WFI`/`WFE` executor waking tasks from NVIC IRQs (`co_await uart.read(buf)`, `co_await timer.sleep(10ms)`).
- **Optional 3rd-party C stacks**: link generic upstream `lwip`, `mbedtls`, `btstack`, `tinyusb`, and `cyw43-driver`, supplying only their small RP2040 port glue against our C++ HAL.

---

## 3. Verification Checklist (Host + Hardware)

| Stage | Host Verification (`ctest`) | Real Pico Hardware Verification |
| --- | --- | --- |
| Phase 0 (Option A) | Existing 16/16 tests pass | UART0 GP0/GP1 prints at 115200 8N1; `set_format` live switch works |
| Phase 1 (`RESETS`/`GPIO`/`TIMER`/`CLOCKS`) | Unit tests for PLL math, reset sequences, pin-mux offsets | GP25 LED blinks at exact 1 Hz (`SteadyClock`); UART0 clock accurate |
| Phase 2–4 (Standalone Bare-Metal) | Cross-build compiles with `-Wall -Wextra -Wpedantic -Werror` | Cold boot from flash via `.uf2` (no `pico-sdk` linked); `< 4 KB` binary |
| Phase 5–6 (SVD + HAL) | Generated headers compile standalone + layout `static_assert`s | Loopback tests for SPI/I2C/UART/DMA on board |
