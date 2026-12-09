# Architecture Overview

## Layered Design

The codebase is organized into three header-only C++23 libraries plus standalone firmware demos, keeping hardware-agnostic logic cleanly separated from silicon register maps:

1. **MMIO Core (`libs/mmio`, CMake `pico::mmio`, namespace `mmio`)** — Hardware-agnostic typed register primitives:
   - `Access.hpp`: Access policy tags (`RO`, `WO`, `RW`, `Fifo`, `W1C`, `RW1C`), C++20 capability concepts (`Readable`, `Writable`, `Modifiable`, `WriteOneToClear`), and compile-time mask/overlap helpers.
   - `AtomicOps.hpp`: Zero-size backend policies implementing RP2040/RP2350 APB atomic register aliases (`+0x1000` XOR, `+0x2000` SET, `+0x3000` CLR, `hw_write_masked`) plus a host-RAM simulation backend (`SimulatedRp2040AtomicOps`).
   - `Field.hpp`: Typed bitfield descriptors (`Field`, `EnumField`, `FlagField`) with compile-time bounds validation.
   - `Register.hpp`: Standard-layout CRTP `Register` wrapping a single `volatile StorageT raw_` with zero extra bytes.

2. **Chip-Agnostic Device Drivers (`libs/drivers`, CMake `pico::drivers`, namespace `drivers`)** — Reusable devices constrained by C++20 HAL concepts:
   - `Concepts.hpp`: `OutputPin` and `InputPin` concepts decoupling device logic from any specific MCU.
   - `Led.hpp`: Polarity-aware `Led<PinT, Polarity>` (`ActiveHigh` / `ActiveLow`) working with any `OutputPin` (RP2040, RP2350, or a host mock pin).

3. **RP2040 Support (`libs/rp2040`, CMake `pico::rp2040`)** — Separated by folder and matching namespace:
   - `AddressMap.hpp` (`rp2040::addr`): Single source of truth for all peripheral MMIO base addresses plus the centralized `mmio_at<RegBlock, Base>()` binding helper.
   - `regs/` (`rp2040::regs`): Pure 1:1 silicon register maps (`IoBank0`, `PadsBank0`, `Sio`, `Timer`, `Uart`), each verified against `pico-sdk` via `sizeof`/`offsetof` `static_assert`s. `Sio` models RP2040's single-cycle IOPORT (`0xd0000000`) using dedicated `WO` SET/CLR/XOR registers and `access::Fifo` on `gpio_out`/`gpio_oe` so APB aliases can never be misapplied to SIO.
   - `hal/` (`rp2040::hal`): Hand-written peripheral drivers (`GpioPin<N>`, `Timer` + `SteadyClock`, `Uart` with RAII `LcrGuard` and `set_loopback`). `GpioPin` is `static_assert`-checked against `drivers::OutputPin` and `drivers::InputPin`.
   - `board/Pico.hpp` (`rp2040::board::pico`): Board constants (`kXoscHz`, `kDefaultSysClockHz`, default pin numbers) and typed device aliases (`OnboardLed`, `Uart0TxPin`, `Uart0RxPin`).

4. **Firmware Demos (`firmware/demo/`)** — Real RP2040 targets cross-compiled to `.uf2`:
   - `demo/blink` (`BlinkDemo`): Uses only `rp2040/board/Pico.hpp` and `rp2040/hal/Timer.hpp` (zero `pico-sdk` `#include`s; links `pico_runtime` only for `crt0`/boot2/clock init).
   - `demo/uart` (`UartDemo`): USB CDC console (`pico_enable_stdio_usb`), onboard LED via `OnboardLed`, and live PL011 `UART0` internal hardware loopback (`set_loopback(true)`).

## Hybrid Compile-Time Safety Model

`mmio::Register` combines two C++20/23 mechanisms:

- **`requires` clauses on named access concepts** (`Readable`, `Writable`, `Modifiable`, `WriteOneToClear`) enforce *register capabilities*. Invalid methods are removed from overload resolution, enabling accurate concept/SFINAE introspection and cleaner IDE autocomplete.
- **`static_assert` checks inside method bodies** enforce *argument invariants* (cross-register field mismatches, duplicate or overlapping bitmasks, multi-bit fields passed to `set()`/`toggle()`/`clear_flags()`), yielding clear custom compiler diagnostics.

## Dual Build & Host Testability

- **Host build (`build/host/`)**: Compiles examples and runs 27 CTest checks (GoogleTest unit suites for `mmio`, chip-agnostic `drivers`, and `rp2040` using `SimulatedRp2040AtomicOps`, plus 7 CTest negative compilation checks verifying both `requires` and `static_assert` failures).
- **Firmware build (`build/pico/`)**: Cross-compiles `firmware/` with `arm-none-eabi-g++` (`-std=c++23`) into `.elf` and `.uf2` images.
- **IDE integration (`.clangd`)**: Routes `libs/` and `tests/` to `build/host/compile_commands.json` and `firmware/.*` to `build/pico/compile_commands.json` with `--target=arm-none-eabi` and the ARM newlib/libstdc++ system include paths.
