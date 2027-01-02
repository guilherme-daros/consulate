# Roadmap to Full `pico-examples` Parity (RP2040 & Pico W)

This plan outlines the concrete phases to close every remaining RP2040 and Raspberry Pi Pico W gap tracked in [pico-examples-comparison.md](pico-examples-comparison.md), keeping Consulate's core guarantees intact:

- **Zero `pico-sdk` dependency** in the standalone bare-metal build (`-DDEMO_BACKEND=baremetal`, `-std=c++23 -nostdlib -fno-exceptions -Wall -Wextra -Wpedantic -Werror`).
- **Host testability first**: every new HAL is parameterized on `AtomicOps` (default `rp2040::HwAtomicOps`) and ships with GoogleTest unit tests under `tests/`.
- **Clean C++23 ergonomics**: `std::expected`, `std::span`, `std::optional`, `std::chrono`, move-only RAII guards, CTAD (no empty `<>`), and zero heap allocation in core HALs.
- **Side-by-side comparison**: new demos live under `demo/<name>/` and emit both `*DemoBareMetal.uf2` (+ `*App.rpimg` for the UART/USB bootloader) and `*DemoPicoSdk.uf2` where practical.

---

## Phase 1 — Core RP2040 Silicon Peripherals (Zero External Hardware)

These blocks are entirely on-chip and only require register/HAL code against our existing `regs/svd/*.hpp` maps.

### 1.1 Multicore (`hal/Multicore.hpp`) — ✅ implemented

> **Status:** `SioFifo`, `Multicore::{reset_core1, launch_core1}`, `Core1Stack`, `tests/rp2040/TestMulticore.cpp`, and `demo/multicore/` (bare-metal + pico-sdk) are in. So are `hal::CoreLockout` (`multicore_lockout`) and `hal::CoreRunner` (the runner queue), with `demo/core1_worker/`, which checks itself (verified on a Pico W).
- **Covers:** `multicore/hello_multicore`, `multicore/multicore_fifo_irqs`, `multicore/multicore_runner`, `multicore/multicore_runner_queue`
- **Implementation:**
  - `SioFifo` helpers (`can_push()`, `can_pop()`, `push_blocking()`, `pop_blocking()`, `drain()`, `clear_status()`) on `regs::svd::Sio` (`FIFO_ST`, `FIFO_WR`, `FIFO_RD`).
  - `launch_core1(void (*entry)(), std::span<std::uint32_t> stack)` implementing the RP2040 datasheet §2.8.2 reset & 6-word handshake (`PSM.FRCE_OFF.PROC1` pulse, then echo-verified `[0, 0, 1, VTOR, sp, entry]`).
  - `reset_core1()` via `PSM.FRCE_OFF.PROC1`.
  - Pair with existing `hal::SpinLock` and `consulate::sync::RingBuffer` for lock-free cross-core queues + `SIO_IRQ_PROC0`/`SIO_IRQ_PROC1` handlers.
