"""Flashing over SWD with OpenOCD and a CMSIS-DAP probe (Raspberry Pi Debug Probe, or a Pico running debugprobe).

SWD writes flash directly: no bootloader, no slot table, no signature check. An .elf is programmed as it is; OpenOCD
cannot read a .uf2, so that is unpacked into one raw binary per contiguous run of blocks. It erases 64 KB at a time, so
writing the bootloader empties the slot table as well.
"""

import contextlib
import os
import shutil
import struct
import subprocess
import tempfile
import time
import types
from pathlib import Path

import ui
import wsl_usb
from ui import ToolError, log

UF2_MAGIC0, UF2_MAGIC1, UF2_MAGIC_END = 0x0A324655, 0x9E5D5157, 0x0AB16F30
UF2_NOT_MAIN_FLASH = 0x00000001
UF2_HAS_FAMILY = 0x00002000
UF2_FAMILY_RP2040 = 0xE48BFF56

FLASH_BASE = 0x10000000
FLASH_END = 0x11000000
FIRST_SLOT = 0x10010000  # as in libs/rp2040/include/rp2040/boot/Layout.hpp: below it are the bootloader and the table
DEFAULT_SPEED_KHZ = 5000
# The bootloader takes two resets within half a second as a wish for BOOTSEL: none follows another sooner than this.
RESET_GAP_S = 0.6
RESET_TIMEOUT_S = 30.0
PORT_APPEARS_S = 5.0  # how long the probe's serial port may take to show up after it was attached


def uf2_segments(raw: bytes) -> list[tuple[int, bytes]]:
    """The flash contents of a .uf2 as (address, bytes), contiguous blocks joined."""
    if not raw or len(raw) % 512:
        raise ValueError("not a .uf2: the size is not a multiple of 512 bytes")
    blocks = []
    for offset in range(0, len(raw), 512):
        magic0, magic1, flags, address, size, _, _, family = struct.unpack_from("<8I", raw, offset)
        (end,) = struct.unpack_from("<I", raw, offset + 508)
        if (magic0, magic1, end) != (UF2_MAGIC0, UF2_MAGIC1, UF2_MAGIC_END) or size > 476:
            raise ValueError(f"not a .uf2: bad block at byte {offset}")
        if flags & UF2_NOT_MAIN_FLASH:
            continue
        if flags & UF2_HAS_FAMILY and family != UF2_FAMILY_RP2040:
            raise ValueError(f"built for another chip (family 0x{family:08x}); only RP2040 is supported")
        blocks.append((address, raw[offset + 32 : offset + 32 + size]))
    segments: list[tuple[int, bytearray]] = []
    for address, data in sorted(blocks):
        if segments and segments[-1][0] + len(segments[-1][1]) == address:
            segments[-1][1].extend(data)
        else:
            segments.append((address, bytearray(data)))
    if not segments:
        raise ValueError("the .uf2 holds nothing to flash")
    return [(address, bytes(data)) for address, data in segments]


def elf_ranges(raw: bytes) -> list[tuple[int, int]]:
    """(address, length) of what a 32-bit little-endian ELF loads, by physical (flash) address."""
    if raw[:6] != b"\x7fELF\x01\x01":
        raise ValueError("not a 32-bit little-endian ELF file")
    try:
        (table,) = struct.unpack_from("<I", raw, 28)
        entry_size, count = struct.unpack_from("<HH", raw, 42)
        ranges = []
        for index in range(count):
            kind, _, _, physical, file_size = struct.unpack_from("<5I", raw, table + index * entry_size)
            if kind == 1 and file_size:  # PT_LOAD
                ranges.append((physical, file_size))
    except struct.error:
        raise ValueError("the ELF file is cut short") from None
    if not ranges:
        raise ValueError("the ELF file loads nothing")
    return ranges


def openocd_command(programs: list[str], speed_khz: int) -> list[str]:
    command = ["openocd", "-f", "interface/cmsis-dap.cfg", "-f", "target/rp2040.cfg", "-c", f"adapter speed {speed_khz}"]
    for program in programs:
        command += ["-c", program]
    return command + ["-c", "reset run", "-c", "shutdown"]


