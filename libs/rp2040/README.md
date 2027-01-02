# `consulate::rp2040`

RP2040 silicon register maps, peripheral HAL drivers, and Raspberry Pi Pico board definitions built on `consulate::mmio` and `consulate::drivers`.

## Layout

- `rp2040/AtomicOps.hpp` (`rp2040`) — `HwAtomicOps`, the `mmio` ops of the real chip: the `+0x1000`/`+0x2000`/`+0x3000` atomic aliases, the 32-bit bus limit, and the trap for a value too wide for its bitfield (`udf` with the register address, field, operation and value in `r0..r3`; `rp2040::boot::bad_value()` reads them back from a fault report; an image without a fault handler, `FAULT_REPORT`, just hangs). Host tests use `mmio::MemoryOps` instead.
- `consulate/port/Cpu.hpp` (`consulate::port`) — the CPU port `consulate::async` asks for: `PRIMASK` masking and `bkpt`. It has this path because that is where core looks for it.
- `rp2040/AddressMap.hpp` (`rp2040::addr`) — `mmio_at<RegBlock, Base>()`, which binds a register struct to its address.
- `rp2040/PinMap.hpp` (`rp2040::pinmap`) — `constexpr` RP2040 GPIO 0..29 peripheral mux validation (UART, I2C, SPI, PWM, ADC).
- `rp2040/BinaryInfo.hpp` (`rp2040::binary_info`) — what `picotool info -a` shows about an image: description, features and pins, declared next to `main()` and taken from the port types. The build adds the name and version. picotool only reads images that start at the beginning of flash; for a slot app use `scripts/rpimg inspect` (given one of its `.bin` files, picotool stops with "failed to read memory").
- `rp2040/regs/svd/` (`rp2040::regs::svd`) — The only register maps: generated from `RP2040.svd` by `scripts/internal/svd2mmio`, covering all 36 RP2040 blocks. Do not edit them; change `scripts/internal/svd2mmio_overrides.toml` (register arrays, enum types, helpers, SVD corrections) and regenerate.
- `rp2040/regs/types/` (`rp2040::regs`) — Hand-written enums, constants and helper mixins that say what register values mean. No layouts.
- `rp2040/hal/` (`rp2040::hal`) — Peripheral drivers (`Adc`, `Bootrom`, `ClockOutput`, `Clocks`, `DmaChannel`, `Flash`, `GpioPin` + `GpioPort`, `Gspi`, `I2c`, `Multicore` + `SioFifo`, `Nvic` + `ScopedIrqDisable`, `PioBlock` + `PioStateMachine`, `PwmSlice` + `PwmOutput` + `PwmInput`, `Resets`, `Rtc`, `Spi`, `SpinLock` + `SpinLockGuard`, `Timer` + `SteadyClock`, `Uart`, `UsbDeviceController`, `Watchdog`, `XipCache`).
- HAL setters (`GpioPin`, `Nvic`, `PwmSlice`/`PwmOutput`, `Adc`, `Watchdog`) return `*this`, so setup chains: `button.init_input(Pull::Up).set_hysteresis(true).set_irq_enabled(IrqEvent::EdgeFall, true);`. `Nvic::attach<Irq>(handler)` installs the handler and then unmasks the line, and chains too.
- `rp2040/hal/FifoDoorbell.hpp` — `SioDoorbell`: wake a `consulate::async` task on the other core through the SIO mailbox FIFO (one executor per core, distinct `PoolId`s).
- `rp2040/hal/CoreLockout.hpp` — holds the other core still, in RAM, while this one has the flash off (pico-sdk's `multicore_lockout`). `rp2040/hal/CoreRunner.hpp` — a queue of functions for the other core to run, with their results. `demo/core1_worker` checks both.
- `rp2040/usb/AsyncUsbSerial.hpp` + `AsyncUsbSerial.cpp` — `usb_stream()` (`consulate::async::ByteStream` over CDC), `usb_service_task<Task>()`, and the TinyUSB callbacks that feed them (`tud_event_hook_cb`, `tud_cdc_rx_cb`, `tud_cdc_tx_complete_cb`, `tud_cdc_line_state_cb`, `tud_umount_cb`, `tud_suspend_cb`); linked only into firmware that references `usb_stream()`. `rp2040/hal/GpioEvents.hpp` — per-pin awaitable GPIO events from the shared `IO_IRQ_BANK0` interrupt.
- `rp2040/usb/` (`rp2040::usb`) — Upstream TinyUSB (`0.18.0`) C++23 RP2040 DCD bridge (`TinyUsbDcd.cpp`), CDC-ACM descriptors (`UsbCdcDescriptors.cpp`), and zero-heap RAII `UsbSerial` wrapper.
- `rp2040/boot/` & `rp2040/runtime/` — Standalone bare-metal `boot2_w25q080.S`, `rp2040.ld`, `rp2040_app.ld` (app slot A at 0x10010000 by default; slot B via `--defsym=__slot_origin`/`__slot_length`), C++23 `Startup.cpp`, `Freestanding.cpp`, `UartBootProtocol.hpp` (zero `pico-sdk`), and the opt-in HardFault reporter (`FaultHandler.cpp` + `FaultReport.hpp`, enabled per image with `FAULT_REPORT`; see docs/shell.md).
- `rp2040/hal/PinClaims.hpp` — a `GpioPin`, and so every port built on it, owns its GPIO while it lives. A second owner stops the CPU and is named in the fault report; `hal::kUnowned` makes a pin that uses a GPIO without owning it, for interrupt handlers and the other core. `claimed_pins()` is the current set.
- `rp2040/hal/PinPlan.hpp` — `static_assert(pins_are_exclusive<Ports...>())` fails the build when two listed ports (or `GpioPin`s) use one GPIO.
- `rp2040/board/Pico.hpp` (`rp2040::board::pico`) — Board constants (`kXoscHz`, default pin assignments) and typed device aliases (`OnboardLed`, `Uart0`/`Uart1`, `I2c0`/`I2c1`, `Spi0`/`Spi1`, `Spi0Slave`/`Spi1Slave`: hal `NativeUart`/`NativeI2c`/`NativeSpi` with the board's pins fixed in the type; hal keeps the chip's pin rules, the board picks the pins, and `tests/support/SimulatedBoard.hpp` is its host-test twin).
- `rp2040/board/PicoW.hpp` (`rp2040::board::pico_w`) — the same ports on the same header pins; `OnboardLed` is on the wireless chip, and `Radio` has that chip's pins and what its bus takes of the RP2040 (a PIO state machine, two DMA channels, a TIMER alarm). `rp2040/board/Board.hpp` makes the board of the build (`-DCONSULATE_BOARD=pico|pico_w`, `scripts/build --board`) available as `rp2040::board::current`. Of the demos only `blink` uses it, and `wifi_scan`, `wifi_station` (also built as `WifiBleStation`, with Bluetooth), `ble_beacon` and `ble_temp_sensor` are for the Pico W alone: the others run on a Pico W too, but with `board::pico`, so without a light.
- `rp2040/board/StatusLed.hpp` (`rp2040::board::StatusLed`) — an LED on a pin of the RP2040 on either board: GP25 on a Pico, an external one on GP16 on a Pico W.
- `rp2040/hal/Gspi.hpp` — `Gspi`: the half-duplex three-wire SPI of the CYW43439, on one PIO state machine and two DMA channels.
- `rp2040/hal/PinWait.hpp` — `wait_for_high()`: sleeps until a pin is high, an interrupt comes or a time is over, without an interrupt handler.
- `cyw43/Cyw43Port.cpp` — the RP2040's side of [`consulate::cyw43`](../cyw43/README.md): its bus on `hal::Gspi`, its power pin, the wait for its interrupt line, clock and MAC address. Compiled with the upstream `cyw43-driver` (`1.1.1`, the version of pico-sdk 2.3.1) as `rp2040_cyw43`, or with its Bluetooth side as `rp2040_cyw43_bt`: a program links one of the two. Only for `pico_w`. The firmware takes about 230 KB of flash, and Bluetooth's another 14 KB (`demo/wifi_scan`, `demo/wifi_station`, `demo/ble_beacon`).
- `rp2040_ble` — [`consulate::ble`](../ble/README.md) with the upstream BTstack (the commit of pico-sdk 2.3.1), only for `pico_w`. It adds some 43 KB of flash and 4 KB of RAM to the Bluetooth library. A pairing attempt holds up `poll()` while the elliptic curve is computed (not measured). `demo/ble_temp_sensor` is a peripheral, `demo/ble_explorer` a central.
- `net/NetPort.cpp` — what lwIP wants from the chip, a clock and random numbers. Compiled with [`consulate::net`](../net/README.md) and the upstream lwIP (`2.2.1`) as `rp2040_net`, only for `pico_w`; it adds some 30 KB of flash. It does not bring the radio's library: `NETWORK` in `demo/CMakeLists.txt` adds the one that the program needs. A program that has Bluetooth too must not call `Cyw43::stop()`, which takes Bluetooth down.
- `net/TlsPort.cpp` — the random numbers of mbedTLS, from the ring oscillator. Compiled with `net::TlsSocket` as `rp2040_tls` (`TLS` in `demo/CMakeLists.txt`): see [`consulate::net`](../net/README.md#encrypted-connections).

## Encrypted connections on the RP2040

The times are at 125 MHz, over Wi-Fi:

| Server | Its certificates | Calculating | Longest `update()` | Memory used, of 48 KB |
| --- | --- | ---: | ---: | ---: |
| `letsencrypt.org` | P-256, and three with P-384 | 4.8 s | 0.48 s | 30 KB |
| `www.howsmyssl.com` | RSA 2048 and 4096 | 1.7 s | 1.7 s | 36 KB |

The 0.48 s are the key exchange, which mbedTLS 4.1 does in one go; the other calls took 0.14 s at most. The smaller P-256 code that comes with mbedTLS (`MBEDTLS_PSA_P256M_DRIVER_ENABLED`) is no help: with it the second server took 2.6 s, and the first one failed each time, probably because it does not go together with `MBEDTLS_ECP_RESTARTABLE`.

The RP2040 has no certified source of random numbers. `TlsPort.cpp` reads the ring oscillator, four times as often as needed, and mbedTLS hashes that. What was measured, on one board at room temperature:

- Of 262,144 bits in a row, 49.5 % were ones. That is too few for perfect randomness, by far more than chance explains, but costs little: 1.5 % of the randomness, counted strictly. There was no correlation between bits up to 32 apart.
- After each of eight resets through the debug probe, the first 4,096 bits were different: any two of the eight samples differed in 48 to 51 % of their bits. The samples had 47.4 to 50.4 % ones.

Not measured: switching the power off and on, other temperatures and voltages, and other boards. The program notices an oscillator that is stuck, but not one that has become predictable. So do not protect anything valuable with it.

## Licences of cyw43-driver and BTstack

`cyw43-driver` and the firmware it carries are not under this repository's licence. Its `LICENSE.RP` allows use with Raspberry Pi's own chips, such as the RP2040; otherwise it is for non-commercial use only. The build downloads it for `pico_w` (or takes `-DCYW43_DIR`), and nothing of it is in this repository. A program that links `rp2040_cyw43` or `rp2040_cyw43_bt` contains it, so ship its licence text along. lwIP, in programs that link `rp2040_net`, is under a BSD licence, whose text has to go along too. So has that of mbedTLS (Apache 2.0 or GPL 2.0 or later, as you choose), in programs that link `rp2040_tls`.

BTstack, in programs that link `rp2040_ble`, has its own licence: its `LICENSE` allows personal, non-commercial use only, and Raspberry Pi grants use with the Pico W in its products (`src/rp2_common/pico_btstack/LICENSE.RP` in pico-sdk). The build downloads it for `pico_w` (or takes `-DBTSTACK_DIR`), and nothing of it is in this repository. Its `LICENSE` also asks for its notice to go along with a program that contains it. The elliptic curve of pairing is its copy of micro-ecc, under the BSD 2-clause licence (`3rd-party/micro-ecc/LICENSE.txt`), whose notice goes along too.
