# Consulate vs `pico-examples` Feature Comparison

This document tracks how `consulate`'s standalone bare-metal C++23 RP2040 libraries and demos compare against Raspberry Pi's official `pico-examples` repository.

> **Note:** Every RP2040 silicon peripheral (all 36 instances across 33 headers) already has compile-time verified SVD register bindings under `libs/rp2040/include/rp2040/regs/svd/`. The tables below track **HAL drivers** and **working bare-metal demos**.

---

## 1. Fully Supported (HAL + Working Bare-Metal Demo or Complete HAL)

| `pico-examples` Category | Examples Covered | Consulate Support |
| --- | --- | --- |
| `blink`, `blink_simple`, `picoboard/blinky` | LED blinking | `drivers::Led`, `rp2040::board::pico::OnboardLed`, `demo/blink` |
| `gpio` | `hello_gpio_irq`, `dht_sensor`, `hello_7segment` | `hal::GpioPin`, `hal::GpioPort`, `hal::Nvic`, `consulate::sync::RingBuffer`, `demo/irq` |
| `timer` | `hello_timer`, `timer_lowlevel`, `periodic_sampler` | `hal::Timer` (64-bit timestamps, busy-wait, 4 hardware alarms + IRQs), `hal::SteadyClock` |
| `pwm` | `hello_pwm`, `led_fade`, `measure_duty_cycle` | `hal::PwmSlice`, `hal::PwmOutput<Pin>`, `hal::PwmInput<Pin>`, `demo/pwm`, `demo/counters` (verified on a Pico) |
| `uart` | `hello_uart`, `uart_advanced` | PL011 `hal::Uart` (baud, format, `LcrGuard`, flow control, loopback, IRQs), `demo/uart` |
| `adc` | Single-shot reads, temp sensor, FIFO, free-running capture by DMA with round robin (`demo/adc_dma`) | `microphone_adc` as its own example |
| `watchdog` | `hello_watchdog` | `hal::Watchdog` (RP2040-E1 2× scaling, `PSM.WDSEL`, `std::chrono` timeouts, `SCRATCH0..7`, `reboot`/`reboot_to`), `demo/watchdog` |
| `rtc` | `hello_rtc`, `rtc_alarm`, `rtc_alarm_repeat` | `hal::Rtc` (`DateTime`, `std::optional` repeating/one-shot `RtcAlarm`, tear-free `RTC_0`-first reads, `RTC_IRQ`), `demo/rtc` |
| `hello_world/usb`, `usb/device` | USB CDC-ACM, HID (Keyboard/Mouse/Consumer), MSC (FAT12 RAM disk), MIDI, Composite | Upstream TinyUSB `0.18.0` + pure C++23 `hal::UsbDeviceController`, modular `add_rp2040_usb_device_library`, `usb::{UsbSerial,UsbHid,UsbMsc,UsbMidi}`, `demo/usb_serial`, `demo/usb_hid`, `demo/usb_msc_midi` |
| `usb/host` | USB Host HID (Keyboard/Mouse + Hub) | Pure C++23 `hal::UsbHostController` (`boost::sml` root-hub port SM, EPX + 15 interrupt/async slots, Low-Speed preamble) + `TinyUsbHcd.cpp` + `usb::UsbHost`, `demo/usb_host_hid` (host-tested only, not yet validated on hardware) |
| `multicore` (core launch + FIFO) | `hello_multicore`, `multicore_fifo_irqs` | `hal::Multicore` (`reset_core1`, `launch_core1` handshake, `Core1Stack`) + `hal::SioFifo` (blocking/non-blocking mailbox, status flags, core-local `SIO_IRQ_PROC0/1`), plus `hal::SpinLock`, `demo/multicore` |
| `clocks` | `hello_48MHz`, `detached_clk_peri` | `hal::Clocks` (`XOSC`, `PLL_SYS`/`PLL_USB`, glitchless muxes, `rtc_clock_hz()`, `FC0` frequency counter) |
| `reset` | `hello_reset` | `hal::Resets` (compile-time multi-block reset/unreset, `wdsel`) |
| `flash` (core erase/program) | `program`, `nuke` | `hal::bootrom` ROM table lookups + SRAM-resident `.time_critical.flash` `hal::Flash` (plus `SimulatedFlash`), exercised on silicon by `demo/uart_bootloader` |
| `spi` | `spi_master_slave`, `bme280`, `max7219`, `mpu9250`, `ssd1309` | PL022 Master & Slave `hal::Spi<0..1>` (`drivers::SpiBus`, `init_slave`, `std::expected` + `std::span`) + portable `drivers::{Bme280,Max7219}`, `demo/sensors` |
| `i2c` | `bus_scan`, `slave_mem_i2c`, `bmp280`/`bme280`, `ina219`, `mpu6050`, `ssd1306`, `lcd_1602` | DW_apb_i2c Master & Slave `hal::I2c<0..1>` (`drivers::I2cBus`, `init_slave`, abort decoding) + `boost::sml` `hal::I2cSlaveMemEngine` + portable `drivers::{Bme280,Ina219,Mpu6050,Ssd1306,Lcd1602}`, `demo/i2c_bus_scan`, `demo/sensors` |
| `async_context` | `simple_at_time_worker` | Zero-heap C++23 coroutine `consulate::async::Executor` (waker-driven) + awaitable `Signal` + `WFI`, `demo/async_blink`, `demo/async_console`, `demo/async_multicore` (awaitable USB CDC + GPIO edges) |
| Custom RP2040 Serial Bootloader | Software counterpart to RP2350 `bootloaders/uart` | Dual USB CDC + `UART0` CRC32 bootloader (`0x10000000..0x1000BFFF`) + A/B slot table + `rp2040_app.ld` (`0x10010000`) + `scripts/flash`, `demo/uart_bootloader` |

