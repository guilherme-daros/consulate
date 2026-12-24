# Plan: share the USB descriptor boilerplate

Status: **implemented** in `libs/rp2040/usb/UsbDescriptorCommon.hpp`; every composition's descriptor bytes were compared
before and after and are identical. Still open: enumerating each composition on a board. The rest of this page is the
plan as written. Indexed in [README.md](README.md).

## Why

Three files in `libs/rp2040/usb/` each define a complete USB device for one composition:

| File | Composition | VID:PID | Lines |
|------|-------------|---------|-------|
| `UsbCdcDescriptors.cpp` | CDC (built twice, see below) | `cafe:1001`, `cafe:1011` | 115 |
| `UsbCdcHidDescriptors.cpp` | CDC + HID | `cafe:1005` | 124 |
| `UsbCdcMscMidiDescriptors.cpp` | CDC + MSC + MIDI | `cafe:100b` | 139 |

Compared on the current `master`, the following is copied in all three:

- the CDC interface and endpoint constants: `kItfCdc = 0`, `kItfCdcData = 1`, `kEpCdcNotif = 0x81`, `kEpCdcOut = 0x02`,
  `kEpCdcIn = 0x82`, and the `TUD_CDC_DESCRIPTOR(..., 8, ..., 64)` line;
- the device descriptor fields that do not depend on the composition (`bcdUSB = 0x0200`, `bMaxPacketSize0 =
  CFG_TUD_ENDPOINT0_SIZE`, `bcdDevice = 0x0100`, the string indices, one configuration) and the
  `TUD_CONFIG_DESCRIPTOR(1, ..., 0x00, 100)` line;
- the string table entries "Consulate" (manufacturer) and "Consulate CDC-ACM" (CDC interface);
- the descriptor callbacks `tud_descriptor_device_cb`, `tud_descriptor_configuration_cb` and `tud_descriptor_string_cb`,
  together with `g_desc_str[32]`, `kStringDescCount` and the ASCII-to-UTF-16 conversion. Compared from
  `tud_descriptor_device_cb` down, the three files are identical except for three declaration lines in the string
  callback (the CDC file spells the types out, the other two use `auto`) and the HID file's extra
  `tud_hid_descriptor_report_cb`.

What differs, and must stay per file: the interface layout and total interface count, the endpoint numbers and the DPRAM
budget comment of each composition, the HID report descriptor, the MIDI interface association descriptor, the product
name, the per-composition serial number string (`CONSULATE-RP2040-0001`, `-HID1`, `-MM01`; since replaced by the flash unique ID) and the VID/PID.

The cost of the copies: a fix to the string conversion (or to a shared field) has to be made three times, and a fourth
composition would add a fourth copy.

## Proposed shape

1. An internal header in `libs/rp2040/usb/` (not under `include/`, so it is not public), for example
   `UsbDescriptorCommon.hpp`, holding:
   - the CDC constants (`kEpCdc*`, the CDC interface numbers) and the CDC descriptor macro arguments;
   - the shared strings;
   - an inline helper that turns a `const char*` into a string descriptor in a caller-provided buffer.
2. Each descriptor file keeps its own `ItfNum` layout, endpoint numbers, configuration length, string table, report
   descriptors and its `tud_descriptor_*_cb` functions. `tud_descriptor_string_cb` stays defined once per linked image
   (TinyUSB needs exactly one), now a few lines calling the helper.
3. The device-descriptor boilerplate could become a small `constexpr` factory taking the VID, PID, class triple and
   string indices, so each file only states what is specific to it.

Not proposed: moving the callbacks into a shared `.cpp`. That would need a hook for each composition's tables and gains
little over the helper.

## Things to check first

- Every build path that includes a descriptor file: the CDC file is compiled twice (`rp2040_usb_cdc` and
  `rp2040_usb_cdc_bootloader`, see `docs/usb-ids.md`), and `g_desc_str` is per translation unit today; with a helper the
  buffer's lifetime and sharing must stay safe (the descriptor callbacks run from `tud_task()`).
- The interface association descriptor on the MIDI interfaces and the config total lengths. The host tests do not build
  the descriptor files; each file asserts its own total length at compile time.
- `docs/usb-ids.md` and the comments in `UsbIds.hpp` mention which file builds which ID; update them with the move.

## Order of work

1. Add the internal header with the CDC constants and the string helper; switch `UsbCdcDescriptors.cpp` to it.
2. Switch `UsbCdcHidDescriptors.cpp` and `UsbCdcMscMidiDescriptors.cpp`.
3. Optionally add the device-descriptor factory and use it in all three.
4. Update the docs that name the files.

## Done when

- None of the shared items above appears in more than one file; each descriptor file states only what is specific to its
  composition.
- The host tests (`TestUsbDevice`, `TestUsbClasses`) and the bare-metal build pass with 0 warnings, and the descriptor
  bytes of every composition are unchanged (compare the descriptors before and after; a byte-for-byte test is cheap to
  add).
- Each composition enumerates and works on a board (CDC, HID, MSC/MIDI, and the bootloader), since this refactor touches
  everything a host reads at enumeration and a mistake there shows up only as a device that fails to enumerate.
