# `pico::rp2040`

RP2040 peripheral register maps and drivers built on `pico::mmio`.

## Headers

- `rp2040/Uart.hpp` — Byte-exact PL011 `UartHw` register map matching `pico-sdk`'s `uart_hw_t` (`0x4c` bytes), plus `uart0()` / `uart1()` MMIO accessors.
- `rp2040/UartDriver.hpp` — High-level `UartDriver` mirroring `pico-sdk`'s `hardware_uart` (`init`, `set_baudrate`, `set_format`, `set_hw_flow`, `set_irqs_enabled`, `clear_irqs`, blocking TX/RX) with an RAII `LcrGuard`.

## Example

See [examples/UartDriverApp/Main.cpp](examples/UartDriverApp/Main.cpp).
