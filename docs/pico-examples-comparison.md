# Consulate vs `pico-examples` Feature Comparison

This document tracks how `consulate`'s standalone bare-metal C++23 RP2040 libraries and demos compare against Raspberry Pi's official `pico-examples` repository.

> **Note:** Every RP2040 silicon peripheral (all 36 instances across 31 groups) already has compile-time verified SVD register bindings under `libs/rp2040/include/rp2040/regs/svd/`. The tables below track **HAL drivers** and **working bare-metal demos**.

---

## 1. Fully Supported (HAL + Working Bare-Metal Demo or Complete HAL)

| `pico-examples` Category | Examples Covered | Consulate Support |
| --- | --- | --- |
| `blink`, `blink_simple`, `picoboard/blinky` | LED blinking | `drivers::Led`, `rp2040::board::pico::OnboardLed`, `demo/blink` |
| `gpio` | `hello_gpio_irq`, `dht_sensor`, `hello_7segment` | `hal::GpioPin`, `hal::GpioPort`, `hal::Nvic`, `consulate::sync::RingBuffer`, `demo/irq` |
| `timer` | `hello_timer`, `timer_lowlevel`, `periodic_sampler` | `hal::Timer` (64-bit timestamps, busy-wait, 4 hardware alarms + IRQs), `hal::SteadyClock` |
| `pwm` | `hello_pwm`, `led_fade` | `hal::PwmSlice`, `hal::PwmOutput<Pin>`, `demo/pwm` |
| `uart` | `hello_uart`, `uart_advanced` | PL011 `hal::Uart` (baud, format, `LcrGuard`, flow control, loopback, IRQs), `demo/uart` |
| `adc` | `hello_adc`, `onboard_temperature`, `adc_console`, `read_vsys` | 12-bit SAR `hal::Adc` + temp sensor + `constexpr` mV/°C conversions, `demo/adc` |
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
| `dma` | Move-only RAII `hal::DmaChannel<0..11>` with basic transfers, DREQ, chaining, auto-abort | DMA IRQ helpers (`INTE0`/`INTS0`), CRC sniffer (`SNIFF_CTRL`/`SNIFF_DATA`), ring-buffer `RING_SIZE` (`channel_irq`, `control_blocks`, `sniff_crc`, `adc/dma_capture`, `spi/spi_dma`) |
| `pio` | `hal::PioBlock<0..1>` program loading + move-only `hal::PioStateMachine<Idx, 0..3>` config, TX/RX FIFO, IRQs | `pioasm` CMake integration + `exec()`, `set_consecutive_pindirs()`, FIFO-join helpers (`ws2812`, `pio_blink`, `uart_rx`, `quadrature_encoder`, `logic_analyser`) |
| `adc` | Single-shot reads, temp sensor, analog pin init | `ADC.FCS` FIFO + DREQ helpers (`dma_capture`, `microphone_adc`) |
| `pwm` | Output PWM slices, wrap/level/clkdiv, `PwmOutput<Pin>` | Input capture / `CSR.DIVMODE` edge-gated counting (`measure_duty_cycle`) |
| `clocks` | Full 125 MHz bring-up, `PLL_SYS`/`PLL_USB`, `CLK_PERI`/`USB`/`ADC`/`RTC`, `FC0` | `CLK_GPOUT0..3` output helpers (`hello_gpout`) and `CLK_SYS_RESUS` handler (`hello_resus`) |
| `flash` | Bootrom `erase`/`program` + `boot2` Quad XIP re-entry | XIP cache perf counters (`cache_perfctr`), `xip_stream`, `ssi_dma`, QSPI Flash RUID (`unique_board_id`) |
| `usb` | Full-Speed USB Device (CDC, HID, MSC, MIDI, Composite) + Full/Low-Speed USB Host (HID + Hub) | Optional CDC/MSC Host class wrappers, Dual PIO-USB (`usb/dual`) |
| `multicore` | Core launch, FIFO mailbox, IRQs, spinlocks | `multicore_lockout` (pause Core 1 for flash writes) and the function-pointer runner queue (`multicore_runner`, `multicore_runner_queue`) |
| `spi` / `i2c` | Master + Slave modes, `I2cSlaveMemEngine`, `Bme280`, `Ina219`, `Mpu6050`, `Ssd1306`, `Max7219`, `Lcd1602` | `spi/spi_dma` (waiting on Phase 2.1 DMA IRQs) and optional extra sensor/display drivers (`lis3dh`, `st7789`) |

---

`low_power` (sleep and pin-woken dormant) is covered by `hal/LowPower.hpp` and `demo/low_power/`, verified on a Pico (current draw not measured).

## 3. Not Yet Supported on RP2040 (Future Roadmap Candidates)

All underlying register maps already exist in `libs/rp2040/include/rp2040/regs/` or `regs/svd/`:

| `pico-examples` Category | Examples | What It Needs in Consulate |
| --- | --- | --- |
| `divider` | `hello_divider` | `SIO` hardware 32-bit signed/unsigned divider wrapper (`DIV_UDIVIDEND`, `DIV_QUOTIENT`, etc.) |
| `interp` | `hello_interp` | `SIO` hardware interpolators (`INTERP0` / `INTERP1` lane config & pop/peek) |
| `system` | `unique_board_id`, `rand`, `hello_double_tap`, `boot_info` | QSPI RUID command, `ROSC.RANDOMBIT` TRNG helper, `VREG_AND_CHIP_RESET.CHIP_RESET` decode |
| `binary_info` | `blink_any`, `hello_anything` | Optional `picotool`-readable Flash metadata section |
| `freertos` | `hello_freertos` | Third-party RTOS port (Consulate uses zero-heap C++23 coroutines instead) |

### Pico W (RP2040 + CYW43439 Wireless)

| `pico-examples` Category | Examples | What It Needs in Consulate |
| --- | --- | --- |
| `status_led`, `blink` (Pico W) | `status_blink`, `pico_w` onboard LED | `board/PicoW.hpp` + CYW43439 PIO gSPI bus (GP23/24/25/29) controlling `WL_GPIO0` |
| `pico_w/wifi` | `wifi_scan`, `tcp_client`, `tcp_server`, `http_client`, `ntp_client`, `access_point`, `freertos` | Upstream `cyw43-driver` (over `hal::Pio` + `hal::Dma`) + `lwip` TCP/IP stack (and optional `mbedtls` for TLS) |
| `bluetooth` | `ble_temp_sensor`, `ble_doorbell`, `ble_pointer`, `ble_wifi_provisioner`, `btstack_examples` | Upstream `cyw43-driver` HCI transport + `btstack` |

---

## 4. Not Applicable to RP2040 (RP2350 / Pico 2 Silicon-Only)

- **RP2350 hardware-only:** `hstx`, `dcp`, `sha`, `otp`, `encrypted`, `bootloaders/encrypted`, `bootloaders/uart` (ROM UART boot + `PICOBIN` partition tables), `flash/partition_info`, `flash/runtime_flash_permissions`, `multicore/multicore_doorbell`, `universal`.
