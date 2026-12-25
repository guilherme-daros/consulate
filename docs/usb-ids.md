# USB IDs of the demo firmware

Every Consulate demo that enumerates over USB uses vendor ID `0xCAFE` and a product ID that says what the device is.

**These are development placeholders.** `0xCAFE` is not an ID we own; it is widely used as a placeholder (TinyUSB's examples use it too). The IDs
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
bootloader role (TinyUSB uses `0x10` for its vendor class; a vendor-class product here would take `0x20`). A new combination gets its ID by adding the bits (CDC + HID + MIDI would be `0x100D`). TinyUSB's examples
use the same idea under `0x4000`; `0x1000` keeps the two apart.

Serial number: every bare-metal composition reports the flash chip's 64-bit unique ID as 16 hex digits, so two boards
can be told apart. It is read once at startup (`libs/rp2040/usb/UsbDescriptorCommon.hpp`) and is all zeroes if the
boot ROM routines cannot be found; a flash chip without the unique ID command (0x4B) gives a meaningless value. The
pico-sdk builds use pico-sdk's own serial number.

Where the numbers live:

- `libs/rp2040/usb/include/rp2040/usb/UsbIds.hpp` for the firmware (with a `static_assert` of the table above).
- `scripts/internal/wsl_usb.py` (`CONSULATE_VID`, `CONSULATE_PRODUCTS`) for the host scripts.
  `tests/scripts/test_attach_serial.py` fails when the two disagree.

What the scripts do with them:

- `scripts/attach-serial` (and `--attach` in `flash`, `monitor` and `slot`) picks a Consulate product (`cafe` with a PID from the table) or a `2e8a` device that is not the
  BOOTSEL drive, Consulate first. Other `cafe` devices are ignored. `2e8a` stays recognised because the pico-sdk builds of the demos (`2e8a:000a`) and the ROM
  bootloader (`2e8a:0003`) use it.
- After a flash or an OTA update, `flash --monitor` waits for a port that is not `cafe:1011`, so it never opens the
  bootloader's port during its boot window (that would keep the board there). With `--attach` it follows the USB socket
  the board was flashed on, so another board or a Debug Probe is not taken for it. If only the bootloader is there after
  the timeout, the error says so. `--monitor-uart` leaves a USB-serial adapter alone and opens it at once.
- `--attach` and `attach-serial` find a device's port in WSL by its USB ID and serial number (`/sys/class/tty`), so
  identical boards are told apart. Boards without a usable serial number (none, or all zeroes) are not guessed between.
- `attach-serial --list` names the Consulate products, for example `[Consulate bootloader]`, and `--vidpid cafe:1011`
  selects one.

After flashing firmware with the new IDs, Windows sees a new device, and every product ID is a separate device to
Windows and usbipd. Expect one `usbipd bind` per ID and board (at least `1011` for the bootloader and `1001` for an
application in the usual flash-then-monitor flow), because the Windows device instance includes the serial number; the
script offers the UAC prompt for each. Boards updated from firmware with a fixed serial need it once more, and may get a
new COM port number.
