# Architecture Overview

## Layered Design

The codebase is organized into four header-only C++23 libraries plus standalone RP2040 firmware demos, keeping hardware-agnostic logic cleanly separated from silicon register maps:

1. **MMIO Core (`libs/mmio`, CMake `consulate::mmio`, namespace `mmio`)** — Hardware-agnostic typed register primitives:
   - `Access.hpp`: Access policy tags (`RO`, `WO`, `RW`, `Fifo`, `W1C`, `RW1C`), C++20 capability concepts (`Readable`, `Writable`, `Modifiable`, `WriteOneToClear`), and compile-time mask/overlap helpers.
   - `AtomicOps.hpp`: Zero-size backend policies implementing RP2040/RP2350 APB atomic register aliases (`+0x1000` XOR, `+0x2000` SET, `+0x3000` CLR, `hw_write_masked`) plus a host-RAM simulation backend (`SimulatedRp2040AtomicOps`).
   - `Field.hpp`: Typed bitfield descriptors (`Field`, `EnumField`, `FlagField`) with compile-time bounds validation.
   - `Register.hpp`: Standard-layout CRTP `Register` wrapping a single `volatile StorageT raw_` with zero extra bytes, supporting both compile-time field operations and dynamic bitmask atomic ops (`set_mask`, `clear_mask`, `toggle_mask`, `clear_flags_mask`).

2. **Embedded Core (`libs/core`, CMake `consulate::core`, namespaces `consulate::{io,sync,async}`)** — Chip-agnostic zero-allocation primitives:
   - `consulate/io/Format.hpp` (`consulate::io`): Zero-heap `consteval`-checked `print`, `println`, `format_to`, `BufferSink`, `Fixed<Decimals>`, and extensible `Formatter<T>` working under `-nostdlib -fno-exceptions` with any serial/buffer sink.
   - `consulate/io/Commands.hpp` (`consulate::io`): Zero-heap single-key command console. `CommandTable{Command{"t", "toggle LED", handler}, ..., HelpCommand{"?"}}` stores handlers by value in a `std::tuple` (no heap, no type erasure), matches ASCII letters case-insensitively, accepts `void()` or `void(char key)` handlers, drains any `read_byte()` source with `poll(source[, unmatched])` (or the compile-time `consulate::io::DefaultSource`, mirroring `DefaultSink`, with `poll([unmatched])`), and generates the `Commands: [t] toggle LED, ...` help line from the table. Used by the `usb_serial`, `watchdog` and `multicore` demos.
   - `consulate/time/Periodic.hpp` (`consulate::time`): `Periodic{1s, timer.now_us()}` + `due(now_us)` replaces hand-rolled `next_x_us` deadline bookkeeping. Fixed rate, at most one fire per call, resynchronizes after a long stall.
   - `consulate/io/EdgeDetector.hpp` (`consulate::io`): `EdgeDetector::update(bool)` returns `Edge::None/Rising/Falling`; replaces `was_connected` flags.
   - `consulate/sync/RingBuffer.hpp` (`consulate::sync`): Lock-free single-producer/single-consumer `RingBuffer<T, Capacity>` for ISR-to-main communication. Uses only atomic loads/stores (`acquire`/`release`) with power-of-two capacity and free-running indices, making it natively lock-free on ARM Cortex-M0+ (no `LDREX`/`STREX` or `libatomic` needed).
   - `consulate/async/Async.hpp` (`consulate::async`): Zero-heap-allocation C++23 coroutine runtime and event-driven executor (`StaticFramePool<..., PoolId>`, `StaticTask`, `Signal`, `Waker`, `yield()`, `Executor`, `Runtime`) for bare-metal `WFI` multitasking under `-nostdlib -fno-exceptions`. Each task embeds an intrusive `TaskHeader`; `co_await signal` parks it until `notify()` (ISR-safe) wakes it onto the run queue, and the executor only polls woken tasks. Queue and waiter-list updates use a PRIMASK `IrqLock` (ARMv6-M has no atomic read-modify-write). The idle hook (`wfi`) runs only when the queue is empty, under the lock, so a wakeup between the check and the sleep is not lost. A distinct `PoolId` NTTP gives each executor (e.g. one per core) its own frame pool.
   - `consulate/async/TimerQueue.hpp` (`consulate::async`): `TimerQueue<Hw>` with `sleep_for(duration)` / `sleep_until(deadline_us)`. Sleeping tasks sit in a deadline-sorted intrusive list (equal deadlines keep arrival order); one hardware alarm (`AlarmHw` concept: `now_us`, `arm`, `disarm`) is armed for the earliest deadline and `on_alarm()` (called from its ISR) wakes every due task and re-arms. A sleeper destroyed while waiting unlinks itself and re-arms. Chip-agnostic and tested with a fake clock.
   - `consulate/async/Signals.hpp`, `consulate/async/Channel.hpp` (`consulate::async`): `ValueSignal<T>` (latest value wins), `EventFlags<Bits>` (accumulating bits; `wait(mask)` claims and clears the matching bits) and `Channel<T, N>` (bounded FIFO with `try_send`/`try_receive` for ISRs and awaitable `send`/`receive`). All share `detail::WaitList` with `Signal`; operations run under the PRIMASK `IrqLock`, so tasks and ISRs on one core may use either end concurrently. A send to a channel with a waiting receiver, and a receive from a full channel with waiting senders, hand the value over directly so a woken task cannot lose its item to a third party. Not safe across cores.

