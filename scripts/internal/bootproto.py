"""The host end of the bootloader protocol (libs/rp2040/include/rp2040/boot/UartBootProtocol.hpp).

  Frame: [0x52, 0x50, cmd_or_status(u8), seq(u8), len(u16_le), payload(len), crc32(u32_le)]
  CRC32: standard IEEE 802.3 (zlib.crc32) over [cmd_or_status, seq, len_lo, len_hi, payload...].
"""

import struct
import time
import zlib

from serialport import PosixSerial
from ui import ToolError, log

MAGIC = b"\x52\x50"  # "RP"

CMD_PING = 0x01
CMD_ERASE = 0x02
CMD_WRITE = 0x03
CMD_VERIFY = 0x04
CMD_BOOT = 0x05
CMD_BOOTSEL = 0x06
CMD_FAULT = 0x07
CMD_SLOT = 0x08
CMD_TABLE = 0x09
CMD_ACTIVATE = 0x0A
CMD_CONFIRM = 0x0B
CMD_ROLLBACK = 0x0C
CMD_RELOCS = 0x0D
CMD_SIGNED_BEGIN = 0x0E
CMD_SIGNATURE = 0x0F

STATUS_NAMES = {
    0x00: "Ok",
    0x01: "BadCrc",
    0x02: "UnknownCommand",
    0x03: "InvalidLength",
    0x04: "InvalidAlignment",
    0x05: "OutOfBounds",
    0x06: "FlashFailed",
    0x07: "CrcMismatch",
    0x08: "InvalidApp",
    0x09: "SlotBusy",
    0x0A: "BadState",
    0x0B: "NoFallback",
    0x0C: "TableFailed",
    0x0D: "NotSigned",
    0x0E: "BadSignature",
    0x0F: "TooOld",
}

STATUS_HINTS = {
    0x09: "that slot is the running image (or the only way back from a trial); add --force to overwrite it anyway",
    0x0A: "the slot is not in a state that allows this (see ./scripts/slot status)",
    0x0B: "there is no confirmed slot to go back to (see ./scripts/slot status)",
    0x0C: "the bootloader could not write its slot table (flash fault?); power-cycle and retry",
    0x0D: "this bootloader only installs signed images: build one with rpimg build --key (or the install was out of order)",
    0x0E: "the signature is not valid for the key built into this bootloader (wrong key id, or the file was changed)",
    0x0F: "a newer version has been confirmed on this board (see ./scripts/slot status): build with a higher --app-version",
}


def encode_frame(cmd: int, seq: int, payload: bytes = b"") -> bytes:
    body = struct.pack("<BBH", cmd, seq & 0xFF, len(payload)) + payload
    crc = zlib.crc32(body) & 0xFFFFFFFF
    return MAGIC + body + struct.pack("<I", crc)


def read_response(port: PosixSerial, expected_seq: int, timeout: float = 2.0) -> tuple[int, bytes]:
    deadline = time.monotonic() + timeout
    # Synchronize to MAGIC ("RP").
    matched = 0
    while matched < 2:
        rem = deadline - time.monotonic()
        if rem <= 0:
            raise TimeoutError("Timed out waiting for bootloader frame magic")
        b = port.read_exact(1, rem)[0]
        if matched == 0:
            matched = 1 if b == MAGIC[0] else 0
        else:
            if b == MAGIC[1]:
                matched = 2
            elif b == MAGIC[0]:
                matched = 1
            else:
                matched = 0

    header = port.read_exact(4, max(0.05, deadline - time.monotonic()))
    status, seq, length = struct.unpack("<BBH", header)
    rest = port.read_exact(length + 4, max(0.05, deadline - time.monotonic()))
    payload, crc_bytes = rest[:length], rest[length:]
    (rx_crc,) = struct.unpack("<I", crc_bytes)
    calc_crc = zlib.crc32(header + payload) & 0xFFFFFFFF
    if rx_crc != calc_crc:
        raise RuntimeError(f"Response CRC mismatch: got 0x{rx_crc:08x}, expected 0x{calc_crc:08x}")
    if seq != (expected_seq & 0xFF):
        raise RuntimeError(f"Response sequence mismatch: got {seq}, expected {expected_seq & 0xFF}")
    return status, payload


def send_command(port: PosixSerial, cmd: int, seq: int, payload: bytes = b"", timeout: float = 2.0) -> tuple[int, bytes]:
    port.write_all(encode_frame(cmd, seq, payload))
    return read_response(port, seq, timeout=timeout)


def check_ok(status: int, action: str) -> None:
    if status != 0:
        name = STATUS_NAMES.get(status, f"0x{status:02x}")
        raise ToolError(
            f"{action} failed: the bootloader returned {name} (0x{status:02x})", STATUS_HINTS.get(status, "")
        )


