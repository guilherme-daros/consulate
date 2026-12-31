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
| The remaining `pico-examples` parity phases: 2.4 leftovers (`hello_resus`, `xip_stream`, `ssi_dma`), 5.3-5.4 Pico W (the rest of TCP/IP; BLE bonds kept in flash and the GATT client) | [../parity-roadmap.md](../parity-roadmap.md) | planned |
| Play a tone and pass audio through a codec with `demo/i2s` (its self-checks, and the `dma`, `adc_dma`, `pio_blink`, `ws2812` and `counters` demos, are verified on a board) | [../parity-roadmap.md](../parity-roadmap.md) (Phase 2.5) | not started, needs a codec |
| Check `WifiBleStation` on a Pico W with a network joined: the LED page and BLE at once | [../parity-roadmap.md](../parity-roadmap.md) (Phase 5.4) | not started, needs the network's password |
| Check `demo/wifi_station` on a Pico W: why nothing reaches it from outside on a phone's hotspot, the message when the access point is too far away, and coming back after it was off (the rest is verified) | [../parity-roadmap.md](../parity-roadmap.md) (Phase 5.3) | partly done |
| `multicore_lockout` and the function-pointer runner queue | [../parity-roadmap.md](../parity-roadmap.md) (Phase 1.1) | open |
| Run the whole USB stack and the Track 4 demos on a board: I2C/SPI slave and bus scan, sensor and display drivers, USB HID/MSC/MIDI, USB host, the `cafe:xxxx` IDs and the bootloader-skipping re-attach. The I2C bus scan with its own slave, USB HID and USB MSC/MIDI have passed on a board | [../parity-roadmap.md](../parity-roadmap.md) (Phases 3 and 4), [../usb-ids.md](../usb-ids.md) | partly done |
| USB host known limits: a STALL on an interrupt endpoint is not reported, and a control-transfer error while a slot polls waits out a 50 ms deadline | [../parity-roadmap.md](../parity-roadmap.md) (Phase 4.2) | known limit |
| A network client for OTA updates (the OTA library is driven over USB serial by the `Ota` demo) | [../slot-table.md](../slot-table.md) (Notes) | not started |
| Boot security limits: no anti-rollback version check, slots installed before signing was required stay bootable, signature verification time not measured on hardware | [../slot-table.md](../slot-table.md) | known limits |
| Measure the current drawn in each low-power mode (`demo/low_power` itself is verified on a board; needs a meter) | [../parity-roadmap.md](../parity-roadmap.md) (Phase 1.4) | not started |

## Background, not a plan

- [../rp2350-notes.md](../rp2350-notes.md): working notes on a possible move to the RP2350. It says itself that it is
  not a plan; it lists what to keep cheap to change now.
- [pin-ownership.md](pin-ownership.md): done and verified on a board. Kept for the designs that were considered and why
  pins are claimed at run time.
