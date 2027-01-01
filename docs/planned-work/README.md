# Planned work

Work that is planned and not started, in one place. Items with their own outline link to it; the rest point at the
document where the work is described. For what is already built see
[../pico-examples-comparison.md](../pico-examples-comparison.md).

## Outlined here

| Item | Outline | Status |
|------|---------|--------|
| Check on a board that each USB composition still enumerates after the descriptors were made to share code (CDC, bootloader, HID, MSC/MIDI) | [usb-descriptor-cleanup.md](usb-descriptor-cleanup.md) | implemented, not run on a board |
| Guitar effect pedal: mono effects (distortion, tremolo, delay, chorus) on the Pico, first with the built-in ADC and PWM, then an I2S codec | [guitar-pedal.md](guitar-pedal.md) | planned |

## Described in other documents

| Item | Where | Status |
|------|-------|--------|
| The remaining `pico-examples` parity phases: 5.3-5.4 Pico W (the rest of TCP/IP) | [../parity-roadmap.md](../parity-roadmap.md) | planned |
| Play a tone and pass audio through a codec with `demo/i2s` (its self-checks, and the `dma`, `adc_dma`, `pio_blink`, `ws2812` and `counters` demos, are verified on a board) | [../parity-roadmap.md](../parity-roadmap.md) (Phase 2.5) | not started, needs a codec |
| Move from mbedTLS 3.6 to its next branch with long-term support (4.1, until March 2029): 3.6 gets fixes until March 2027 only | [../../libs/net/README.md](../../libs/net/README.md#encrypted-connections) | not started |
| Fetch a page with `WifiTlsStation` over a real Wi-Fi network: on a board it has only been done with the network over a serial cable | [../../libs/net/README.md](../../libs/net/README.md#encrypted-connections) | not started |
| Check `demo/wifi_station` on a Pico W: why nothing reaches it from outside on a phone's hotspot, the message when the access point is too far away, and coming back after it was off (the rest is verified) | [../parity-roadmap.md](../parity-roadmap.md) (Phase 5.3) | partly done |
| Check `demo/wifi_ap` on a Pico W with a phone: that it joins, gets an address and the page | [../parity-roadmap.md](../parity-roadmap.md) (Phase 5.3) | not started |
| Join a network that is WPA3 only, with `demo/wifi_station`: neither tried nor seen in a scan | [../parity-roadmap.md](../parity-roadmap.md) (Phase 5.3) | not started |
| Run the whole USB stack and the Track 4 demos on a board: I2C/SPI slave and bus scan, sensor and display drivers, USB HID/MSC/MIDI, USB host, the `cafe:xxxx` IDs and the bootloader-skipping re-attach. The I2C bus scan with its own slave, USB HID and USB MSC/MIDI have passed on a board | [../parity-roadmap.md](../parity-roadmap.md) (Phases 3 and 4), [../usb-ids.md](../usb-ids.md) | partly done |
| Run `demo/usb_host_hid` on a board with a keyboard: USB host has only been tested on the PC, also after `UsbHostController` was split into classes. Needs a USB keyboard and an OTG adapter. Also check there whether a device can send more than was asked for: `UsbHostEndpoint::sync_buffer` copies what the hardware reports without comparing | [../parity-roadmap.md](../parity-roadmap.md) (Phase 4.2) | not started, needs the hardware |
| USB host known limits: a STALL on an interrupt endpoint is not reported, and a control-transfer error while a slot polls waits out a 50 ms deadline | [../parity-roadmap.md](../parity-roadmap.md) (Phase 4.2) | known limit |
| Fetch an update with `demo/ota_wifi` over a real Wi-Fi network: on a board it has only been done with the network over a serial cable | [../slot-table.md](../slot-table.md#fetched-from-a-server-by-the-board) | not started |
| Boot security limits: slots installed before signing was required stay bootable | [../slot-table.md](../slot-table.md) | known limits |
| Measure the current drawn in each low-power mode (`demo/low_power` itself is verified on a board; needs a meter) | [../parity-roadmap.md](../parity-roadmap.md) (Phase 1.4) | not started |

## Background, not a plan

- [../rp2350-notes.md](../rp2350-notes.md): working notes on a possible move to the RP2350. It says itself that it is
  not a plan; it lists what to keep cheap to change now.
- [pin-ownership.md](pin-ownership.md): done and verified on a board. Kept for the designs that were considered and why
  pins are claimed at run time.