- **Deliverables:** `libs/rp2040/include/rp2040/hal/Multicore.hpp`, `tests/rp2040/TestMulticore.cpp`, `demo/multicore/` (Core 1 computes/blinks and exchanges messages with Core 0's USB console).

### 1.2 SIO Hardware Divider & Interpolators (`hal/Divider.hpp`, `hal/Interp.hpp`)
- **Covers:** `divider`, `interp/hello_interp`
- **Implementation:**
  - `hal::Divider`: typed wrappers for `SIO.DIV_UDIVIDEND`/`DIV_SDIVIDEND`, 8-cycle wait (or `DIV_CSR.READY` poll), returning `DivResult{quotient, remainder}` plus IRQ-safe save/restore guard.
  - `hal::Interp<0..1>`: lane 0/1 `CTRL` configuration (shift, mask, signed, cross-input, blend, clamp), `ACCUM`/`BASE` writes, and `PEEK`/`POP` reads.
- **Deliverables:** `hal/Divider.hpp`, `hal/Interp.hpp`, host unit tests, `demo/interp/`.
- **Status:** implemented, host-tested and verified on a Pico with `demo/interp`. The
  divider masks interrupts around each use instead of saving and restoring the hardware state.

### 1.3 System Info, Flash RUID, TRNG & Double-Tap BOOTSEL (`hal/System.hpp`, `hal/Flash.hpp`) — implemented, validated on hardware
> **Status:** `hal::System`, `Flash::read_unique_id()`, the double-tap functions and `demo/system/` are in, and verified on a Pico. The UART bootloader checks for a double tap too (flash a current one), verified with the slot app. The marker is in SRAM (`__double_tap_slot`), not `WATCHDOG.SCRATCH` as planned below, which a RUN-pin reset clears, and the reset cause is read with `System::reset_cause()`. The bare-metal USB devices report the unique ID as their serial number (verified on a Pico, bootloader and app). `rp2040/BinaryInfo.hpp` gives every image the binary info that `picotool info -a` shows (checked on the files, not on a board).
- **Covers:** `system/unique_board_id`, `system/rand`, `system/boot_info`, `system/hello_double_tap`, `binary_info`
- **Implementation:**
  - Extend `hal::Flash` with SRAM-resident `read_unique_id()` (QSPI `0x4B` command + 4 dummy bytes → 64-bit Winbond RUID) so USB serial descriptors can even expose each board's true hardware serial number.
  - `hal::System`: `ROSC.RANDOMBIT` entropy sampler (`random_u32()`), `VREG_AND_CHIP_RESET.CHIP_RESET` boot-reason decoding (`had_por()`, `had_run()`, `had_psm_restart()`), and optional double-tap-to-BOOTSEL helper using `WATCHDOG.SCRATCH`.
  - Optional `.binary_info` flash header block so `picotool info` displays app name/version/pins on bare-metal `.uf2`s.
- **Deliverables:** `hal/System.hpp`, `Flash::read_unique_id()`, host unit tests, `demo/system/`.

### 1.4 Low Power & Dormant Wake (`hal/LowPower.hpp`)
- **Status:** implemented (`hal/LowPower.hpp`, `hal/CorePark.hpp`, `demo/low_power/`). Verified on a Pico: sleep (RTC and
  pin wake), pin-woken dormant, clock gating, and parking or resetting core 1. Current draw has not been measured. ROSC
  dormant and wake from an externally clocked RTC are not covered.
- **Covers:** `low_power`
- **Implementation:**
  - `CLOCKS.SLEEP_EN0`/`SLEEP_EN1` clock gating + `SCB.SCR.SLEEPDEEP` helpers.
  - `XOSC.DORMANT` / `ROSC.DORMANT` entry with wake from `RTC_IRQ` or `hal::GpioPin::set_dormant_wake_enabled()` (already implemented in `hal/Gpio.hpp`).
- **Deliverables:** `hal/LowPower.hpp`, host tests, `demo/low_power/` (enter dormant mode, wake on GP14 button press).

---

## Phase 2 — Complete Partial Peripheral HALs

Finish the remaining hardware capabilities on peripherals whose base HALs already exist.

### 2.1 DMA IRQs, CRC Sniffer & Ring Transfers (`hal/Dma.hpp`) — ✅ implemented, verified on a Pico

> **Status:** `DmaChannel` interrupts on both lines, `DmaConfig::{ring_bits, ring_write, sniff}`, `DmaSniffer`, `demo/dma/` (copy, sniffer, ring, control blocks, SPI loopback).

- **Covers:** `dma/channel_irq`, `dma/control_blocks`, `dma/sniff_crc`, `adc/dma_capture`, `spi/spi_dma`
- **Implementation:**
  - Add `set_irq_enabled<IrqIdx>(bool)`, `irq_pending<IrqIdx>()`, `clear_irq<IrqIdx>()` (`INTE0/1`, `INTS0/1`).
  - Add `ring_size` (power-of-two wrap) & `ring_write` fields to `DmaConfig` for scatter/gather control blocks.
  - Add `DmaSniffer` (`SNIFF_CTRL`, `SNIFF_DATA`) supporting CRC32, CRC16-CCITT, and byte-sum modes.
- **Deliverables:** Expanded `hal/Dma.hpp`, unit tests, `demo/dma/` (memory-to-memory + CRC32 sniffer + completion IRQ).

### 2.2 ADC FIFO + Free-Running DMA Capture (`hal/Adc.hpp`) — ✅ implemented, verified on a Pico

> **Status:** `Adc` FIFO, free running, round robin, `adc_divider_for_rate()`, `demo/adc_dma/`.

- **Covers:** `adc/dma_capture`, `adc/microphone_adc`
- **Implementation:**
  - `configure_fifo(FifoConfig{enable, shift_8bit, dreq_enable, thresh, err_bit})`, `fifo_level()`, `fifo_get()`, `fifo_drain()`.
  - `set_clkdiv(float_or_fixed)`, `set_round_robin(mask)`, `run_free_running(bool)` (`CS.START_MANY`), and `fifo_data_addr()` for DMA DREQ (`DmaDreq::Adc`).
- **Deliverables:** Expanded `hal/Adc.hpp`, unit tests, `demo/adc_dma/`.

### 2.3 PIO Ergonomics & `pioasm` CMake Integration (`hal/Pio.hpp`, `cmake/pioasm.cmake`) — ✅ implemented, verified on a Pico

> **Status:** `scripts/pioasm` (standard-library assembler for a subset of the syntax; what it accepts it encodes as the official `pioasm` does), `cmake/pioasm.cmake`, the `PioStateMachine` additions, jump relocation in `load_program`, `demo/pio_blink/` and `demo/ws2812/`. The other `pio/*` examples are not ported.

- **Covers:** `pio/hello_pio`, `pio/pio_blink`, `pio/ws2812`, `pio/uart_tx`, `pio/uart_rx`, `pio/uart_dma`, `pio/quadrature_encoder`, `pio/spi`, `pio/i2c`, `pio/logic_analyser`
- **Implementation:**
  - Add `cmake/pioasm.cmake` (or a small zero-dep Python PIO assembler / `pioasm` finder) to compile `.pio` files into C++23 `constexpr` headers.
  - Extend `PioStateMachine` with `exec(uint16_t instr)`, `set_consecutive_pindirs(pin, count, is_out)`, `set_pins()`, `set_fifo_join(None | TxOnly | RxOnly)`, `tx_fifo_addr()`/`rx_fifo_addr()`, and `dreq_tx()`/`dreq_rx()`.
- **Deliverables:** Expanded `hal/Pio.hpp`, `cmake/pioasm.cmake`, unit tests, `demo/pio_blink/` and `demo/ws2812/`.

### 2.4 PWM Input Capture, Clocks Extras & Flash Cache/Stream (`hal/Pwm.hpp`, `hal/ClockOutput.hpp`, `hal/Clocks.hpp`, `hal/XipCache.hpp`, `hal/FlashDma.hpp`)

> **Status:** `hal::PwmInput`, `hal::ClockOutput` and `hal::XipCache` (counters, flush, invalidate) are in, with `demo/counters`, which checks itself (verified on a Pico W). So are `Clocks::enable_rescue()` (`hello_resus`) with `demo/clock_rescue`, and `hal::FlashStream` (`xip_stream`) and `hal::read_flash_bulk` (`ssi_dma`) with `demo/flash_dma`; both check themselves (verified on a Pico W).

- **Covers:** `pwm/measure_duty_cycle`, `clocks/hello_gpout`, `clocks/hello_resus`, `flash/cache_perfctr`, `flash/xip_stream`, `flash/ssi_dma`
- **Implementation:**
  - `PwmSlice::set_div_mode(FreeRunning | BHigh | BRising | BFalling)` for hardware duty-cycle/frequency measurement on channel B.
  - `hal::ClockOutput<Pin>` and `Clocks::enable_rescue(timeout)`.
  - `XipCache` helper on `regs::svd::XipCtrl` (`counts()`, `reset_counters()`, flush and invalidate), and `FlashStream` / `read_flash_bulk` for the copies by DMA.

### 2.5 I2S Audio over PIO (`hal/I2s.hpp`) — ✅ implemented, self-checks verified on a Pico (not with a codec)

> **Status:** `hal::I2s` (duplex, transmit or receive, 16 or 24 bit, four DMA channels), `hal::I2sMasterClock`, `libs/rp2040/pio/i2s.pio`, `demo/i2s/`.

- **Covers:** no `pico-examples` entry (the I2S driver there lives in `pico-extras`); needed for audio work such as
  [planned-work/guitar-pedal.md](planned-work/guitar-pedal.md).
- **Depends on:** 2.1 (DMA completion IRQs) and 2.3 (PIO helpers and `pioasm`).
- **Implementation:**
  - PIO programs for I2S master transmit, receive and full duplex on a shared BCLK and LRCLK.
  - `hal::I2s`: sample rate (clock divider), 16 or 24 bit stereo frames, pins fixed in the type like the other ports.
  - Continuous streaming through two DMA buffers that swap on the completion IRQ, handing the free one to the caller as
    a `std::span`, with an underrun/overrun count.
  - Optional master clock output for codecs that need MCLK. Codec register setup (over I2C) stays in `libs/drivers/`.
- **Deliverables:** `hal/I2s.hpp`, unit tests, `demo/i2s/` (tone out, then input passed through to output).

---

## Phase 3 — Bus Slave Modes & Portable External Device Drivers (`libs/drivers/`) — ✅ implemented

> **Status:** `Spi::init_slave()`, `I2c::init_slave()`, `hal::I2cSlaveMemEngine` (`boost::sml` addressable EEPROM slave), `demo/i2c_bus_scan/`, `demo/sensors/`, and portable chip-agnostic drivers (`Bme280`, `Ina219`, `Mpu6050`, `Ssd1306`, `Max7219`, `Lcd1602`) with mock-bus unit tests (`tests/drivers/TestSensorsAndDisplays.cpp`, `tests/rp2040/TestBusSlave.cpp`) are in. Optional future additions: `Lis3dh`, `Dht`, `St7789`, and `Ws2812` (paired with Phase 2.3 PIO).

All external chip drivers live in `consulate::drivers`, constrained strictly by `drivers::SpiBus`, `drivers::I2cBus`, `drivers::OutputPin`, and `drivers::DelayTimer` so they are 100% chip-agnostic and host-testable with mock buses.

- **SPI & I2C Slave Modes:**
  - `Spi::init_slave(...)` + slave TX/RX helpers (`spi/spi_master_slave`).
  - `I2c::init_slave(addr, ...)` + `hal::I2cSlaveMemEngine` (`boost::sml` state machine in `hal/I2cSlaveMemEngine.hpp` modeling `Idle` / `Writing` / `Reading` for `i2c/slave_mem_i2c`), plus `demo/i2c_bus_scan/`.
- **Portable Device Drivers (`libs/drivers/include/drivers/`):**
  - Environmental, power & motion sensors: `Bme280` (I2C/SPI, covers `bme280`/`bmp280`), `Ina219`, `Mpu6050` (with `demo/sensors/`).
  - Displays & indicators: `Ssd1306` OLED, `Max7219` LED matrix/7-segment, `Lcd1602` (I2C).

---

## Phase 4 — Full USB Stack (Extra Device Classes + USB Host) — ✅ implemented (USB Host: not validated on hardware yet)

> **Status:** Modular TinyUSB `0.18.0` device libraries (`add_rp2040_usb_device_library`), `HidProtocol` (with `ascii_to_hid` / `hid_keycode_to_ascii`), `MscRamDisk` (FAT12 RAM disk), `MidiProtocol`, `UsbHid`, `UsbMsc`, `UsbMidi`, composite demos (`demo/usb_hid/`, `demo/usb_msc_midi/`), pure C++23 `hal::UsbHostController` (with `boost::sml` root-hub port lifecycle state machine & 15 hardware interrupt/async endpoint slots), `TinyUsbHcd.cpp`, `usb::UsbHost`, `tests/rp2040/TestUsbClasses.cpp`, `tests/rp2040/TestUsbHost.cpp`, and `demo/usb_host_hid/` are in. Optional future additions: CDC/MSC Host class wrappers and dual PIO-USB (`usb/dual`).

Our `hal::UsbDeviceController`, `hal::UsbHostController`, and upstream TinyUSB `0.18.0` foundation cover both Full-Speed USB Device classes and Full/Low-Speed USB Host.

### 4.1 Modular USB Device Classes (`libs/rp2040/usb/`) — ✅ implemented
- **Covers:** `usb/device` (CDC, HID, MSC, MIDI, Composite)
- **Implementation:**
  - `add_rp2040_usb_device_library` in `cmake/backend_baremetal.cmake` selects USB classes (`CDC`, `HID`, `MSC`, `MIDI`, `VENDOR`) cleanly per target (`rp2040_usb_cdc`, `rp2040_usb_cdc_hid`, `rp2040_usb_cdc_msc_midi`).
  - Idiomatic zero-heap C++23 wrappers (`UsbHid`, `UsbMsc`, `UsbMidi`) alongside `UsbSerial`, backed by host-testable protocol helpers (`HidProtocol.hpp`, `MscRamDisk.hpp`, `MidiProtocol.hpp`), demonstrated in `demo/usb_hid/` and `demo/usb_msc_midi/`.

### 4.2 RP2040 USB Host Controller Driver (`hal/UsbHost.hpp`, `TinyUsbHcd.cpp`) — implemented, not validated on hardware
> The driver builds and passes its host tests against simulated registers; it has not been run on a Pico with a real keyboard, mouse or hub. Known limits: a STALL on an interrupt endpoint is not reported (the host controller does not say which slot stalled), and while an interrupt endpoint is polling, an RX timeout / data-sequence error starts a 50 ms deadline for a control transfer instead of failing it at once (the error flags do not say which endpoint they belong to).
- **Covers:** `usb/host` (HID keyboard/mouse + Hub)
- **Implementation:**
  - Pure C++23 `rp2040::hal::UsbHostController` on `regs::svd::Usb` (`MAIN_CTRL.HOST_NDEVICE = 1`, two-step 12-cycle `SIE_CTRL` `StartTrans`/`SendSetup`/`SendData`/`ReceiveData`, `ADDR_ENDP1..15` interrupt/async polling with Low-Speed `PREAMBLE` support, `SOF_EN`, 4 KB `UsbHostDpram`), modeling root-hub port attach/reset/operational/detach lifecycles with `boost::sml`.
  - Bridges TinyUSB's `host/hcd.h` C ABI in `libs/rp2040/usb/TinyUsbHcd.cpp` with `usb::UsbHost` (`libs/rp2040/usb/include/rp2040/usb/UsbHost.hpp`) and `demo/usb_host_hid/` (UART0 console) — zero `pico-sdk`.

---

## Phase 5 — Raspberry Pi Pico W Support (RP2040 + CYW43439 Wireless)

Brings full Wi-Fi and Bluetooth LE support to your **Pico W** board with the same upstream-C-stack + pure-C++23-hardware-bridge pattern that worked so cleanly for TinyUSB!

### 5.1 Multi-Board Abstraction (`board/PicoW.hpp`, `-DCONSULATE_BOARD=pico|pico_w`)
> **Status:** implemented (`board/PicoW.hpp`, `board/Board.hpp`, `scripts/build --board pico_w`) and verified on a Pico W with `demo/blink`. `demo/blink` follows the board; the other bare-metal demos use `board::StatusLed` (`board/StatusLed.hpp`), which on a Pico W is an external LED on GP16, except `demo/dma`, whose SPI loopback needs that pin. The LED pin type is `cyw43::Cyw43GpioPin<0>`.

- **Covers:** `blink` (Pico W), `status_led`
- **Implementation:**
  - Add `libs/rp2040/include/rp2040/board/PicoW.hpp` defining the CYW43439 pins (`Radio`: `kPowerPin = 23`, `kDataPin = 24`, `kCsPin = 25`, `kClockPin = 29`) and `Cyw43LedPin` satisfying `drivers::OutputPin` (drives `WL_GPIO0`).
  - Add `-DCONSULATE_BOARD=pico|pico_w` to `demo/CMakeLists.txt` so `Blink`, `UsbSerial`, etc. work cleanly on Pico W too.

### 5.2 Infineon CYW43439 PIO gSPI Transport & Upstream `cyw43-driver` (`libs/cyw43/`, `libs/rp2040/cyw43/`)
> **Status:** `hal::Gspi` (host-tested) and the `cyw43-driver` 1.1.1 port are in. Milestone 1 is done: `demo/blink` built with `--board pico_w` blinks the LED of a Pico W. Milestone 2 is done too: `demo/wifi_scan` lists the networks nearby on a Pico W (`Cyw43::poll()`, `enable_station()`, `start_scan()`, `wifi/ScanResults.hpp`). Polling only: the chip's interrupt line is not used yet.

- **Covers:** `status_led/status_blink`, `pico_w/wifi/wifi_scan`
- **Implementation:**
  - Implement the 3-wire bidirectional PIO gSPI bus (`hal::Pio` + `hal::Dma` + `hal::Gpio`) and `cyw43_bus_spi_*` / `cyw43_arch` platform hooks in C++23.
  - Fetch upstream `georgerobotics/cyw43-driver` via `FetchContent` (just like TinyUSB `0.18.0`, with optional `-DCYW43_DIR=...` override).
  - **Milestone 1:** Blink the Pico W's CYW43 onboard LED (`WL_GPIO0`) with zero `pico-sdk`.
  - **Milestone 2:** Run a live 2.4 GHz Wi-Fi scan and print nearby SSIDs/RSSIs over `UsbSerial`.

### 5.3 TCP/IP Networking (`lwIP` + Optional `mbedTLS`)
> **Status:** started. `wifi::Station` (a `boost::sml` state machine) joins a WPA2, WPA3 or open network and joins it again when it is lost; `net::Net` runs lwIP 2.2.1 on it, with DHCP and answers to pings (`demo/wifi_station`). Joining, DHCP and answering pings are verified on a Pico W; rejoining only by the host tests, which also run the same lwIP against a simulated router. An access point that a scan shows may still be too far away to join (seen at -71 dBm): it does not hear the Pico W, which `Station` reports as such. `net/Sockets.hpp` has TCP, as a client and as a server, and UDP, and `Net` looks names up; `demo/wifi_station` fetches a web page and the time with them and can set the radio's country, verified on a Pico W. The main loops sleep in `Cyw43::wait()` until the chip's interrupt line rises, or for a millisecond: `WifiBleStation` sleeps 84 % of the time on a Pico W while it advertises. A small page takes 0.1 to 0.5 s with a good signal, and took 6 s with a weak one. The demo also serves a page that switches the LED, verified through the home router. On a phone's hotspot nothing reached the Pico W from outside, neither pings nor the page, not even from the phone, while its own connections worked; the cause is open (`p` in the demo turns the radio's power saving off, to rule that out). `Cyw43::start_access_point()`, `Net::serve()` and `net::DhcpServer` make a network of the board's own (`demo/wifi_ap`). On a Pico W the chip reports that it runs, also after a restart and during a scan; that a phone joins it and gets the page is not verified. A scan tells WPA2 from WPA3 (`wifi/Rsn.hpp`), and a network that takes nothing but WPA3 is joined with that; joining one is not verified, as there was none in reach. `net::TlsSocket` is an encrypted connection by mbedTLS 3.6.8, to a server whose certificate is checked: host-tested against an mbedTLS server, and on a Pico W two public servers were reached with the network over a serial cable, not over Wi-Fi.