def try_ping(port: PosixSerial, timeout: float = 0.25) -> tuple[int, int, int, int, int] | None:
    """One PING: (protocol version, app base, app max, page size, sector size), or None if no bootloader answered."""
    port.flush_input()
    try:
        status, payload = send_command(port, CMD_PING, 0, b"", timeout=timeout)
    except (TimeoutError, RuntimeError):
        return None
    if status != 0 or len(payload) != 20:
        return None
    return struct.unpack("<IIIII", payload)


def sync_ping(port: PosixSerial, wait: bool, timeout_s: float, step=None) -> tuple[int, int, int, int, int]:
    deadline = time.monotonic() + (timeout_s if wait else 2.5)
    seq = 0
    printed_wait = False
    while True:
        port.flush_input()
        try:
            status, payload = send_command(port, CMD_PING, seq, b"", timeout=0.25)
            check_ok(status, "PING")
            if len(payload) != 20:
                raise RuntimeError(f"Unexpected PING payload length: {len(payload)}")
            return struct.unpack("<IIIII", payload)
        except TimeoutError:
            seq = (seq + 1) & 0xFF
            if time.monotonic() >= deadline:
                raise ToolError(
                    "no answer from the RP2040 UART bootloader",
                    "reset or power-cycle the Pico (or pull GP14 low) and retry with --wait",
                )
            if not printed_wait and step is not None:
                step.update("waiting for the bootloader (reset or power-cycle the Pico)")
                printed_wait = True


FAULT_REGISTERS = ("r0", "r1", "r2", "r3", "r12", "lr", "pc", "xpsr", "sp")
BAD_VALUE_TAG = 0xBADF1E1D  # rp2040/AtomicOps.hpp
PIN_CLAIMED_TAG = 0xBAD91091
BAD_VALUE_OPS = {1: "write", 2: "modify", 3: "shifted"}


def describe_stop(regs: dict[str, int]) -> str | None:
    """What was wrong, if the firmware stopped itself: a value that did not fit its bitfield, or a GPIO claimed twice (as
    rp2040/boot/FaultReport.hpp says)."""
    if regs["r0"] == PIN_CLAIMED_TAG and regs["r1"] < 30:
        return f"GP{regs['r1']} was claimed at 0x{regs['r2']:08x} while it already had an owner"
    op, offset, width = regs["r2"] & 0xFF, regs["r2"] >> 8 & 0xFF, regs["r2"] >> 16 & 0xFF
    if regs["r0"] != BAD_VALUE_TAG or op not in BAD_VALUE_OPS or width == 0 or offset + width > 32:
        return None
    field = f"value {regs['r3']} does not fit bits {offset + width - 1}:{offset}"
    if BAD_VALUE_OPS[op] == "shifted":
        return f"{field} (shifted(): register unknown)"
    return f"{field} of register 0x{regs['r1']:08x} ({BAD_VALUE_OPS[op]})"


def report_last_fault(port: PosixSerial, app_base: int) -> None:
    """Prints the HardFault the previous app ended in, if the bootloader has one (older bootloaders do not know the
    command and are ignored)."""
    try:
        status, payload = send_command(port, CMD_FAULT, 1, b"")
    except (TimeoutError, RuntimeError):
        # A late reply must not be mistaken for the answer to the next command: let it arrive, then drop it.
        time.sleep(0.2)
        port.flush_input()
        return
    if status != 0 or len(payload) != 4 * len(FAULT_REGISTERS):
        return
    regs = dict(zip(FAULT_REGISTERS, struct.unpack("<9I", payload)))
    bootloader = regs["pc"] < app_base
    who = "the bootloader itself" if bootloader else "the previous application"
    image = "bootloader" if bootloader else "app"
    reason = describe_stop(regs)
    if regs["r0"] == PIN_CLAIMED_TAG and reason:
        addresses = f"0x{regs['r2']:08x}"
    elif reason:  # may be caught in the register's own write() or modify(), with the caller in lr
        addresses = f"0x{regs['pc']:08x} 0x{regs['lr']:08x}"
    else:
        addresses = f"0x{regs['pc']:08x}"
    log.warn(
        f"Fault      {who} ended in a HardFault (the board was rebooted)",
        lines=[
            *([reason] if reason else []),
            f"pc=0x{regs['pc']:08x} lr=0x{regs['lr']:08x} sp=0x{regs['sp']:08x} xpsr=0x{regs['xpsr']:08x}",
            " ".join(f"{name}=0x{regs[name]:08x}" for name in ("r0", "r1", "r2", "r3", "r12")),
            f"find the line: arm-none-eabi-addr2line -f -e <{image}>.elf {addresses}",
        ],
    )
