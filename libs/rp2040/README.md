# `pico::rp2040`

RP2040 silicon register maps, peripheral HAL drivers, and Raspberry Pi Pico board definitions built on `pico::mmio` and `pico::drivers`.

## Layout

- `rp2040/AddressMap.hpp` (`rp2040::addr`) — Peripheral MMIO base addresses and `mmio_at<RegBlock, Base>()`.
- `rp2040/regs/` (`rp2040::regs`) — Pure 1:1 silicon register maps (`IoBank0`, `PadsBank0`, `Sio`, `Timer`, `Uart`) verified with `sizeof`/`offsetof` assertions.
- `rp2040/hal/` (`rp2040::hal`) — Hand-written peripheral drivers (`GpioPin`, `Timer` + `SteadyClock`, `Uart`).
- `rp2040/board/Pico.hpp` (`rp2040::board::pico`) — Board constants (`kXoscHz`, default pin assignments) and typed device aliases (`OnboardLed`, `Uart0TxPin`, `Uart0RxPin`).

## Example

See [examples/UartDriverApp/Main.cpp](examples/UartDriverApp/Main.cpp).
