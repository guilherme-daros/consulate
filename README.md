# Consulate (`consulate::*`)

A freestanding, zero-overhead C++23 bare-metal embedded framework — typed MMIO registers, SVD-generated peripheral maps, C++23 HAL drivers, portable sensor/display drivers, zero-heap coroutines, standalone USB Device (CDC/HID/MSC/MIDI) & USB Host (HID/Hub, host-tested, not yet validated on hardware), and a signed A/B USB/UART bootloader for RP2040.

**Requirements**: C++23 compiler (**GCC >= 14** or **Clang >= 19**), CMake >= 3.28, Ninja.

## Libraries

| Library | CMake Target | Description |
| --- | --- | --- |
| `mmio` | `consulate::mmio` | Access policies & concepts (`RO`, `WO`, `RW`, `Fifo`, `W1C`, `RW1C`), `RegisterOps` concept and the plain-memory `MemoryOps`, `Field` / `EnumField` / `FlagField`, CRTP `Register` |
| `core` | `consulate::core` | Freestanding `consulate::io` (`consteval` `print`/`println`/`Format`), `consulate::sync` (lock-free SPSC `RingBuffer`), and `consulate::async` (zero-heap C++23 coroutines) |
| `drivers` | `consulate::drivers` | Chip-agnostic HAL concepts (`OutputPin`, `InputPin`, `DelayTimer`, `PwmChannel`, `SpiBus`, `I2cBus`) and portable device drivers (`Led`, `Bme280`, `Ina219`, `Mpu6050`, `Ssd1306`, `Max7219`, `Lcd1602`) |
| `wifi` | `consulate::wifi` | Joining a Wi-Fi network and staying on it (`Station`), and scan results, with any radio |
| `net` | `consulate::net` | IPv4, DHCP, name lookups and TCP/UDP sockets on any network interface, by upstream lwIP |
| `ble` | `consulate::ble` | Bluetooth LE beacon, peripheral and central with pairing on any HCI controller, by upstream BTstack |
| `cyw43` | `consulate::cyw43` | The CYW43439 (the radio of the Pico W) for those three, by upstream `cyw43-driver` |
| `rp2040` | `consulate::rp2040` | RP2040 `HwAtomicOps` (atomic register aliases), CPU port for `consulate::async`, `AddressMap`, `PinMap`, SVD-generated silicon register maps (`regs/svd/`), peripheral HAL (`hal/`), standalone boot/USB runtime, and Pico board bindings (`board/Pico.hpp`) |
| Everything | `consulate::all` | Umbrella interface target linking all libraries |

## Project Layout