3. **Chip-Agnostic Device Drivers (`libs/drivers`, CMake `consulate::drivers`, namespace `drivers`)** — Reusable devices constrained by C++20/23 HAL concepts:
   - `Concepts.hpp`: `OutputPin`, `InputPin`, `DelayTimer`, `PwmChannel`, `SpiBus`, `I2cBus`, and `BusError` decoupling device logic from any specific MCU.
   - `Led.hpp`: Polarity-aware `Led<PinT, Polarity>` (`ActiveHigh` / `ActiveLow`) working with any `OutputPin` (RP2040, RP2350, or a host mock pin).

4. **RP2040 Support (`libs/rp2040`, CMake `consulate::rp2040`)** — Separated by folder and matching namespace:
   - `AddressMap.hpp` (`rp2040::addr`): Single source of truth for all peripheral MMIO base addresses (APB peripherals, `SIO`, and Cortex-M0+ `PPB`/`NVIC`/`SCB`) plus the centralized `mmio_at<RegBlock, Base>()` binding helper.
   - `PinMap.hpp` (`rp2040::pinmap`): `constexpr` RP2040 Bank 0 (GPIO 0..29) peripheral mux validation tables for UART, I2C, SPI, PWM slice/channel deduction, and ADC channel mapping.
   - `regs/` (`rp2040::regs` & `rp2040::regs::svd`): Hand-written 1:1 silicon register maps (`Adc`, `Clocks`, `IoBank0`, `Nvic` + `Scb`, `PadsBank0`, `Pll`, `Pwm`, `Resets`, `Sio`, `Timer`, `Uart`, `Watchdog`, `Xosc`) plus 31 SVD-generated peripheral headers in `regs/svd/` (generated from `RP2040.svd` via `scripts/internal/svd2mmio`, covering all 36 RP2040 peripheral instances), every single one verified via `sizeof`/`offsetof` `static_assert`s. Non-APB buses — `SIO` (`0xd0000000`), `PPB` (`0xe0000000`), `SSI` (`0x18000000`), and `USB_DEVICE_DPRAM` (`0x50100000`) — use `access::Fifo`/`WO`/`RO` so RP2040 APB atomic aliases can never be misapplied to them.
   - `hal/` (`rp2040::hal`): Hand-written peripheral drivers:
     - `Resets.hpp`: `Resets` (`reset_block<Blocks...>()`, `unreset_block_blocking<Blocks...>()`, `reset_unreset_block_blocking<Blocks...>()`, watchdog select mask).
     - `Clocks.hpp`: `Clocks` (`XOSC`, `constexpr`-validated `PllConfig` for `PLL_SYS`/`PLL_USB`, glitchless clock mux switching, 1 MHz `WATCHDOG_TICK`, full `init_default_125mhz()` bring-up, live register frequency readback, and `FC0` frequency counter).
     - `Gpio.hpp`: `GpioPin<N>` (pulls, hysteresis, drive/slew, signal overrides, per-core & dormant-wake IRQs, `static_assert`-checked against `drivers::OutputPin` and `drivers::InputPin`), `GpioPort` (masked SIO ops, bank voltage, `dispatch_irqs`), and `GpioIrqEvent`.
     - `Multicore.hpp`: `SioFifo` (SIO inter-core mailbox: `try_push`/`try_pop`, blocking variants with wait hooks, bounded `drain`, sticky `WOF`/`ROE` status) and `Multicore` (`reset_core1()` via `PSM.FRCE_OFF.PROC1`, `launch_core1(entry, stack)` running the datasheet 2.8.2 echo-verified `{0, 0, 1, VTOR, SP, entry}` handshake with `std::expected<void, Core1LaunchError>`, core-local FIFO IRQ masking during the handshake, `Core1Stack<N>`). The handshake is generic over a `CoreFifo` concept so host tests script Core 1.
     - `Nvic.hpp` & `SpinLock.hpp`: `Nvic` (IRQ enable/disable, pending flags, 2-bit `IPR` priorities, and RAM vector table installation via `SCB.VTOR` + `dmb`), move-only `ScopedIrqDisable` (RAII `PRIMASK` critical section guard), and `SpinLock<0..31>` + move-only `SpinLockGuard`.
     - `Timer.hpp`: `Timer` (`drivers::DelayTimer`, 64-bit timestamps, wrap-safe busy-wait, 4 hardware alarms, `force_alarm_irq`) and `SteadyClock` (`std::chrono` clock).
     - `TimerAlarm.hpp`: `TimerAlarm<AlarmNum>`, the hardware policy (`async::AlarmHw`) that lets one TIMER alarm drive an `async::TimerQueue`. It clamps distant targets to a 31-bit horizon and forces the interrupt via `INTF` when a target is already behind the counter (the compare only fires on equality of the low 32 bits, so it would otherwise wait ~71 minutes).
     - `Pwm.hpp`: `PwmSlice` and compile-time pin-deducing `PwmOutput<PinNum>` (`drivers::PwmChannel`).
     - `Adc.hpp`: 12-bit SAR `Adc` (analog pin init, single-shot reads, on-chip temp sensor, `constexpr` mV and °C conversions).
     - `Uart.hpp`, `Spi.hpp`, `I2c.hpp`: PL011 `Uart` (RAII `LcrGuard`, flow control, loopback), PL022 `Spi<0..1>` (`drivers::SpiBus`), and DW_apb_i2c `I2c<0..1>` (`drivers::I2cBus`) with `std::expected` + `std::span<std::byte>` I/O.
     - `Dma.hpp` & `Pio.hpp`: Move-only RAII `DmaChannel<0..11>` (auto-aborts on scope exit if busy) and `PioBlock<0..1>` + move-only `PioStateMachine<Idx, 0..3>` (auto-disables on scope exit).
     - `UsbDevice.hpp`: Pure C++23 RP2040 Full-Speed USB Device Controller HAL (`UsbDeviceController` + 4 KB `UsbDpram`) built on SVD `regs::svd::Usb`, handling DPRAM allocation, double-buffered Bulk IN, 12-cycle `BUF_CTRL_AVAIL` synchronization, and RP2040-E2/E15 errata.
     - `Bootrom.hpp` & `Flash.hpp`: RP2040 Mask Bootrom function table lookups (`connect_internal_flash`, `flash_exit_xip`, `flash_range_erase`, `flash_range_program`, `flash_flush_cache`, `reset_usb_boot`) and SRAM-resident `.time_critical.flash` QSPI Flash erase/program driver (plus host-testable `SimulatedFlash`).
     - `Watchdog.hpp` & `Rtc.hpp`: RP2040 Watchdog HAL (RP2040-E1 2× tick scaling, `PSM.WDSEL`, `std::chrono` timeouts, `SCRATCH0..7`, `reboot`/`reboot_to`) and Real-Time Clock HAL (`DateTime`, `std::optional`-based repeating/one-shot `RtcAlarm`, tear-free `RTC_0`-before-`RTC_1` reads).
   - `usb/` (`rp2040::usb`): Standalone upstream TinyUSB (`0.18.0`, hardware-agnostic core + CDC class only) paired with our C++23 RP2040 DCD bridge (`TinyUsbDcd.cpp`), standard CDC-ACM descriptors (`UsbCdcDescriptors.cpp`), and zero-heap RAII `UsbSerial` wrapper (`UsbSerial.hpp`).
   - `boot/` & `runtime/`: Standalone RP2040 `boot2_w25q080.S`, `rp2040.ld`, `rp2040_app.ld` (`0x10008000` app-slot linker script), C++23 `Startup.cpp`, `Freestanding.cpp`, and `UartBootProtocol.hpp` (CRC32 framed UART bootloader protocol + `chainload_app`).
   - `board/Pico.hpp` (`rp2040::board::pico`): Board constants (`kXoscHz`, `kDefaultSysClockHz`, default pin numbers) and typed device aliases (`OnboardLed`, `Uart0TxPin`, `Uart0RxPin`).

