# `consulate::rp2040`

RP2040 silicon register maps, peripheral HAL drivers, and Raspberry Pi Pico board definitions built on `consulate::mmio` and `consulate::drivers`.

## Layout

- `rp2040/AtomicOps.hpp` (`rp2040`) — `HwAtomicOps`, the `mmio` ops of the real chip: the `+0x1000`/`+0x2000`/`+0x3000` atomic aliases, the 32-bit bus limit, and the trap for a value too wide for its bitfield (`udf` with the register address, field, operation and value in `r0..r3`; `rp2040::boot::bad_value()` reads them back from a fault report; an image without a fault handler, `FAULT_REPORT`, just hangs). Host tests use `mmio::MemoryOps` instead.
- `consulate/port/Cpu.hpp` (`consulate::port`) — the CPU port `consulate::async` asks for: `PRIMASK` masking and `bkpt`. It has this path because that is where core looks for it.
- `rp2040/AddressMap.hpp` (`rp2040::addr`) — `mmio_at<RegBlock, Base>()`, which binds a register struct to its address.
- `rp2040/PinMap.hpp` (`rp2040::pinmap`) — `constexpr` RP2040 GPIO 0..29 peripheral mux validation (UART, I2C, SPI, PWM, ADC).
- `rp2040/regs/svd/` (`rp2040::regs::svd`) — The only register maps: generated from `RP2040.svd` by `scripts/internal/svd2mmio`, covering all 36 RP2040 blocks. Do not edit them; change `scripts/internal/svd2mmio_overrides.toml` (register arrays, enum types, helpers, SVD corrections) and regenerate.
- `rp2040/regs/types/` (`rp2040::regs`) — Hand-written enums, constants and helper mixins that say what register values mean. No layouts.
- `rp2040/hal/` (`rp2040::hal`) — Peripheral drivers (`Adc`, `Bootrom`, `Clocks`, `DmaChannel`, `Flash`, `GpioPin` + `GpioPort`, `I2c`, `Multicore` + `SioFifo`, `Nvic` + `ScopedIrqDisable`, `PioBlock` + `PioStateMachine`, `PwmSlice` + `PwmOutput`, `Resets`, `Rtc`, `Spi`, `SpinLock` + `SpinLockGuard`, `Timer` + `SteadyClock`, `Uart`, `UsbDeviceController`, `Watchdog`).
- HAL setters (`GpioPin`, `Nvic`, `PwmSlice`/`PwmOutput`, `Adc`, `Watchdog`) return `*this`, so setup chains: `button.init_input(Pull::Up).set_hysteresis(true).set_irq_enabled(IrqEvent::EdgeFall, true);`. `Nvic::attach<Irq>(handler)` installs the handler and then unmasks the line, and chains too.
- `rp2040/hal/FifoDoorbell.hpp` — `SioDoorbell`: wake a `consulate::async` task on the other core through the SIO mailbox FIFO (one executor per core, distinct `PoolId`s).
- `rp2040/usb/AsyncUsbSerial.hpp` + `AsyncUsbSerial.cpp` — `usb_stream()` (`consulate::async::ByteStream` over CDC), `usb_service_task<Task>()`, and the TinyUSB callbacks that feed them (`tud_event_hook_cb`, `tud_cdc_rx_cb`, `tud_cdc_tx_complete_cb`, `tud_cdc_line_state_cb`, `tud_umount_cb`, `tud_suspend_cb`); linked only into firmware that references `usb_stream()`. `rp2040/hal/GpioEvents.hpp` — per-pin awaitable GPIO events from the shared `IO_IRQ_BANK0` interrupt.
- `rp2040/usb/` (`rp2040::usb`) — Upstream TinyUSB (`0.18.0`) C++23 RP2040 DCD bridge (`TinyUsbDcd.cpp`), CDC-ACM descriptors (`UsbCdcDescriptors.cpp`), and zero-heap RAII `UsbSerial` wrapper.
- `rp2040/boot/` & `rp2040/runtime/` — Standalone bare-metal `boot2_w25q080.S`, `rp2040.ld`, `rp2040_app.ld` (app slot A at 0x10010000 by default; slot B via `--defsym=__slot_origin`/`__slot_length`), C++23 `Startup.cpp`, `Freestanding.cpp`, `UartBootProtocol.hpp` (zero `pico-sdk`), and the opt-in HardFault reporter (`FaultHandler.cpp` + `FaultReport.hpp`, enabled per image with `FAULT_REPORT`; see docs/shell.md).
- `rp2040/hal/PinPlan.hpp` — `static_assert(pins_are_exclusive<Ports...>())` fails the build when two listed ports (or `GpioPin`s) use one GPIO.
- `rp2040/board/Pico.hpp` (`rp2040::board::pico`) — Board constants (`kXoscHz`, default pin assignments) and typed device aliases (`OnboardLed`, `Uart0`/`Uart1`, `I2c0`/`I2c1`, `Spi0`/`Spi1`, `Spi0Slave`/`Spi1Slave`: hal `NativeUart`/`NativeI2c`/`NativeSpi` with the board's pins fixed in the type; hal keeps the chip's pin rules, the board picks the pins, and `tests/support/SimulatedBoard.hpp` is its host-test twin).
