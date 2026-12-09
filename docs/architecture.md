# Architecture Overview

## Layered Design

The codebase is organized into four header-only C++23 libraries plus standalone RP2040 firmware demos, keeping hardware-agnostic logic cleanly separated from silicon register maps:

1. **MMIO Core (`libs/mmio`, CMake `pico::mmio`, namespace `mmio`)** — Hardware-agnostic typed register primitives:
   - `Access.hpp`: Access policy tags (`RO`, `WO`, `RW`, `Fifo`, `W1C`, `RW1C`), C++20 capability concepts (`Readable`, `Writable`, `Modifiable`, `WriteOneToClear`), and compile-time mask/overlap helpers.
   - `AtomicOps.hpp`: Zero-size backend policies implementing RP2040/RP2350 APB atomic register aliases (`+0x1000` XOR, `+0x2000` SET, `+0x3000` CLR, `hw_write_masked`) plus a host-RAM simulation backend (`SimulatedRp2040AtomicOps`).
   - `Field.hpp`: Typed bitfield descriptors (`Field`, `EnumField`, `FlagField`) with compile-time bounds validation.
   - `Register.hpp`: Standard-layout CRTP `Register` wrapping a single `volatile StorageT raw_` with zero extra bytes, supporting both compile-time field operations and dynamic bitmask atomic ops (`set_mask`, `clear_mask`, `toggle_mask`, `clear_flags_mask`).

2. **Embedded Utilities (`libs/util`, CMake `pico::util`, namespace `util`)** — Chip-agnostic zero-allocation primitives:
   - `RingBuffer.hpp`: Lock-free single-producer/single-consumer `util::RingBuffer<T, Capacity>` for ISR-to-main communication. Uses only atomic loads/stores (`acquire`/`release`) with power-of-two capacity and free-running indices, making it natively lock-free on ARM Cortex-M0+ (no `LDREX`/`STREX` or `libatomic` needed).

3. **Chip-Agnostic Device Drivers (`libs/drivers`, CMake `pico::drivers`, namespace `drivers`)** — Reusable devices constrained by C++20 HAL concepts:
   - `Concepts.hpp`: `OutputPin` and `InputPin` concepts decoupling device logic from any specific MCU.
   - `Led.hpp`: Polarity-aware `Led<PinT, Polarity>` (`ActiveHigh` / `ActiveLow`) working with any `OutputPin` (RP2040, RP2350, or a host mock pin).

4. **RP2040 Support (`libs/rp2040`, CMake `pico::rp2040`)** — Separated by folder and matching namespace:
   - `AddressMap.hpp` (`rp2040::addr`): Single source of truth for all peripheral MMIO base addresses (APB peripherals, `SIO`, and Cortex-M0+ `PPB`/`NVIC`/`SCB`) plus the centralized `mmio_at<RegBlock, Base>()` binding helper.
   - `PinMap.hpp` (`rp2040::pinmap`): `constexpr` RP2040 Bank 0 (GPIO 0..29) peripheral mux validation tables for UART, I2C, SPI, PWM slice/channel deduction, and ADC channel mapping.
   - `regs/` (`rp2040::regs`): Pure 1:1 silicon register maps (`Adc`, `Clocks`, `IoBank0`, `Nvic` + `Scb`, `PadsBank0`, `Pll`, `Pwm`, `Resets`, `Sio`, `Timer`, `Uart`, `Watchdog`, `Xosc`), each verified against `pico-sdk` via `sizeof`/`offsetof` `static_assert`s. Non-APB buses — `SIO` (`0xd0000000`) and Cortex-M0+ `PPB`/`NVIC`/`SCB` (`0xe0000000`) — use `access::Fifo`/`WO`/`RO` so RP2040 APB atomic aliases can never be misapplied to them.
   - `hal/` (`rp2040::hal`): Hand-written peripheral drivers:
     - `Resets.hpp`: `Resets` (`reset_block<Blocks...>()`, `unreset_block_blocking<Blocks...>()`, `reset_unreset_block_blocking<Blocks...>()`, watchdog select mask).
     - `Clocks.hpp`: `Clocks` (`XOSC`, `constexpr`-validated `PllConfig` for `PLL_SYS`/`PLL_USB`, glitchless clock mux switching, 1 MHz `WATCHDOG_TICK`, full `init_default_125mhz()` bring-up, live register frequency readback, and `FC0` frequency counter).
     - `Gpio.hpp`: `GpioPin<N>` (pulls, hysteresis, drive/slew, signal overrides, per-core & dormant-wake IRQs, `static_assert`-checked against `drivers::OutputPin` and `drivers::InputPin`), `GpioPort` (masked SIO ops, bank voltage, `dispatch_irqs`), and `GpioIrqEvent`.
     - `Nvic.hpp`: `Nvic` (IRQ enable/disable, pending flags, 2-bit `IPR` priorities, and RAM vector table installation via `SCB.VTOR` + `dmb`) and `ScopedIrqDisable` (RAII `PRIMASK` critical section guard).
     - `Timer.hpp`: `Timer` (64-bit timestamps, wrap-safe busy-wait, 4 hardware alarms) and `SteadyClock` (`std::chrono` clock).
     - `Pwm.hpp`: `PwmSlice` and compile-time pin-deducing `PwmOutput<PinNum>`.
     - `Adc.hpp`: 12-bit SAR `Adc` (analog pin init, single-shot reads, on-chip temp sensor, `constexpr` mV and °C conversions).
     - `Uart.hpp`: PL011 `Uart` with RAII `LcrGuard`, hardware flow control, loopback, and frame error decoding.
   - `board/Pico.hpp` (`rp2040::board::pico`): Board constants (`kXoscHz`, `kDefaultSysClockHz`, default pin numbers) and typed device aliases (`OnboardLed`, `Uart0TxPin`, `Uart0RxPin`).

