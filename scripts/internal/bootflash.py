"""Installing an application image through the bootloader: Target, Erase, Write, Signature, Verify, Activate, Boot."""

import struct
import time
import zlib
from pathlib import Path

import rpimg
import ui
from bootproto import (
    CMD_ACTIVATE,
    CMD_BOOT,
    CMD_ERASE,
    CMD_RELOCS,
    CMD_SIGNATURE,
    CMD_SIGNED_BEGIN,
    CMD_VERIFY,
    CMD_WRITE,
    check_ok,
    send_command,
)
from serialport import PosixSerial
from slots import choose_slot, inactive_slot, list_slots, select_slot, slot_name
from ui import ToolError, log


def install(port: PosixSerial, image_path: Path, args, device: tuple[int, int, int, int], table: dict | None) -> str:
    """Flashes `image_path` (a plain per-slot .bin or a relocatable .rpimg) into the right slot and returns what to say
    about the result ("Slot B is active (trial)"). `device` is (app_base, app_max, page_size, sector_size) from the ping;
    `args` carries slot, force, trial, no_activate and no_boot."""
    app_base, app_max, page_size, sector_size = device
    seq = 1
    if table is None and list_slots(port):
        log.warn("this bootloader has slots but its slot table did not answer; the image will not be activated for power-up")
    if args.trial and table is None:
        raise ToolError("--trial needs a bootloader with a slot table", "reflash the bootloader")
    bin_path = image_path
    raw = bin_path.read_bytes()
    if not raw:
        raise ToolError(f"{bin_path} is empty")
    relocs: list[int] = []
    link_base = build_id = 0
    signed = False
    if raw[:4] == rpimg.MAGIC:
        packed = rpimg.parse_rpimg(raw)
        problems = rpimg.check_image(packed)
        if problems:
            raise ToolError(f"{bin_path} is not a valid image: " + "; ".join(problems), "rebuild it with ./scripts/build --baremetal")
        image, relocs = packed.image, packed.relocs
        signed = packed.header.sig_id == rpimg.SIG_ED25519
        link_base, build_id = packed.header.link_base, packed.header.build_id
        slot_index = inactive_slot(table, args.slot)
        info = select_slot(port, slot_index)
        if info is None:
            raise ToolError(f"the bootloader has no slot {slot_name(slot_index)}")
        _, app_base, app_max = info
        slot_label = slot_name(slot_index)
    else:
        image = raw
        app_base, app_max, slot_label, slot_index = choose_slot(port, image, args.slot, (app_base, app_max))
    # What the slot will hold: the bootloader adds (slot base - link base) to each address word as it writes.
    delta = (app_base - link_base) & 0xFFFFFFFF if relocs else 0
    installed = rpimg.relocate(image, relocs, delta) if relocs else image
    with log.phase("Target") as step:
        if len(image) > app_max:
            raise ToolError(f"the image is {len(image)} B but the slot holds {app_max} B")
        where = f"slot {log.bold(slot_label)}  " if slot_label else ""
        note = ""
        if table is not None and slot_label and table["active"] != slot_index:
            note = log.dim(f"  ({slot_name(table['active'])} is active)")
        step.ok(where + log.value(f"0x{app_base:08x}") + f"  {app_max // 1024} KB" + note, took=False)

    if signed:
        # A bootloader without a key (or an older one) does not know SignedBegin: find out before erasing anything.
        # An empty request is InvalidLength where the command exists and UnknownCommand where it does not.
        status, _ = send_command(port, CMD_SIGNED_BEGIN, seq, b"")
        seq = (seq + 1) & 0xFF
        if status == 0x02:
            log.phase("Signature").warn("not checked: this bootloader does not check signatures; installing the image unsigned")
            signed = False
        else:
            # Only a check, so that a wrong key or an old version does not cost the image in the slot: the erase below
            # ends this session, and SignedBegin is sent again after it.
            status, _ = send_command(port, CMD_SIGNED_BEGIN, seq, packed.raw_header[: rpimg.SIGNED_PREFIX])
            check_ok(status, "SIGNED BEGIN")
            seq = (seq + 1) & 0xFF

    erase_size = ((len(image) + sector_size - 1) // sector_size) * sector_size
    total_sectors = erase_size // sector_size
    with log.phase("Erase") as step:
        for sector_idx in range(total_sectors):
            offset = sector_idx * sector_size
            erase_req = struct.pack("<II", offset, sector_size) + (b"\x01" if args.force else b"")
            status, _ = send_command(port, CMD_ERASE, seq, erase_req, timeout=5.0)
            check_ok(status, f"ERASE @ 0x{offset:06x}")
            seq = (seq + 1) & 0xFF
            step.progress(sector_idx + 1, total_sectors, f"{sector_idx + 1}/{ui.plural(total_sectors, 'sector')}")
        step.ok(f"{ui.plural(total_sectors, 'sector')} ({ui.format_size(erase_size)})")
    if signed:
        # The bootloader hashes what it receives and checks the signature before the slot can become Written.
        status, _ = send_command(port, CMD_SIGNED_BEGIN, seq, packed.raw_header[: rpimg.SIGNED_PREFIX])
        check_ok(status, "SIGNED BEGIN")
        seq = (seq + 1) & 0xFF

    total_pages = (len(image) + page_size - 1) // page_size
    with log.phase("Write") as step:
        t0 = time.monotonic()
        for page_idx in range(total_pages):
            offset = page_idx * page_size
            chunk = image[offset : offset + page_size]
            if (delta or signed) and any(offset <= r < offset + page_size for r in relocs):
                in_page = [r - offset for r in relocs if offset <= r < offset + page_size]
                reloc_req = struct.pack("<I", link_base) + b"".join(struct.pack("<H", r) for r in in_page)
                status, _ = send_command(port, CMD_RELOCS, seq, reloc_req, timeout=2.0)
                check_ok(status, f"RELOCS @ 0x{offset:06x}")
                seq = (seq + 1) & 0xFF
            status, _ = send_command(port, CMD_WRITE, seq, struct.pack("<I", offset) + chunk, timeout=2.0)
            check_ok(status, f"WRITE @ 0x{offset:06x}")
            seq = (seq + 1) & 0xFF
            step.progress(page_idx + 1, total_pages, log.value(ui.format_size(len(image))))
        elapsed = time.monotonic() - t0
        speed = len(image) / max(elapsed, 1e-3) / 1024.0
        step.ok(f"{log.value(ui.format_size(len(image)))}  {log.bar(1, 1)} 100%  " + log.dim(f"{speed:.1f} KB/s"))

    if signed:
        # The device checks the signature with its own key; a few seconds on the RP2040.
        with log.phase("Signature", "checking on the device (a few seconds)") as step:
            status, _ = send_command(port, CMD_SIGNATURE, seq, packed.header.signature, timeout=30.0)
            check_ok(status, "SIGNATURE")
            seq = (seq + 1) & 0xFF
            step.ok(f"Ed25519, key {log.value(f'0x{packed.header.key_id:08x}')}")
    expected_crc = zlib.crc32(installed) & 0xFFFFFFFF
    verify_req = struct.pack("<II", len(image), expected_crc)
    if table is not None:
        verify_req += struct.pack("<II", link_base, build_id)
    with log.phase("Verify") as step:
        status, payload = send_command(port, CMD_VERIFY, seq, verify_req, timeout=5.0)
        check_ok(status, "VERIFY")
        (device_crc,) = struct.unpack("<I", payload)
        seq = (seq + 1) & 0xFF
        step.ok("CRC32 " + log.value(f"0x{device_crc:08x}") + " matches", took=False)

    activated = ""
    if table is not None and slot_index >= 0 and not args.no_activate:
        activated = f"Slot {slot_label} is active" + (" " + log.paint("(trial)", "yellow") if args.trial else "")
        with log.phase("Activate") as step:
            status, _ = send_command(port, CMD_ACTIVATE, seq, bytes([slot_index, 1 if args.trial else 0]))
            check_ok(status, "ACTIVATE")
            seq = (seq + 1) & 0xFF
            if args.trial:
                step.ok(log.paint("trial", "yellow") + log.dim(" (the app must confirm itself within 3 boots)"), took=False)
            else:
                step.ok(f"slot {slot_label} is now the active slot", took=False)

    if not args.no_boot:
        with log.phase("Boot") as step:
            status, _ = send_command(port, CMD_BOOT, seq, b"")
            check_ok(status, "BOOT")
            step.ok(log.value(f"0x{app_base:08x}"), took=False)
    return activated