- **Covers:** `pico_w/wifi/{tcp_client,tcp_server,http_client,ntp_client,access_point,iperf}`
- **Implementation:**
  - Fetch upstream `lwip` (raw `NO_SYS=1` callback API, zero RTOS required) and bind `cyw43-driver`'s Ethernet frames to an `lwip` `netif`.
  - Drive `cyw43_poll()` + `sys_check_timeouts()` from either the main loop or a `consulate::async::Executor` coroutine woken by the CYW43 GPIO IRQ (`GP24`).
  - Provide thin C++23 `TcpSocket` / `UdpSocket` / `WifiClient` wrappers using `std::span<const std::byte>` and `std::expected`, with `boost::sml` managing Wi-Fi/DHCP/socket connection lifecycles (`Init` → `Scanning` → `Connecting` → `Connected` → `Reconnecting`).
  - Optionally link upstream `mbedtls` for HTTPS / TLS client demos.

### 5.4 Bluetooth LE (`BTstack`)
> **Status:** started. `cyw43::Bluetooth` loads the chip's Bluetooth firmware and carries HCI packets (`cyw43/BtBus.hpp`, host-tested), and `ble::Advertiser` advertises over it: `demo/ble_beacon` is received by a PC on a Pico W, with the temperature in it. `ble::Peripheral` runs the upstream BTstack on it for connections and GATT (`demo/ble_temp_sensor`, host-tested against a simulated controller, and read, subscribed and written from a PC on a Pico W). It polls, without `consulate::async`; what it is doing is a `boost::sml` state machine, as in `ble::Central` and `ble::Advertiser`. Wi-Fi and Bluetooth run in one program (`WifiBleStation`): on a Pico W, scanning went on while a PC used the GATT services; joined to a network, its page was fetched while the PC read, wrote and paired. A peripheral pairs (LE Secure Connections, passkey or none) and protects characteristics: verified from a PC on a Pico W with a passkey. `ble::Central` is the GATT client: scanning, connecting, reading, writing and notifications (`demo/ble_explorer`, host-tested, and on a Pico W against a GATT server on a PC; so is pairing from this side, with the passkey that the PC shows). A program can keep its bonds in flash (`ble::BondStorage`, `boot/SavedRecord.hpp`), so that a device stays paired after a reset: verified on a Pico W against a PC, from both sides. Open: a bonded device's subscriptions are not remembered.
- **Covers:** `bluetooth/{ble_temp_sensor,ble_doorbell,ble_pointer,ble_wifi_provisioner,btstack_examples}`
- **Implementation:**
  - Fetch upstream `bluekitchen/btstack` and wire its HCI transport to `cyw43-driver`'s Bluetooth HCI channel (shared over the same PIO gSPI bus).
  - Run `btstack_run_loop` on top of our `hal::Timer` + `consulate::async::Executor`, model BLE advertising/GATT connection states with `boost::sml`, and build a standalone `demo/ble_temp_sensor/` reading the RP2040 ADC temperature sensor over BLE GATT.

---

## Suggested Execution Order

| Order | Milestone | Why Here |
| :---: | --- | --- |
| **1** | **Phase 1.1–1.3** (`Multicore`, `Divider`/`Interp`, `System` + Flash RUID) | Pure on-chip RP2040 silicon, fast wins, unlocks dual-core + real hardware USB serial numbers |
| **2** | **Phase 2.1–2.3** (`DMA` IRQs/sniffer, `ADC` FIFO, `PIO` helpers + `pioasm`) | Directly unlocks **both** `adc_dma`/`ws2812` AND the PIO+DMA transport needed for Pico W's CYW43 |
| **3** | **Phase 5.1–5.2** (`PicoW` board + `cyw43-driver` LED & Wi-Fi scan) | Unlocks your Pico W hardware early — blink `WL_GPIO0` and scan Wi-Fi with zero `pico-sdk` |
| **4** | **Phase 5.3–5.4** (`lwIP` TCP/IP + `BTstack` BLE on Pico W) | Full Pico W Wi-Fi & BLE parity |
| **5** | **Phase 3 & Phase 4** (External sensor/display drivers, USB HID/MSC/Host) | Broadens reusable `consulate::drivers` and USB capabilities as hardware/needs arise |
