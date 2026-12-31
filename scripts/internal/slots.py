"""The bootloader's slot table: reading it, printing it, and choosing the slot an image goes to."""

import struct
import time

from bootproto import CMD_SLOT, CMD_TABLE, PosixSerial, send_command
from ui import ToolError, log

SLOT_STATES = ("empty", "written", "trial", "confirmed", "bad")

SLOT_NAMES = "AB"


def select_slot(port: PosixSerial, index: int) -> tuple[int, int, int] | None:
    """Makes slot `index` the target of ping/erase/write/verify/boot. Returns (slot count, base, size), or None if the
    bootloader has no slots (older bootloaders answer UnknownCommand) or `index` does not exist."""
    status, payload = send_command(port, CMD_SLOT, 1, bytes([index]))
    if status != 0 or len(payload) != 12:
        return None
    count, base, size = struct.unpack("<III", payload)
    return count, base, size


def slot_name(index: int) -> str:
    return SLOT_NAMES[index] if index < len(SLOT_NAMES) else str(index)


def list_slots(port: PosixSerial) -> list[tuple[int, int]]:
    """(base, size) of every slot, or [] for a bootloader without slots. Leaves the last slot targeted."""
    first = select_slot(port, 0)
    if first is None:
        return []
    slots = [(first[1], first[2])]
    for index in range(1, first[0]):
        info = select_slot(port, index)
        if info is None:
            break
        slots.append((info[1], info[2]))
    return slots


def read_table(port: PosixSerial) -> dict | None:
    """The bootloader's slot table, or None for a bootloader without one (it answers UnknownCommand)."""
    try:
        status, payload = send_command(port, CMD_TABLE, 1, b"\x01")
    except (TimeoutError, RuntimeError):
        time.sleep(0.2)  # a late reply must not be taken for the answer to the next command
        port.flush_input()
        return None
    if status != 0 or len(payload) < 8:
        return None
    active, fallback, count, _, seq = struct.unpack_from("<BBBBI", payload, 0)
    without_versions = 8 + 28 * count
    if len(payload) == without_versions + 4 * count + 4:
        *versions, min_version = struct.unpack_from(f"<{count + 1}I", payload, without_versions)
    elif len(payload) == without_versions:  # a bootloader from before the versions
        versions, min_version = [None] * count, None
    else:
        return None
    slots = []
    for i in range(count):
        state, boots, _, _, offset, size, image_size, image_crc, link_base, build_id = struct.unpack_from(
            "<BBBBIIIIII", payload, 8 + 28 * i
        )
        slots.append(
            {
                "state": SLOT_STATES[state] if state < len(SLOT_STATES) else f"?{state}",
                "boots_left": boots,
                "base": 0x10000000 + offset,
                "size": size,
                "image_size": image_size,
                "image_crc": image_crc,
                "link_base": link_base,
                "build_id": build_id,
                "version": versions[i],
            }
        )
    return {"active": active, "fallback": fallback, "seq": seq, "slots": slots, "min_version": min_version}


def state_text(slot: dict) -> str:
    """The state, coloured: trial in yellow, confirmed in green, empty and bad as they are."""
    state = slot["state"]
    if state == "trial":
        return log.paint("trial", "yellow") + log.dim(f" ({slot['boots_left']} left)")
    return log.paint(state, {"confirmed": "green", "bad": "red", "empty": "dim"}.get(state, "bold"))


def print_table(table: dict) -> None:
    rows = []
    for i, slot in enumerate(table["slots"]):
        role = " ".join(
            word for word, which in (("active", table["active"]), ("fallback", table["fallback"])) if which == i
        )
        image = (
            f"{slot['image_size']} B  " + log.value(f"crc 0x{slot['image_crc']:08x}")
            + (f"  version {slot['version']}" if slot["version"] or table["min_version"] else "")
            if slot["image_size"]
            else ""
        )
        rows.append(
            [
                log.bold(f"> {slot_name(i)}") if i == table["active"] else f"  {slot_name(i)}",
                log.value(f"0x{slot['base']:08x}"),
                f"{slot['size'] // 1024} KB",
                state_text(slot),
                image,
                log.bold(role) if i == table["active"] else role,
            ]
        )
    log.note("\n" + log.bold("Slot table") + log.dim(f" (record #{table['seq']})") + "\n")
    log.table(["SLOT", "ADDRESS", "SIZE", "STATE", "IMAGE", "ROLE"], rows, marker_width=0)
    if table["min_version"]:
        log.note(f"\nHighest confirmed version: {table['min_version']}")


def slot_letter(value: str) -> int:
    return SLOT_NAMES.lower().index(value.lower())


def inactive_slot(table: dict | None, wanted: str | None) -> int:
    """Where a relocatable image goes: --slot if given, otherwise the slot that is not running (the active one when
    nothing runs there yet, e.g. a fresh device)."""
    if table is None:
        raise ToolError("a relocatable .rpimg needs a bootloader with a slot table", "reflash the bootloader")
    if wanted:
        index = slot_letter(wanted)
        if index >= len(table["slots"]):
            raise ToolError(f"there is no slot {wanted.upper()}")
        return index
    active = table["active"]
    if table["slots"][active]["state"] in ("trial", "confirmed"):
        others = [i for i in range(len(table["slots"])) if i != active]
        if not others:
            raise ToolError("there is no second slot to install into")
        return others[0]
    return active


def choose_slot(
    port: PosixSerial, image: bytes, wanted: str | None, fallback: tuple[int, int]
) -> tuple[int, int, str, int]:
    """Targets the slot the image was linked for, found from its reset vector (apps run in place from flash, so an
    image only works in the slot it was linked at). Returns (base, size, label). `wanted` ("a"/"b") only checks that
    the image really belongs there."""
    slots = list_slots(port)
    if not slots:
        if wanted is not None:
            raise ToolError("--slot needs a bootloader with application slots", "reflash the bootloader")
        return fallback[0], fallback[1], "", -1
    if len(image) < 8:
        raise ToolError("the binary is too small to hold a vector table")
    reset = struct.unpack_from("<I", image, 4)[0] & ~1
    found = next((i for i, (base, size) in enumerate(slots) if base <= reset < base + size), None)
    ranges = ", ".join(f"{slot_name(i)} 0x{base:08x}..0x{base + size - 1:08x}" for i, (base, size) in enumerate(slots))
    if found is None:
        raise ToolError(f"the image's reset vector 0x{reset:08x} is in no slot ({ranges})", "was it linked for a slot? build the <Name>App and <Name>AppB targets")
    if wanted is not None and slot_name(found).lower() != wanted:
        raise RuntimeError(
            f"The image is linked for slot {slot_name(found)} (reset vector 0x{reset:08x}), not slot {wanted.upper()}"
        )
    select_slot(port, found)
    return slots[found][0], slots[found][1], slot_name(found), found
