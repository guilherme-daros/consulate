# Application size on a Pico W

An application has one slot of flash, 992 KB or 1,015,808 bytes ([slot-table.md](slot-table.md)). On a Pico W most of what
an application takes is not its own code: it is the firmware of the wireless chip.

Measured on 2026-12-31 with arm-none-eabi-gcc 14.2.1, `./scripts/build --baremetal --board pico_w`. Flash is the image size
that `./scripts/rpimg inspect` prints; RAM is static data, without the stack.

| Application | What it uses | Flash (bytes) | Of a slot | RAM (bytes) |
| --- | --- | ---: | ---: | ---: |
| `UsbSerialApp` | USB, no wireless chip | 16,300 | 1.6 % | 2,920 |
| `OtaApp` | USB, updates | 23,652 | 2.3 % | 20,584 |
| `BlinkApp` | the on-board LED | 236,288 | 23.3 % | 2,852 |
| `WifiScanApp` | Wi-Fi, no TCP/IP | 252,360 | 24.8 % | 6,604 |
| `BleBeaconApp` | Bluetooth, advertising only | 260,528 | 25.6 % | 4,156 |
| `WifiApApp` | Wi-Fi as an access point, TCP/IP | 288,600 | 28.4 % | 38,136 |
| `WifiStationApp` | Wi-Fi, TCP/IP | 299,412 | 29.5 % | 39,492 |
| `BleTempSensorApp` | Bluetooth peripheral | 306,240 | 30.1 % | 8,752 |
| `WifiOtaApp` | Wi-Fi, TCP/IP, updates | 314,480 | 31.0 % | 72,508 |
| `BleExplorerApp` | Bluetooth central | 317,000 | 31.2 % | 12,856 |
| `WifiBleStationApp` | Wi-Fi, TCP/IP and Bluetooth | 357,404 | 35.2 % | 42,924 |
| `WifiTlsStationApp` | Wi-Fi, TCP/IP, TLS | 383,496 | 37.8 % | 89,968 |

## The wireless chip's firmware

| Firmware | Flash (bytes) | Of a slot |
| --- | ---: | ---: |
| Wi-Fi only | 225,240 | 22.2 % |
| Wi-Fi and Bluetooth | 239,378 | 23.6 % |

- **It cannot be made smaller here.** The CYW43439 has a processor of its own, and its maker gives out the firmware only as
  a binary. It comes with `cyw43-driver`, which the build downloads, as a byte array that is linked into the application.
- **Every application that uses the chip has it**, as the chip forgets it without power and gets it anew at every start. The
  on-board LED hangs off that chip, so `BlinkApp` has it too. An LED on a header pin does without.
- **It is in flash twice** when both slots hold such an application. One copy outside the slots would save that, for a
  different flash layout, and a firmware that has to be updated apart from the applications.
- It has a licence of its own: see [libs/rp2040/README.md](../libs/rp2040/README.md#licences-of-cyw43-driver-and-btstack).

## What updates over Wi-Fi add

The parts that only updates need (server, receiver, signature check, slot table, flash writing) are about 12,000 bytes of
`WifiOtaApp`, 1.2 % of a slot, by the sizes of their functions. What an application grows by depends on what it has:

| The application has | Flash it grows by, about | Of a slot |
| --- | ---: | ---: |
| Wi-Fi and TCP/IP | 12 KB | 1.2 % |
| the wireless chip, for its LED only | 64 KB | 6.4 % |
| no wireless chip | 279 KB | 28 % |

The last two are the difference to `BlinkApp` and `UsbSerialApp`, so they include the console of `WifiOtaApp`.

Fetching them from a server (`OtaFetcher` and `net::HttpGet`, with their part of the console) is another 11 KB or so, and
17 KB of RAM: it has relocation offsets of its own, as an update from the PC may begin in the middle.

In RAM updates from the PC take about 17 KB, 16 KB of it for relocation offsets: `kMaxRelocs` in `demo/ota_wifi/Main.cpp`,
four bytes each. An image with more than that is refused, so it limits what can be sent next, not what runs now. The
applications above have at most 672 (`WifiBleStationApp`); 1024 instead of 4096 would save 12 KB in each of the two.
`./scripts/rpimg inspect` prints the number for an image.