def tcl_path(path: Path) -> str:
    text = str(path.resolve())
    if any(char in text for char in "{}\\"):
        raise ToolError(f"OpenOCD cannot take this path: {text}", "move the file somewhere without braces or backslashes")
    return "{" + text + "}"


def attach_probe(args) -> None:
    """WSL2: attaches the debug probe (not the board being flashed) from Windows."""
    usbipd = wsl_usb.find_usbipd()
    probes = [f"{wsl_usb.RPI_VID}:{pid}" for pid in sorted(wsl_usb.DEBUG_PROBE_PIDS)]
    found = None
    for vidpid in probes:
        found = wsl_usb.wait_for_device(usbipd, None, vidpid, 0.0)
        if found:
            break
    if found is None and args.wait:
        found = wsl_usb.wait_for_device(usbipd, None, probes[-1], args.timeout)
    if found is None:
        raise ToolError("no debug probe found on Windows", "plug the probe in; it needs debugprobe firmware (2e8a:000c)")
    wsl_usb.attach_device(usbipd, found, allow_uac=not args.no_uac)


def failure_lines(output: str) -> str:
    lines = [line for line in output.splitlines() if line.strip()]
    errors = [line for line in lines if line.startswith("Error:") or "** Verify Failed **" in line]
    return "\n".join(errors or lines[-5:])


SILENT = types.SimpleNamespace(ok=lambda *a, **k: None, fail=lambda *a, **k: None)  # a step that prints nothing


def require_openocd() -> None:
    if shutil.which("openocd") is None:
        raise ToolError("openocd was not found", "install it: sudo apt install openocd (0.12 or newer)")


def probe_ports() -> list[str]:
    """The serial ports (the UART bridge) of the debug probes WSL or Linux has."""
    found = []
    for port in sorted(wsl_usb.serial_ports()):
        vid, pid = wsl_usb.port_usb_id(port) or ("", "")
        if vid == wsl_usb.RPI_VID and pid in wsl_usb.DEBUG_PROBE_PIDS:
            found.append(port)
    return found


def probe_port(timeout_s: float) -> str:
    """The serial port of the one debug probe there is."""
    deadline = time.monotonic() + timeout_s
    while True:
        ports = probe_ports()
        if len(ports) == 1:
            wsl_usb.check_access(ports[0])
            return ports[0]
        if ports:
            raise ToolError("several debug probes have a serial port", f"give the port: one of {', '.join(ports)}")
        if time.monotonic() >= deadline:
            raise ToolError("no debug probe serial port", "plug the probe in (WSL2: pass --attach), or give the port")
        time.sleep(0.2)


def console_port(timeout_s: float) -> str:
    """The port to monitor when none is named: the board's own USB port, else the debug probe's UART."""
    deadline = time.monotonic() + timeout_s
    while True:
        # The bootloader's port is left alone: opening it would keep the board there.
        ports = [p for p in sorted(wsl_usb.serial_ports()) if wsl_usb.is_board_port(p) and not wsl_usb.is_bootloader_port(p)]
        ports = ports or probe_ports()
        if len(ports) == 1:
            wsl_usb.check_access(ports[0])
            return ports[0]
        if ports:
            raise ToolError("several ports could be the board's", f"give one of {', '.join(ports)}")
        if time.monotonic() >= deadline:
            raise ToolError("no board or debug probe port found", "plug one in (WSL2: pass --attach), or give the port")
        time.sleep(0.2)