```text
consulate/
├── CMakeLists.txt
├── .clang-format
├── .clangd
├── cmake/
│   ├── toolchains/rp2040.cmake
│   ├── backend_baremetal.cmake
│   ├── backend_picosdk.cmake
│   └── pioasm.cmake
├── docs/
│   ├── architecture.md
│   ├── app-size.md            # how much of a slot the applications take, the wireless ones above all
│   ├── compile-times.md      # what the typed registers and <chrono> cost to compile
│   ├── shell.md
│   ├── parity-roadmap.md
│   ├── planned-work/          # README.md (index), usb-descriptor-cleanup.md, pin-ownership.md
│   ├── usb-ids.md
│   └── pico-examples-comparison.md
├── demo/                      # Unified RP2040 demos (both baremetal & pico-sdk backends)
│   ├── CMakeLists.txt
│   ├── {blink,pwm,async_blink}/Main.cpp
│   ├── {usb_serial,uart,irq,adc,watchdog,rtc,multicore,i2c_bus_scan}/{BareMetalMain.cpp,PicoSdkMain.cpp}
│   ├── {async_console,async_multicore,sensors,low_power,interp,counters,system,usb_hid,usb_msc_midi,usb_host_hid}/Main.cpp
│   ├── {clock_rescue,core1_worker,flash_dma}/Main.cpp  # self-checking, on UART0 (core1_worker: functions for core 1, and holding it while the flash is off)
│   ├── {dma,adc_dma,pio_blink,ws2812,i2s}/Main.cpp  # self-checking; wiring is described at the top of each
│   ├── wifi_scan/Main.cpp     # Pico W only
│   ├── wifi_station/Main.cpp  # Pico W only
│   ├── wifi_ap/Main.cpp       # Pico W only
│   ├── ota/Main.cpp           # takes a signed update over USB (docs/slot-table.md)
│   ├── ota_wifi/Main.cpp      # the same over Wi-Fi; Pico W only
│   ├── ble_beacon/Main.cpp    # Pico W only
│   ├── ble_temp_sensor/Main.cpp  # Pico W only
│   ├── shell/Main.cpp         # U-Boot-style serial shell over UART0 (see docs/shell.md)
│   └── uart_bootloader/Main.cpp  # Standalone RP2040 USB+UART Bootloader (0x10000000..0x1000BFFF)
├── scripts/
│   ├── build                  # build + test + clean
│   ├── flash                  # firmware to a board: .uf2 (BOOTSEL), .bin / .rpimg (bootloader or OTA app), --host (Wi-Fi), --swd (debug probe)
│   ├── slot                   # the slot table: status, confirm, rollback, activate, ping, bootsel
│   ├── monitor                # serial monitor on a board's port
│   ├── reset                  # restart the board through a debug probe (SWD)
│   ├── debug                  # gdb on the running board through a debug probe
│   ├── hwtest                 # checks on a real board through a debug probe (overwrites both app slots)
│   ├── radiotest              # Bluetooth and Wi-Fi of a Pico W against this PC (overwrites both app slots)
│   ├── attach-serial          # WSL2: list / attach / detach the Pico with usbipd-win
│   ├── rpimg                  # .rpimg images and keys: inspect, build, keygen
│   ├── compile-bench          # what the typed registers cost to compile (docs/compile-times.md)
│   ├── pioasm                 # .pio file -> C++ header (cmake/pioasm.cmake runs it)
│   └── internal/              # libraries (ui, bootproto, slots, wsl_usb, ...) and toolchain & codegen helpers
├── libs/
│   ├── mmio/include/mmio/     # Access.hpp, Field.hpp, Ops.hpp, Register.hpp
│   ├── core/include/consulate/ # io/{Format,Commands}.hpp, shell/*.hpp, sync/RingBuffer.hpp, async/Async.hpp
│   ├── drivers/include/drivers/ # Concepts, Led, Bme280, Ina219, Mpu6050, Ssd1306, Max7219, Lcd1602
│   ├── wifi/include/wifi/     # Station, ScanResults, Radio.hpp (what a radio has to offer)
│   ├── net/                   # Net, Sockets, on upstream lwIP and a net::Link
│   ├── ble/                   # Advertiser, Peripheral, Central, on upstream BTstack and a ble::Controller
│   ├── cyw43/                 # The CYW43439 radio for those three, on upstream cyw43-driver
│   └── rp2040/
│       ├── include/consulate/port/ # Cpu.hpp: interrupt masking and halt for consulate::async
│       ├── include/rp2040/
│       │   ├── AddressMap.hpp, AtomicOps.hpp, BinaryInfo.hpp, PinMap.hpp
│       │   ├── regs/          # svd/: generated register maps; types/: what their values mean
│       │   ├── hal/           # Adc, Bootrom, ClockOutput, Clocks, Dma, Flash, Gpio, Gspi, CorePark, Divider, Interp, I2s, I2c, I2cSlaveMemEngine, LowPower, Multicore, NativeI2c, NativeSpi, NativeUart, Nvic, PinClaims, PinPlan, Pio, PioProgram, Pwm, Resets, Rtc, Spi, SpinLock, System, Timer, Uart, UsbDevice, UsbHost, Watchdog, XipCache
│       │   ├── usb/           # Host-testable HidProtocol, MscRamDisk, MidiProtocol
│       │   ├── boot/          # UartBootProtocol, SlotTable, OtaUpdate, Ed25519, Signing
│       │   └── board/         # Pico.hpp, PicoW.hpp, Board.hpp (the one the build is for)
│       ├── boot/, runtime/    # boot2_w25q080.S, rp2040.ld, rp2040_app.ld, Startup.cpp, ProgramInfo.cpp, Freestanding.cpp
│       ├── cyw43/, net/       # The chip's side of libs/cyw43 (bus, pins) and libs/net (clock, random numbers)
│       └── usb/               # Upstream TinyUSB C++23 DCD & HCD, CDC/HID/MSC/MIDI/Host wrappers & descriptors
└── tests/                     # GoogleTest unit suites + CTest compile-fail checks
```

