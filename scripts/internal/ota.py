"""The host end of the OTA receiver (libs/rp2040/include/rp2040/boot/OtaReceiver.hpp), as the OTA demo apps run it.

The device checks the signature itself with the key built into the app; this only frames the file: the header prefix, the
relocation offsets, the image in 512-byte pieces, then the signature. The image must be signed.
"""

import struct
import time

import netport
from ui import ToolError, log
import ui

CHUNK = 512  # the device's frame payload limit

# What the device answered (rp2040/boot/OtaReceiver.hpp), and what to do about it.
STATUS_NAMES = {
    0x00: ("Ok", ""),
    0x01: ("NoTable", "this app was not started by the bootloader: install it with flash first"),
    0x02: ("NoSlot", "there is no slot other than the running one"),
    0x03: ("SlotBusy", "the other slot is the only way back from a trial: confirm or roll back first"),
    0x04: ("BadHeader", "the file is not a signed .rpimg this device understands"),
    0x05: ("WrongKey", "the image is signed by a key this device does not trust: sign it with the matching private key"),
    0x06: ("TooLarge", "the image does not fit the slot"),
    0x07: ("BadRelocs", "the relocation list is damaged: rebuild the image"),
    0x08: ("BadState", "out of order, or the slot table changed during the update: try again"),
    0x09: ("TooMuchData", "more bytes than the header announced: rebuild the image"),
    0x0A: ("Incomplete", "the image ended early: rebuild it"),
    0x0B: ("FlashFailed", "an erase, write or read-back failed: try again, and check the board"),
    0x0C: ("TableFailed", "the slot table could not be written: try again"),
    0x0D: ("BadSignature", "the signature does not match the image: build with the private key that matches the key in the app"),
    0x0E: ("BadImage", "the image has no sane vector table: rebuild it"),
    0x0F: ("TooOld", "a newer version has been confirmed on this board: build with a higher --app-version"),
    0xF0: ("BadFrame", "the link is out of step: reconnect and try again"),
    0xF1: ("TooManyRelocs", "the image has more relocations than the app on the board can hold (kMaxRelocs in its Main.cpp)"),
    0xF2: ("BadOrder", "the link is out of step: reconnect and try again"),
}


def exchange(port, tag: str, payload: bytes = b"", timeout: float = 5.0) -> int:
    """Sends one frame and returns the device's one-byte reply."""
    port.write_all(struct.pack("<cH", tag.encode(), len(payload)) + payload)
    return port.read_exact(1, timeout)[0]


def expect_ok(port, what: str, tag: str, payload: bytes = b"", timeout: float = 5.0) -> None:
    try:
        status = exchange(port, tag, payload, timeout)
    except TimeoutError:
        raise ToolError(f"no reply from the board for {what}", port.NO_REPLY_HINT)
    check(status, what)


def check(status: int, what: str) -> None:
    if status != 0:
        name, hint = STATUS_NAMES.get(status, (f"status 0x{status:02x}", ""))
        raise ToolError(f"{what} was refused by the device: {name}", hint)


def probe(port, timeout: float = 0.5) -> bool:
    """Sends an 'abort' frame, which is harmless, and says whether an OtaApp answered it. A terminal that just opened the
    port, or a ping meant for the bootloader, may have left a half-sent frame behind; the device drops it after 200 ms."""
    port.flush_input()
    try:
        return exchange(port, "A", timeout=timeout) == 0
    except TimeoutError:
        return False


def wait_for_app(port, timeout: float, step) -> None:
    """Probes until an OtaApp answers; a failed try is followed by a short wait for the device to drop a half frame."""
    deadline = time.monotonic() + timeout
    while not probe(port):
        if time.monotonic() >= deadline:
            raise ToolError(
                "no answer from the board",
                "is it running OtaApp (output/OtaApp.rpimg), and is this its port? with --attach, add --wait",
            )
        step.update("waiting for OtaApp to answer")
        time.sleep(0.3)


def push(port, parsed, trial: bool) -> None:
    """Sends the image to the OtaApp that answered: Erase (header, relocations, start), Send, Signature."""
    header, relocs = parsed.header, parsed.relocs
    with log.phase("Erase", "the other slot") as step:
        expect_ok(port, "the header", "P", parsed.raw_header[:64])
        per_frame = CHUNK // 4
        for at in range(0, len(relocs), per_frame):
            piece = relocs[at : at + per_frame]
            expect_ok(port, "the relocation offsets", "R", struct.pack(f"<{len(piece)}I", *piece))
        expect_ok(port, "the start of the update", "S", timeout=30.0)  # erases the target slot: a few ms per sector
        step.ok(f"the other slot, for {ui.format_size(header.image_size)}")

    image = parsed.image
    with log.phase("Send") as step:
        started = time.monotonic()
        for at in range(0, len(image), CHUNK):
            expect_ok(port, f"the image at 0x{at:06x}", "W", image[at : at + CHUNK])
            step.progress(min(at + CHUNK, len(image)), len(image), log.value(ui.format_size(len(image))))
        speed = len(image) / max(time.monotonic() - started, 1e-3) / 1024.0
        step.ok(f"{log.value(ui.format_size(len(image)))}  {log.bar(1, 1)} 100%  " + log.dim(f"{speed:.1f} KB/s"))

    with log.phase("Signature", "checking on the device (a few seconds)") as step:
        payload = header.signature + bytes([1 if trial else 0])
        try:
            status = exchange(port, "F", payload, timeout=30.0)
        except (TimeoutError, netport.ConnectionLost):
            raise ToolError(
                "the board did not say whether it installed the image",
                "it may have, and be running it now: look at its console before trying again",
            ) from None
        check(status, "the signature")
        mode = " as a " + log.paint("trial", "yellow") if trial else ""
        step.ok(f"Ed25519, key {log.value(f'0x{header.key_id:08x}')}; installed{mode}")