5. **Unified RP2040 Demos (`demo/`)** — Single demo tree supporting both `-DDEMO_BACKEND=baremetal` (`*DemoBareMetal.uf2`) and `-DDEMO_BACKEND=pico-sdk` (`*DemoPicoSdk.uf2`), emitted directly to `output/`:
   - `demo/blink` (`Main.cpp`): `OnboardLed` + `Timer` (shared source across both backends).
   - `demo/pwm` (`Main.cpp`): Smooth gamma-corrected LED breathing on GP25 via `PwmOutput<kLedPin>` + `Timer` (shared source).
   - `demo/async_blink` (`Main.cpp`): One zero-heap C++23 coroutine that `co_await`s `TimerQueue::sleep_until(...)`; a sorted sleeper queue drives Hardware Timer Alarm 0 and the executor sleeps in `WFI` between deadlines (shared source).
   - `demo/usb_serial` (`BareMetalMain.cpp` / `PicoSdkMain.cpp`): Interactive USB CDC serial console with LED toggle, onboard ADC temp readout, chip info, and echo.
   - `demo/uart` (`BareMetalMain.cpp` / `PicoSdkMain.cpp`): USB CDC console, `OnboardLed`, and live PL011 `UART0` internal hardware loopback.
   - `demo/irq` (`BareMetalMain.cpp` / `PicoSdkMain.cpp`): GPIO falling-edge interrupt handling via `Nvic` (`SCB.VTOR` + `ISER`), `GpioPort::dispatch_irqs()`, and a lock-free `consulate::sync::RingBuffer<GpioIrqEvent, 16>` ISR-to-main queue.
   - `demo/adc` (`BareMetalMain.cpp` / `PicoSdkMain.cpp`): 12-bit SAR ADC reading the on-chip temperature sensor and `GP26`/`ADC0` over USB CDC.
   - `demo/watchdog` (`BareMetalMain.cpp` / `PicoSdkMain.cpp`): Persistent `SCRATCH0` boot counter, timeout vs software reboot detection, interactive hang/reboot shell.
   - `demo/rtc` (`BareMetalMain.cpp` / `PicoSdkMain.cpp`): Live hardware calendar readout + repeating/custom `RTC_IRQ` alarm via `Nvic` and `consulate::sync::RingBuffer`.
   - `demo/multicore` (`BareMetalMain.cpp` / `PicoSdkMain.cpp`): Core 0 USB CDC console + `SIO_IRQ_PROC0` handler feeding a `RingBuffer`; Core 1 (launched via `hal::Multicore`) blinks the LED, crunches numbers, answers pings over the SIO FIFO, and shares counters with Core 0 through `SpinLock<0>`.
   - `demo/uart_bootloader` (`Main.cpp`, bare-metal only): Dual USB CDC + `UART0` CRC32 bootloader (`0x10000000..0x10007FFF`) that erases, programs, verifies, and chainloads `*App.bin` images at `0x10008000`.

