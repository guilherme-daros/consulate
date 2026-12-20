# USB IDs of the demo firmware

Every Consulate demo that enumerates over USB uses vendor ID `0xCAFE` and a product ID that says what the device is.

**These are development placeholders.** `0xCAFE` is not allocated to anyone (TinyUSB's examples use it too). The IDs
exist so a developer can tell the demos apart on one desk; they are not an identity for a product. If you build a
product on this framework, replace the vendor and product IDs with your own: Raspberry Pi hands out product IDs under its
vendor ID `0x2E8A` through its usb-pid registry, and pid.codes allocates IDs for open-source hardware. Until then, expect
the usual side effects of a shared ID: Windows may reuse a COM port or driver choice remembered from another device with
the same ID.

| VID:PID     | What it is                                   | Built from                                   |
|-------------|----------------------------------------------|----------------------------------------------|
| `cafe:1001` | serial console (CDC), most demos and apps    | `rp2040_usb_cdc`                             |
| `cafe:1011` | UART bootloader (CDC)                        | `rp2040_usb_cdc_bootloader`                  |
| `cafe:1005` | serial + keyboard, mouse, consumer control   | `rp2040_usb_cdc_hid`                         |
| `cafe:100b` | serial + RAM disk (MSC) + MIDI               | `rp2040_usb_cdc_msc_midi`                    |

The product ID is a class bitmask under `0x1000`: CDC `0x01`, MSC `0x02`, HID `0x04`, MIDI `0x08`, and `0x10` for the
bootloader role. A new combination gets its ID by adding the bits (CDC + HID + MIDI would be `0x100D`). TinyUSB's examples
use the same idea under `0x4000`; `0x1000` keeps the two apart.

Where the numbers live:

- `libs/rp2040/usb/include/rp2040/usb/UsbIds.hpp` for the firmware (with a `static_assert` of the table above).
- `scripts/internal/wsl_usb.py` (`CONSULATE_VID`, `CONSULATE_PRODUCTS`) for the host scripts.
  `tests/scripts/test_attach_serial.py` fails when the two disagree.

What the scripts do with them:

- `scripts/attach-serial` (and `--attach` in `flash`, `monitor` and `slot`) picks a `cafe` or `2e8a` device that is not the
  BOOTSEL drive, `cafe` first. `2e8a` stays recognised because the pico-sdk builds of the demos (`2e8a:000a`) and the ROM
  bootloader (`2e8a:0003`) use it.
- `attach-serial --list` names the Consulate products, for example `[Consulate bootloader]`, and `--vidpid cafe:1011`
  selects one.

After flashing firmware with the new IDs, Windows sees a new device. The first `attach-serial` may need `usbipd bind`
once more (the script offers the UAC prompt for it).