## Firmware Footprint Comparison

All standalone bare-metal targets build with `-std=c++23 -nostdlib -fno-exceptions -Os` (zero `pico-sdk`, zero `newlib`, zero `malloc`, zero `printf`). Bootloader Apps (`*App.rpimg`) omit the 256-byte `boot2` stage and link directly at their slot (`0x10010000` for slot A) for flashing via `UartBootloaderDemoBareMetal` (`scripts/flash`).

| Demo | Bare-Metal `.uf2` (Flash / BSS) | `pico-sdk` `.uf2` (Flash / BSS) | Bootloader App `.bin` (Flash / BSS) | Bare-Metal vs `pico-sdk` |
| --- | ---: | ---: | ---: | ---: |
| `Blink` | 1,364 B / 192 B | 9,800 B / 1,164 B | 1,108 B / 192 B | **7.2× smaller** |
| `Pwm` | 1,432 B / 192 B | 9,876 B / 1,164 B | 1,176 B / 192 B | **6.9× smaller** |
| `AsyncBlink` | 2,080 B / 716 B | 10,524 B / 1,688 B | 1,824 B / 716 B | **5.1× smaller** |
| `Irq` *(USB CDC)* | 10,976 B / 2,516 B | 33,212 B / 3,420 B | — | **3.0× smaller** |
| `Watchdog` *(USB CDC)* | 11,124 B / 2,380 B | 33,868 B / 3,284 B | 10,868 B / 2,380 B | **3.0× smaller** |
| `Adc` *(USB CDC)* | 11,772 B / 2,380 B | 32,588 B / 3,284 B | — | **2.8× smaller** |
| `Rtc` *(USB CDC)* | 12,680 B / 2,384 B | 34,428 B / 3,288 B | 12,424 B / 2,384 B | **2.7× smaller** |
| `Uart` *(USB CDC)* | 12,712 B / 2,380 B | 34,020 B / 3,284 B | — | **2.7× smaller** |
| `UsbSerial` *(USB CDC)* | 13,184 B / 2,380 B | 33,748 B / 3,284 B | 12,928 B / 2,380 B | **2.6× smaller** |
| `UartBootloader` *(USB+UART, with the Ed25519 check)* | 25,964 B / 2,640 B | — | *(bootloader @ `0x10000000`)* | — |

## Build & Test