## Hybrid Compile-Time Safety Model

`mmio::Register` combines two C++20/23 mechanisms:

- **`requires` clauses on named access concepts** (`Readable`, `Writable`, `Modifiable`, `WriteOneToClear`) enforce *register capabilities*. Invalid methods are removed from overload resolution, enabling accurate concept/SFINAE introspection and cleaner IDE autocomplete.
- **`static_assert` checks inside method bodies** enforce *argument invariants* (cross-register field mismatches, duplicate or overlapping bitmasks, multi-bit fields passed to `set()`/`toggle()`/`clear_flags()`), yielding clear custom compiler diagnostics.

## Dual Build, Host Testability & Tooling

- **Host build (`build/host/`)**: Runs **212 CTest checks** — GoogleTest suites for `mmio`, `core` (`io::Format`, `sync::RingBuffer`, zero-heap `async` coroutines), `drivers`, and `rp2040` (UART, GPIO/PinMap, Timer, PWM, ADC, NVIC, Resets, Clocks/PLL, all 31 SVD headers, SpinLock, SPI, I2C, DMA, PIO, USB Device Controller, UART Bootloader/Flash, Watchdog, RTC, and Multicore/SioFifo via `SimulatedRp2040AtomicOps` + `SimulatedFlash`), plus 22 CTest negative compilation checks verifying MMIO `requires`/`static_assert` constraints and `consulate::io` `consteval` format validation.
- **Standalone bare-metal build (`build/baremetal/`)**: Cross-compiles `demo/` with `-DDEMO_BACKEND=baremetal` and `arm-none-eabi-g++` (`-std=c++23 -nostdlib -fno-exceptions`, zero `pico-sdk`, upstream TinyUSB `0.18.0` for USB CDC) into `output/{Blink,Pwm,AsyncBlink,UsbSerial,Uart,Irq,Adc,Watchdog,Rtc,Multicore,UartBootloader}DemoBareMetal.uf2` plus UART-bootloadable `output/{Blink,Pwm,AsyncBlink,UsbSerial,Watchdog,Rtc,Multicore}App.bin` via `cmake/backend_baremetal.cmake`, `scripts/internal/pad_boot2`, and `scripts/internal/elf2uf2`.
- **`pico-sdk` comparison build (`build/pico/`)**: Cross-compiles the same `demo/` tree with `-DDEMO_BACKEND=pico-sdk` into `output/{Blink,Pwm,AsyncBlink,UsbSerial,Uart,Irq,Adc,Watchdog,Rtc,Multicore}DemoPicoSdk.uf2` via `cmake/backend_picosdk.cmake`.
- **IDE integration (`.clangd`)**: Routes host files to `build/host`, `demo/*/PicoSdkMain.cpp` to `build/pico`, and all other `demo/*` + `libs/rp2040/{boot,runtime,usb}/*` files to `build/baremetal`.
- **Helper scripts (`scripts/`)**:
  - `scripts/build`: Unified wrapper for host tests (`-t`), standalone bare-metal demos (`-b`), and `pico-sdk` demos (`-f` / `--picosdk`).
  - `scripts/internal/svd2mmio`: CMSIS-SVD → `consulate::mmio` C++23 register map generator.
  - `scripts/internal/pad_boot2` & `scripts/internal/elf2uf2`: Zero-dependency RP2040 boot2 CRC32 padder and ELF32 → UF2 converter (invoked by CMake).
  - `scripts/flash-uf2`: Auto-detects a BOOTSEL `RPI-RP2` drive from WSL2 and flashes a `.uf2` image by copying through Windows PowerShell (no sudo); `--mount` selects the legacy `sudo mount -t drvfs` path.
  - `scripts/flash-uart`: Uploads, CRC32-verifies, and boots `*App.bin` images via the standalone USB/UART bootloader (`UartBootloaderDemoBareMetal`).
  - `scripts/attach-serial`: Forwards the Pico's USB CDC serial device from Windows into WSL2 via `usbipd-win` and optionally launches `tio --no-reconnect`.