---

## 2. Partially Supported (Core HAL Exists, Specific Features Missing)

| `pico-examples` Category | What Works Today | What Is Missing |
| --- | --- | --- |
| `dma` | `hal::DmaChannel<0..11>` (DREQ, chaining, both IRQ lines, address rings, auto-abort), `hal::DmaSniffer`, `demo/dma` (`channel_irq`, `control_blocks`, `sniff_crc`) | DMA pacing timers |
| `pio` | `hal::PioBlock` (with jump relocation), `hal::PioStateMachine`, `scripts/pioasm` + `cmake/pioasm.cmake`, I2S (`hal::I2s`), `demo/pio_blink`, `demo/ws2812` | the other examples (`uart_tx`, `uart_rx`, `quadrature_encoder`, `logic_analyser`, `spi`, `i2c`) |
| `adc` | Single-shot reads, temp sensor, FIFO, free-running capture by DMA with round robin (`demo/adc_dma`) | `microphone_adc` as its own example |
| `clocks` | Full 125 MHz bring-up, `PLL_SYS`/`PLL_USB`, `CLK_PERI`/`USB`/`ADC`/`RTC`, `FC0`, `CLK_GPOUT0..3` on pins (`hal::ClockOutput<Pin>`, `demo/counters`), recovery from a stopped `clk_sys` (`Clocks::enable_rescue`, `demo/clock_rescue`) | None |
| `flash` | Bootrom `erase`/`program` + `boot2` Quad XIP re-entry, cache counters, flush and invalidate (`hal::XipCache`, `demo/counters`), DMA copies in the background and at full speed (`hal::FlashStream`, `hal::read_flash_bulk`, `demo/flash_dma`) | None |
| `usb` | Full-Speed USB Device (CDC, HID, MSC, MIDI, Composite) + Full/Low-Speed USB Host (HID + Hub) | Optional CDC/MSC Host class wrappers, Dual PIO-USB (`usb/dual`) |
| `multicore` | Core launch, FIFO mailbox, IRQs, spinlocks, `hal::CoreLockout` (pauses Core 1 for flash writes), `hal::CoreRunner` (the runner queue), `demo/core1_worker` (verified on a Pico W) | None |
| `spi` / `i2c` | Master + Slave modes, `I2cSlaveMemEngine`, `Bme280`, `Ina219`, `Mpu6050`, `Ssd1306`, `Max7219`, `Lcd1602` | Optional extra sensor/display drivers (`lis3dh`, `st7789`) |

---

`low_power` (sleep and pin-woken dormant) is covered by `hal/LowPower.hpp` and `demo/low_power/`, verified on a Pico (current draw not measured).

`system` (`unique_board_id`, `rand`, `hello_double_tap`, `boot_info`) is covered by `hal/System.hpp`, `Flash::read_unique_id()` and `demo/system/`, verified on a Pico, standalone and through the UART bootloader; `boot_info`'s partition tables are RP2350 only.

`binary_info` is covered by `rp2040/BinaryInfo.hpp`: name, version, description and pins, which every demo declares and `picotool info -a` prints. Values that picotool can change in a built image (`bi_ptr_int32`, `bi_ptr_string`) are not.

`divider` and `interp` are covered by `hal/Divider.hpp`, `hal/Interp.hpp` and `demo/interp/`, verified on a Pico.

## 3. Not Yet Supported on RP2040 (Future Roadmap Candidates)

All underlying register maps already exist in `libs/rp2040/include/rp2040/regs/svd/`:

| `pico-examples` Category | Examples | What It Needs in Consulate |
| --- | --- | --- |
| `freertos` | `hello_freertos` | Third-party RTOS port (Consulate uses zero-heap C++23 coroutines instead) |

### Pico W (RP2040 + CYW43439 Wireless)

| `pico-examples` Category | Examples | What It Needs in Consulate |
| --- | --- | --- |
| `status_led`, `blink` (Pico W) | `status_blink`, `pico_w` onboard LED | Implemented (`board/PicoW.hpp`, `hal::Gspi`, `cyw43::Cyw43`, `demo/blink` built with `--board pico_w`), verified on a Pico W |
| `pico_w/wifi` | `wifi_scan`, `tcp_client`, `tcp_server`, `http_client`, `ntp_client`, `access_point`, `freertos` | `wifi_scan` is implemented (`demo/wifi_scan`), verified on a Pico W. Joining a network, DHCP and answering pings are verified on a Pico W (`demo/wifi_station`). So are TCP and UDP clients, a TCP server and name lookups. The others: an access point on `lwip` TCP/IP stack (and optional `mbedtls` for TLS) |
| `bluetooth` | `ble_temp_sensor`, `ble_doorbell`, `ble_pointer`, `ble_wifi_provisioner`, `btstack_examples` | HCI works (`cyw43::Bluetooth`, with a beacon in `demo/ble_beacon`, verified on a Pico W). A peripheral with GATT services (`ble::Peripheral`, BTstack) covers `ble_temp_sensor`'s server, `demo/ble_temp_sensor`, verified on a Pico W. It can require pairing. `ble::Central` is a GATT client (`demo/ble_explorer`), for what its client does. The others: HID, provisioning |

---

## 4. Not Applicable to RP2040 (RP2350 / Pico 2 Silicon-Only)

- **RP2350 hardware-only:** `hstx`, `dcp`, `sha`, `otp`, `encrypted`, `bootloaders/encrypted`, `bootloaders/uart` (ROM UART boot + `PICOBIN` partition tables), `flash/partition_info`, `flash/runtime_flash_permissions`, `multicore/multicore_doorbell`, `universal`.