```bash
# Build and run all host unit + compile-fail tests
./scripts/build --tests

# Cross-compile standalone bare-metal RP2040 demos (*DemoBareMetal.uf2 + *App.rpimg, zero pico-sdk)
./scripts/build --baremetal
# One application's .rpimg only (the target is <Name>AppImage; <Name>App builds just the slot A .bin)
./scripts/build --baremetal --target BlinkAppImage

# For a Pico W, whose LED is on the wireless chip: fetches cyw43-driver, which has its own licence (see libs/rp2040/README.md)
./scripts/build --baremetal --board pico_w --target BlinkDemoBareMetal
./scripts/build --baremetal --board pico_w --target UartBootloaderDemoBareMetal   # status LED on GP16 (docs/slot-table.md)
./scripts/build --baremetal --board pico_w --target WifiScanDemoBareMetal   # lists the networks nearby over USB
./scripts/build --baremetal --board pico_w --target WifiStationDemoBareMetal   # joins one, fetches a page, serves one for the LED
./scripts/build --baremetal --board pico_w --target WifiApDemoBareMetal   # a network of its own, with a page for the LED
./scripts/build --baremetal --board pico_w --target WifiBleStationDemoBareMetal   # the same and Bluetooth at once (console on UART0)
./scripts/build --baremetal --board pico_w --target WifiTlsStationDemoBareMetal   # the same and a page over TLS
./scripts/build --baremetal --board pico_w --target BleBeaconDemoBareMetal   # Bluetooth LE beacon with the temperature (console on UART0)
./scripts/build --baremetal --board pico_w --target BleTempSensorDemoBareMetal   # takes a connection: temperature and LED over GATT
./scripts/build --baremetal --board pico_w --target BleExplorerDemoBareMetal   # connects to other devices (console on UART0)

# Cross-compile pico-sdk comparison demos (*DemoPicoSdk.uf2)
./scripts/build --picosdk

# Flash any built .uf2 to a Pico in BOOTSEL mode from WSL2 and attach serial monitor (`flash` picks the way from the file)
./scripts/flash output/UsbSerialDemoBareMetal.uf2 --wait
./scripts/attach-serial --wait --monitor

# Or flash the standalone USB+UART Bootloader once via BOOTSEL, then upload apps over USB (/dev/ttyACM0) or UART0 (/dev/ttyUSB0)
./scripts/flash output/UartBootloaderDemoBareMetal.uf2 --wait
./scripts/attach-serial --wait
./scripts/flash /dev/ttyACM0 output/BlinkApp.rpimg --wait

# WSL2: the same in one command (attach the Pico, flash, re-attach the new app's USB port, open a monitor)
./scripts/flash --attach --wait --monitor output/UsbSerialApp.rpimg

# The Shell demo talks over UART0 (GP0 / GP1), not USB: flash it, then open the adapter or probe on those pins
./scripts/flash --attach --wait output/ShellApp.rpimg
./scripts/monitor /dev/ttyACM0                                       # the adapter's port; press Enter for a prompt

# Or write flash over SWD with a debug probe (Raspberry Pi Debug Probe, or a Pico running debugprobe) and OpenOCD 0.12+:
# no BOOTSEL needed. Takes an .elf or .uf2; with --attach (WSL2) it attaches the probe. It bypasses the slot table and
# the signature check, so use it for the bootloader and *DemoBareMetal builds and install apps over serial. OpenOCD 0.12
# erases 64 KB at a time: writing the bootloader empties the slot table and the spare flash too (docs/slot-table.md).
./scripts/flash --swd --attach build/baremetal/UartBootloaderDemoBareMetal.elf

# With the probe's UART wired to GP0 / GP1, --reset (flash, slot, monitor) restarts the board over SWD and uses that UART:
# no port to name and nothing to press. ./scripts/reset only restarts it.
./scripts/flash --attach --reset output/ShellApp.rpimg
./scripts/monitor --attach --reset

# gdb on the board (needs gdb-multiarch): breakpoints and backtraces. Nothing is flashed.
./scripts/debug ShellApp
./scripts/debug ShellApp --bt                       # just print where it is, and let it run on

# The on-board checks: console, paste, trial and rollback, bootloader LED, PWM hand-off. Overwrites both app slots.
./scripts/hwtest

# A Pico W's Bluetooth against the Bluetooth of the Windows PC (WSL2), both ways: read, write, notify, pair with a
# passkey. --wifi also joins your network, from a PC on it (asks for the password). Overwrites both app slots.
./scripts/radiotest
./scripts/radiotest --wifi "My network"   # also updates the board over Wi-Fi

# Two application slots: slot A (0x10010000) and slot B (0x10108000), 992 KB each. One relocatable <Name>App.rpimg
# installs into either. A slot table in flash (0x1000C000) remembers which slot boots and in which state each slot is
# (GP14 low keeps the bootloader running; GP15 low boots the *inactive* slot once; either can be shorted at any point
# of the 3 s boot window). Two quick resets on RUN enter BOOTSEL.
./scripts/flash --attach --wait output/ShellApp.rpimg             # goes to the slot that is not running
# The safe update is a trial: the app has 3 boots to confirm itself, otherwise the bootloader boots the old slot again.
./scripts/flash --attach --wait output/ShellApp.rpimg --trial
# Until a trial confirms itself the other slot is its fallback, so flashing again is refused (SlotBusy): confirm with
# ./scripts/slot <port> confirm, or pass --force.
picotool info -a output/ShellDemoBareMetal.uf2                       # name, version, description and pins of a .uf2
./scripts/rpimg inspect output/ShellApp.rpimg                        # name, version, pins, checks, --rebase / --dump-relocs
./scripts/flash --attach --wait output/ShellApp.rpimg                 # same command: when OtaApp answers instead of the bootloader it is updated over USB (docs/slot-table.md)
./scripts/flash --host 192.168.0.57 output/WifiOtaApp.rpimg           # a Pico W running WifiOtaApp: over Wi-Fi (docs/slot-table.md)
# Images are signed with the INSECURE development key by default; the bootloader checks that signature (docs/slot-table.md).
./scripts/rpimg keygen mykey && cmake -DCONSULATE_SIGNING_KEY=$PWD/mykey.key -DCONSULATE_BOOT_PUBLIC_KEY=$PWD/mykey.pub .   # your own
./scripts/slot /dev/ttyACM0 status      # slot states; also confirm, rollback, activate a|b [--trial], ping, bootsel, erase a|b --force
./scripts/monitor --attach --wait      # just a serial monitor on the Pico (WSL2); `monitor /dev/ttyUSB0` for any port

# State machine diagrams (SVG, or -f mermaid / dot) from boost::sml-style make_transition_table() blocks, into output/uml/
./scripts/sml2uml demo/uart_bootloader/Main.cpp

# Use a specific host compiler or Release mode
./scripts/build --tests --compiler clang++ --release

# How many compilers at once (default: two less than there are CPUs, or fewer if memory is short; in CI no CPUs are left free)
./scripts/build --tests --jobs 4

# Clean build artifacts
./scripts/build --clean
```

