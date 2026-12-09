# `pico::rp2040`

RP2040 silicon register maps, peripheral HAL drivers, and Raspberry Pi Pico board definitions built on `pico::mmio` and `pico::drivers`.

## Layout

- `rp2040/AddressMap.hpp` (`rp2040::addr`) — Peripheral MMIO base addresses and `mmio_at<RegBlock, Base>()`.
- `rp2040/PinMap.hpp` (`rp2040::pinmap`) — `constexpr` RP2040 GPIO 0..29 peripheral mux validation (UART, I2C, SPI, PWM, ADC).
- `rp2040/regs/` (`rp2040::regs`) — Pure 1:1 silicon register maps (`Adc`, `Clocks`, `IoBank0`, `Nvic`, `PadsBank0`, `Pll`, `Pwm`, `Resets`, `Sio`, `Timer`, `Uart`, `Watchdog`, `Xosc`) verified with `sizeof`/`offsetof` assertions.
- `rp2040/hal/` (`rp2040::hal`) — Hand-written peripheral drivers (`Adc`, `Clocks`, `GpioPin` + `GpioPort` + GPIO IRQs, `Nvic` + `ScopedIrqDisable`, `PwmSlice` + `PwmOutput`, `Resets`, `Timer` + `SteadyClock`, `Uart`).
- `rp2040/board/Pico.hpp` (`rp2040::board::pico`) — Board constants (`kXoscHz`, default pin assignments) and typed device aliases (`OnboardLed`, `Uart0TxPin`, `Uart0RxPin`).

## Example

See [examples/UartDriverApp/Main.cpp](examples/UartDriverApp/Main.cpp).
