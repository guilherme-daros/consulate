# Planned work

Work that is planned and not started, in one place. Items with their own outline link to it; the rest point at the
document where the work is described. For what is already built see
[../pico-examples-comparison.md](../pico-examples-comparison.md).

## Outlined here

| Item | Outline | Status |
|------|---------|--------|
| One register set: make `regs/svd/` the only register definition and move the typed enums out of the hand-written headers | [register-unification.md](register-unification.md) | planned |
| Check on a board that each USB composition still enumerates after the descriptors were made to share code (CDC, bootloader, HID, MSC/MIDI) | [usb-descriptor-cleanup.md](usb-descriptor-cleanup.md) | implemented, not run on a board |
| Guitar effect pedal: mono effects (distortion, tremolo, delay, chorus) on the Pico, first with the built-in ADC and PWM, then an I2S codec | [guitar-pedal.md](guitar-pedal.md) | planned |
| Make a pin conflict between two ports a compile error: a `PinPlan` that checks the ports listed, or Embassy-style pin ownership that makes a second claim impossible | [pin-ownership.md](pin-ownership.md) | planned (options outlined, nothing chosen) |

## Described in other documents

| Item | Where | Status |
|------|-------|--------|
| The remaining `pico-examples` parity phases: 1.3 leftovers (`.binary_info`, unique ID as the USB serial number), 2.4 (PWM capture, clock outputs, flash cache), 5.1-5.4 Pico W (board, CYW43439 transport, lwIP, BLE) | [../parity-roadmap.md](../parity-roadmap.md) | planned |
| Run the DMA, ADC capture, PIO and I2S demos on a board (`dma`, `adc_dma`, `pio_blink`, `ws2812`, `i2s`): they print their own ok/FAIL checks | [../parity-roadmap.md](../parity-roadmap.md) (Phases 2.1-2.3, 2.5) | implemented, not run on a board |
| `multicore_lockout` and the function-pointer runner queue | [../parity-roadmap.md](../parity-roadmap.md) (Phase 1.1) | open |
| Run the whole USB stack and the Track 4 demos on a board: I2C/SPI slave and bus scan, sensor and display drivers, USB HID/MSC/MIDI, USB host, the `cafe:xxxx` IDs and the bootloader-skipping re-attach. The I2C bus scan with its own slave, USB HID and USB MSC/MIDI have passed on a board | [../parity-roadmap.md](../parity-roadmap.md) (Phases 3 and 4), [../usb-ids.md](../usb-ids.md) | partly done |
| USB host known limits: a STALL on an interrupt endpoint is not reported, and a control-transfer error while a slot polls waits out a 50 ms deadline | [../parity-roadmap.md](../parity-roadmap.md) (Phase 4.2) | known limit |
| A network client for OTA updates (the OTA library is driven over USB serial by the `Ota` demo) | [../slot-table.md](../slot-table.md) (Notes) | not started |
| Boot security limits: no anti-rollback version check, slots installed before signing was required stay bootable, signature verification time not measured on hardware | [../slot-table.md](../slot-table.md) | known limits |
| Measure the current drawn in each low-power mode (`demo/low_power` itself is verified on a board; needs a meter) | [../parity-roadmap.md](../parity-roadmap.md) (Phase 1.4) | not started |
| Shell argument completion (only command and subcommand names complete today) | [../shell.md](../shell.md) | not started |

## Background, not a plan

- [../rp2350-notes.md](../rp2350-notes.md): working notes on a possible move to the RP2350. It says itself that it is
  not a plan; it lists what to keep cheap to change now.
