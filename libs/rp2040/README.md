# `pico::rp2040`

RP2040 peripheral register maps and drivers built on `pico::mmio`.

## Headers

- `rp2040/IoBank0.hpp` — User Bank 0 IO register map (`0x40014000`, `0x190` bytes) and `GpioFunction` / `SignalOverride` enums.
- `rp2040/PadsBank0.hpp` — User Bank 0 pad control register map (`0x4001c000`, `0x7c` bytes) with drive strength, pull, and slew enums.
- `rp2040/Sio.hpp` — Single-Cycle I/O (`0xd0000000`) GPIO registers with write-only atomic SET/CLR/XOR helpers.
- `rp2040/Gpio.hpp` — Compile-time checked `GpioPin<PinNum>` driver (function muxing, pulls, drive strength, glitch-free SIO output/input).
- `rp2040/Led.hpp` — Polarity-aware `Led<PinNum, Polarity>` driver + `PicoOnboardLed` (`GP25`) alias.
- `rp2040/Uart.hpp` — Byte-exact PL011 `UartHw` register map matching `pico-sdk`'s `uart_hw_t` (`0x4c` bytes), plus `rp2040::uart<0>()` / `rp2040::uart<1>()` MMIO accessors.
- `rp2040/UartDriver.hpp` — High-level `UartDriver` mirroring `pico-sdk`'s `hardware_uart` (`init`, `set_baudrate`, `set_format`, `set_hw_flow`, `set_irqs_enabled`, `clear_irqs`, blocking TX/RX) with an RAII `LcrGuard`.

## Example

See [examples/UartDriverApp/Main.cpp](examples/UartDriverApp/Main.cpp).