def reset_board(args, quiet: bool = False) -> None:
    """Restarts the board through the probe. The bootloader then listens for a few seconds before it starts the app."""
    require_openocd()
    speed = getattr(args, "swd_speed", DEFAULT_SPEED_KHZ)
    command = openocd_command(["init"], speed)
    log.debug(" ".join(command))
    with (contextlib.nullcontext(SILENT) if quiet else log.phase("Reset", "over SWD")) as step:
        try:
            result = subprocess.run(command, capture_output=True, text=True, check=False, timeout=RESET_TIMEOUT_S)
        except subprocess.TimeoutExpired:
            step.fail("no answer")
            raise ToolError(
                f"openocd did not finish within {RESET_TIMEOUT_S:.0f} s",
                "replug or re-attach the probe (--attach), or try a lower --swd-speed",
            ) from None
        output = result.stdout + result.stderr
        for line in output.splitlines():
            log.debug(line)
        if result.returncode != 0:
            step.fail("failed")
            raise ToolError(
                f"openocd failed (exit {result.returncode})\n" + failure_lines(output),
                "check the probe is attached (--attach), the SWCLK / SWDIO / GND wiring and the target's power",
            )
        time.sleep(RESET_GAP_S)
        step.ok("the board restarted", took=False)


def reset_through_probe(args, port: str | None) -> str:
    """--reset: restarts the board over SWD and returns the port to talk to it on: the one given, else the probe's UART."""
    if port and wsl_usb.is_board_port(port):
        raise ToolError(
            f"--reset works over a UART, and {port} is the board's own USB port, which a reset takes away",
            "leave the port out to use the debug probe's, or give a USB-serial adapter's",
        )
    require_openocd()
    if port and not args.attach and not os.path.exists(port):
        raise ToolError(f"{port} does not exist", "leave the port out to use the debug probe's")
    if args.attach:
        attach_probe(args)
    port = port or probe_port(PORT_APPEARS_S if args.attach else 0.0)
    reset_board(args)
    return port


def flash(path: Path, args) -> None:
    raw = path.read_bytes()
    is_uf2 = path.suffix.lower() == ".uf2"
    try:
        if is_uf2:
            segments = uf2_segments(raw)
            ranges = [(address, len(data)) for address, data in segments]
        else:
            ranges = elf_ranges(raw)
    except ValueError as exc:
        raise ToolError(f"{path}: {exc}", "build it with ./scripts/build --baremetal") from None
    if any(address < FLASH_BASE or address + length > FLASH_END for address, length in ranges):
        raise ToolError(f"{path} does not load into flash only", "flash a flash-linked build, not a RAM one")
    require_openocd()

    if args.attach:
        attach_probe(args)

    log.heading("flash", path.name)
    start = min(address for address, _ in ranges)
    size = sum(length for _, length in ranges)
    if start >= FIRST_SLOT:
        log.warn(
            "SWD does not update the slot table: the bootloader boots this only if its slot is already the confirmed one",
            "to install an app, flash its .rpimg over serial instead",
        )
    with tempfile.TemporaryDirectory() as scratch:
        if is_uf2:
            programs = []
            for index, (address, data) in enumerate(segments):
                part = Path(scratch) / f"segment{index}.bin"
                part.write_bytes(data)
                programs.append(f"program {tcl_path(part)} verify 0x{address:08x}")
        else:
            programs = [f"program {tcl_path(path)} verify"]
        step = log.phase("SWD", f"{ui.format_size(size)} at 0x{start:08x}")
        command = openocd_command(programs, args.swd_speed)
        log.debug(" ".join(command))
        result = subprocess.run(command, capture_output=True, text=True, check=False)
        output = result.stdout + result.stderr
        for line in output.splitlines():
            log.debug(line)
        if result.returncode != 0:
            step.fail("failed")
            raise ToolError(
                f"openocd failed (exit {result.returncode})\n" + failure_lines(output),
                "check the probe is attached (--attach) and readable, the SWCLK / SWDIO / GND wiring and the target's "
                "power; try --swd-speed 1000, and -v for all of OpenOCD's output",
            )
        time.sleep(RESET_GAP_S)  # a `flash --reset` right after this must not count as the second tap for BOOTSEL
        step.ok(f"{ui.format_size(size)} written and verified")
    log.done(log.bold("Done") + ". The board was reset.")