5. **Firmware Demos (`firmware/demo/`)** — Real RP2040 targets cross-compiled with `.uf2` images emitted directly to `output/`:
   - `demo/blink` (`BlinkDemo.uf2`): `OnboardLed` + `Timer` (zero `pico-sdk` `#include`s; links `pico_runtime` only for `crt0`/boot2/clock init).
   - `demo/pwm` (`PwmDemo.uf2`): Smooth gamma-corrected LED breathing on GP25 via `PwmOutput<kLedPin>` + `Timer` (`pico_runtime` only).
   - `demo/uart` (`UartDemo.uf2`): USB CDC console (`pico_enable_stdio_usb`), `OnboardLed`, and live PL011 `UART0` internal hardware loopback.
   - `demo/irq` (`IrqDemo.uf2`): GPIO falling-edge interrupt handling via `Nvic` (`SCB.VTOR` + `ISER`), `GpioPort::dispatch_irqs()`, and a lock-free `util::RingBuffer<GpioIrqEvent, 16>` ISR-to-main queue (zero `hardware/irq.h`, zero `volatile` globals).
   - `demo/adc` (`AdcDemo.uf2`): 12-bit SAR ADC reading the on-chip temperature sensor and `GP26`/`ADC0` over USB CDC.

## Hybrid Compile-Time Safety Model

`mmio::Register` combines two C++20/23 mechanisms:

- **`requires` clauses on named access concepts** (`Readable`, `Writable`, `Modifiable`, `WriteOneToClear`) enforce *register capabilities*. Invalid methods are removed from overload resolution, enabling accurate concept/SFINAE introspection and cleaner IDE autocomplete.
- **`static_assert` checks inside method bodies** enforce *argument invariants* (cross-register field mismatches, duplicate or overlapping bitmasks, multi-bit fields passed to `set()`/`toggle()`/`clear_flags()`), yielding clear custom compiler diagnostics.

## Dual Build, Host Testability & Tooling

- **Host build (`build/host/`)**: Compiles host examples (`output/RegisterApp`, `output/UartDriverApp`) and runs **47 CTest checks** — GoogleTest suites for `mmio`, `util` (`RingBuffer` including a multi-threaded SPSC stress test), `drivers`, and `rp2040` (UART, GPIO/PinMap, Timer, PWM, ADC, NVIC, Resets, Clocks/PLL via `SimulatedRp2040AtomicOps`), plus 7 CTest negative compilation checks verifying `requires` and `static_assert` failures.
- **Firmware build (`build/pico/`)**: Cross-compiles `firmware/` with `arm-none-eabi-g++` (`-std=c++23`), writing all `.uf2` images directly to `output/` while keeping `.elf`/`.bin`/`.hex`/`.dis`/`.map` under `build/pico/demo/`.
- **IDE integration (`.clangd`)**: Routes `libs/`, `examples/`, and `tests/` to `build/host/compile_commands.json` (GCC 15 system headers + all four library include paths) and `firmware/.*` to `build/pico/compile_commands.json` (`--target=arm-none-eabi` + ARM newlib/libstdc++ system headers).
- **Helper scripts (`scripts/`)**:
  - `scripts/build`: Unified wrapper for host builds/tests (`-es`, `-t`) and Pico firmware builds (`-f`).
  - `scripts/flash-uf2`: Auto-detects a BOOTSEL `RPI-RP2` drive from WSL2 via `drvfs` and flashes a `.uf2` image.
  - `scripts/attach-serial`: Forwards the Pico's USB CDC serial device from Windows into WSL2 via `usbipd-win` and optionally launches `tio --no-reconnect`.