### What the scripts print

Every host script (`build`, `flash`, `slot`, `monitor`, `reset`, `debug`, `hwtest`, `radiotest`, `attach-serial`, `rpimg`) prints
the same way, from `scripts/internal/ui.py`: a heading, then one line per step with a status tag, a label, its values and
how long it took. ASCII only. Colour means status (green done, yellow warning or trial, red failure, cyan values, grey
detail) and appears only on a terminal; a pipe or a log gets the same lines without escape codes.

```
flash  ShellApp.rpimg

 [ ok ] Device     Pico on /dev/ttyACM0 (bootloader v2)
 [ ok ] Target     slot B  0x10108000  992 KB  (A is active)
 [ ok ] Erase      8 sectors (32.0 KB)                        0.32 s
 [ ok ] Write      30.5 KB  [####################] 100%  87.8 KB/s  0.35 s
 [ ok ] Signature  Ed25519, key 0xb1b1f2b2                    2.71 s
 [ ok ] Verify     CRC32 0x81307369 matches
 [ ok ] Activate   trial (the app must confirm itself within 3 boots)
 [ ok ] Boot       0x10108000

Done in 4.1 s. Slot B is active (trial).
```

A failure goes to stderr and says what to do next; the step that failed is marked on stdout:

```
 [fail] Signature  failed
   error: the signature was refused by the device: BadSignature
   hint:  the signature does not match the image: build with the private key that matches the key in the app
```

- On a terminal a step that runs longer than a moment shows a bouncing bar (`[=   ]`) and the time so far, so a wait never looks stuck; a pipe or log still gets only the finished lines.
- `-v` also shows what the tools underneath say (usbipd, cmake, ninja); `-q` shows only warnings, errors and the result (a table or a report); `-q` wins over `-v`.
- `NO_COLOR=1` or `--no-color` turns colour off, `FORCE_COLOR=1` turns it on in a pipe.
- `./scripts/build` logs cmake, ninja and ctest to `build/<step>.log` and shows the excerpt of a failing step; `--raw`
  streams everything as before, and so does a build with `CI` set (GitHub Actions does), so CI logs keep every line.

USB vendor/product IDs of the demos (development placeholders, `cafe:xxxx`): [docs/usb-ids.md](docs/usb-ids.md).

See [docs/architecture.md](docs/architecture.md) for design details on the hybrid `requires` + `static_assert` safety model and hardware/host backend separation, [docs/pico-examples-comparison.md](docs/pico-examples-comparison.md) for current `pico-examples` coverage, and [docs/parity-roadmap.md](docs/parity-roadmap.md) for the phased plan to reach full RP2040 & Pico W parity. Larger agreed-but-unstarted work is listed in [docs/planned-work/](docs/planned-work/README.md). What the typed registers and the standard headers cost at compile time: [docs/compile-times.md](docs/compile-times.md). How much of a slot the applications take, and why the wireless ones take so much: [docs/app-size.md](docs/app-size.md).
