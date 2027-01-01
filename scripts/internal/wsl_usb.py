"""WSL2 with usbipd-win: finding the Pico on Windows, sharing and attaching it to WSL, and waiting for device nodes."""

import glob
import json
import os
import re
import shutil
import subprocess
import time
from dataclasses import dataclass

from ui import ToolError, log

USBIPD_FALLBACK = "/mnt/c/Program Files/usbipd-win/usbipd.exe"
POWERSHELL_FALLBACK = "/mnt/c/Windows/System32/WindowsPowerShell/v1.0/powershell.exe"

# Consulate firmware enumerates as VID cafe (a development placeholder, see docs/usb-ids.md). The PID is a class
# bitmask under 0x1000: CDC 0x01, MSC 0x02, HID 0x04, MIDI 0x08, plus 0x10 for the UART bootloader. Keep in step with
# libs/rp2040/usb/include/rp2040/usb/UsbIds.hpp.
CONSULATE_VID = "cafe"
CONSULATE_PRODUCTS = {
    "1001": "Consulate serial",
    "1011": "Consulate bootloader",
    "1005": "Consulate serial + HID",
    "100b": "Consulate serial + MSC + MIDI",
}

CONSULATE_BOOTLOADER_PID = "1011"

# Raspberry Pi USB Vendor ID: the pico-sdk builds of the demos use it (2e8a:000a), and so does the BOOTSEL ROM.
RPI_VID = "2e8a"
BOOTSEL_PIDS = {"0003", "000f"}  # RP2040 / RP2350 BOOTSEL (mass storage: never a serial port)
DEBUG_PROBE_PIDS = {"0004", "000c"}  # picoprobe / Debug Probe: a USB-serial adapter, not the board being flashed


def run_usbipd(command: list[str]) -> subprocess.CompletedProcess:
    """Runs usbipd with its output captured: its `usbipd: info:` lines are chatter, shown with -v (and with a failure)."""
    res = subprocess.run(command, capture_output=True, text=True, check=False)
    for line in (res.stdout + res.stderr).splitlines():
        if line.strip():
            log.debug(line.strip())
    return res


def usbipd_complaint(res: subprocess.CompletedProcess) -> str:
    """What usbipd said when it failed: its error lines, without the info lines."""
    lines = [line.strip() for line in (res.stdout + res.stderr).splitlines() if line.strip()]
    errors = [line for line in lines if "error" in line.lower()]
    return "\n".join(errors or lines[-3:])


def usable_serial(serial: str) -> str:
    """A serial number in the form both sides can be compared in, or "" if it does not tell one device from another."""
    serial = serial.strip().lower().replace(" ", "_")  # Windows writes "_" for a space
    made_up = "&" in serial  # by Windows, for a device that has none
    return "" if made_up or not serial.strip("0") else serial  # all zeroes: our firmware could not read the flash ID


@dataclass
class UsbDevice:
    busid: str
    vid: str
    pid: str
    description: str
    shared: bool
    attached: bool
    serial: str = ""  # when Windows names the device by it (usbipd >= 4)

    @property
    def vidpid(self) -> str:
        return f"{self.vid}:{self.pid}"

    @property
    def is_bootsel(self) -> bool:
        return self.vid == RPI_VID and self.pid in BOOTSEL_PIDS

    @property
    def is_debug_probe(self) -> bool:
        return self.vid == RPI_VID and self.pid in DEBUG_PROBE_PIDS

    @property
    def is_serial_candidate(self) -> bool:
        """A Consulate product or a Raspberry Pi device that is not the BOOTSEL drive: the one to attach as a serial
        port. Other 0xCAFE devices (TinyUSB's examples and many hobby boards share it) do not count."""
        return self.consulate_product is not None or (self.vid == RPI_VID and not self.is_bootsel)

    @property
    def is_consulate_bootloader(self) -> bool:
        return self.vid == CONSULATE_VID and self.pid == CONSULATE_BOOTLOADER_PID

    @property
    def consulate_product(self) -> str | None:
        return CONSULATE_PRODUCTS.get(self.pid) if self.vid == CONSULATE_VID else None

    @property
    def state_label(self) -> str:
        if self.attached:
            return "Attached"
        if self.shared:
            return "Shared"
        return "Not shared"


def find_exe(name: str, fallback: str) -> str | None:
    found = shutil.which(name)
    if found:
        return found
    if os.path.isfile(fallback):
        return fallback
    return None


def find_usbipd() -> str:
    exe = find_exe("usbipd.exe", USBIPD_FALLBACK)
    if not exe:
        raise ToolError(
            "usbipd.exe was not found",
            "install usbipd-win on Windows (PowerShell as Admin):\n"
            "  winget install --interactive --exact dorssel.usbipd-win\n"
            "then open a new terminal and run this again",
        )
    return exe


def parse_usbipd_state(usbipd: str) -> list[UsbDevice] | None:
    """Query `usbipd state` (JSON, usbipd-win >= 4.0)."""
    res = subprocess.run([usbipd, "state"], capture_output=True, text=True, check=False)
    if res.returncode != 0 or not res.stdout.strip():
        return None
    try:
        data = json.loads(res.stdout)
    except json.JSONDecodeError:
        return None

    devices: list[UsbDevice] = []
    for entry in data.get("Devices", []):
        busid = entry.get("BusId")
        if not busid:
            continue  # Persisted-only (currently unplugged)
        instance_id = entry.get("InstanceId") or ""
        m = re.search(r"VID_([0-9A-Fa-f]{4})&PID_([0-9A-Fa-f]{4})", instance_id)
        vid = m.group(1).lower() if m else "0000"
        pid = m.group(2).lower() if m else "0000"
        devices.append(
            UsbDevice(
                busid=str(busid),
                vid=vid,
                pid=pid,
                description=str(entry.get("Description") or ""),
                shared=bool(entry.get("PersistedGuid")),
                attached=bool(entry.get("ClientIPAddress")),
                serial=usable_serial(instance_id.rpartition("\\")[2]),
            )
        )
    return devices


def parse_usbipd_list(usbipd: str) -> list[UsbDevice]:
    """Fallback text parser for `usbipd list` (usbipd-win 3.x/4.x)."""
    res = subprocess.run([usbipd, "list"], capture_output=True, text=True, check=False)
    if res.returncode != 0:
        raise ToolError(f"usbipd.exe list failed:\n{res.stderr.strip()}")

    devices: list[UsbDevice] = []
    in_connected = False
    row_re = re.compile(r"(\d+-\d+(?:\.\d+)*)\s+([0-9a-fA-F]{4}):([0-9a-fA-F]{4})\s+")
    for raw_line in res.stdout.splitlines():
        line = raw_line.strip()
        if line.startswith("Connected:"):
            in_connected = True
            continue
        if line.startswith("Persisted:"):
            break
        if not in_connected or not line or line.startswith("BUSID"):
            continue
        m = row_re.match(line)
        if not m:
            continue
        columns = re.split(r"\s{2,}", line[m.end() :], maxsplit=1)  # the description has single spaces in it
        if len(columns) != 2:
            continue
        state = columns[1].lower()
        attached = "attached" in state
        shared = attached or ("shared" in state and "not shared" not in state)
        devices.append(
            UsbDevice(
                busid=m.group(1),
                vid=m.group(2).lower(),
                pid=m.group(3).lower(),
                description=columns[0],
                shared=shared,
                attached=attached,
            )
        )
    return devices


def list_devices(usbipd: str) -> list[UsbDevice]:
    parsed = parse_usbipd_state(usbipd)
    if parsed is not None:
        return parsed
    return parse_usbipd_list(usbipd)


def select_device(
    devices: list[UsbDevice],
    busid: str | None,
    vidpid: str | None,
    skip_bootloader: bool = False,
) -> UsbDevice | None:
    """Picks the device to attach: `busid` or `vidpid` when given, else the best serial candidate. With
    `skip_bootloader` neither bootloader (Consulate's or the BOOTSEL ROM) is a candidate, not even by `busid`, nor is a
    device that Windows has not identified (0000, listed briefly while it enumerates): used after a flash, when the app
    is wanted."""
    if busid:
        for d in devices:
            not_the_app = d.is_consulate_bootloader or d.is_bootsel or d.is_debug_probe or d.vid == "0000"
            if d.busid == busid and not (skip_bootloader and not_the_app):
                return d
        return None

    if vidpid:
        target = vidpid.lower()
        for d in devices:
            if d.vidpid == target:
                return d
        return None

    # Default: a Consulate product (cafe) or a Raspberry Pi (2e8a) device that is NOT in BOOTSEL mass-storage mode.
    # Consulate firmware first, then devices whose description mentions Serial / COM / Pico.
    def rank(d: UsbDevice) -> tuple[bool, bool]:
        desc = d.description.lower()
        return (d.vid != CONSULATE_VID, not ("serial" in desc or "com" in desc or "pico" in desc))

    candidates = sorted(
        (d for d in devices
         if d.is_serial_candidate and not (skip_bootloader and (d.is_consulate_bootloader or d.is_debug_probe))),
        key=rank,
    )
    return candidates[0] if candidates else None


def bind_device(usbipd: str, busid: str, allow_uac: bool, step=None) -> None:
    if step is not None:
        step.update(f"sharing {busid} with WSL (once)")
    res = run_usbipd([usbipd, "bind", "--busid", busid])
    if res.returncode == 0:
        return

    if not allow_uac:
        raise ToolError(
            f"binding {busid} needs Windows Administrator privileges",
            f"run this once in an elevated Windows PowerShell:\n  usbipd bind --busid {busid}",
        )

    ps = find_exe("powershell.exe", POWERSHELL_FALLBACK)
    if not ps:
        raise ToolError(
            f"binding {busid} needs Administrator privileges, and powershell.exe was not found",
            f"run in an elevated Windows PowerShell: usbipd bind --busid {busid}",
        )

    if step is not None:
        step.update("asking Windows for permission (UAC), once")
    # Pass usbipd path via Windows format if needed, or rely on Windows PATH (`usbipd`).
    ps_cmd = (
        f"$p = Start-Process -FilePath 'usbipd' -ArgumentList 'bind','--busid','{busid}' "
        f"-Verb RunAs -Wait -PassThru; exit $p.ExitCode"
    )
    elev = run_usbipd([ps, "-NoProfile", "-Command", ps_cmd])
    if elev.returncode != 0:
        raise ToolError(
            f"the elevated bind failed (exit {elev.returncode})",
            f"try it by hand in an Admin PowerShell: usbipd bind --busid {busid}",
        )


def serial_ports() -> set[str]:
    return set(glob.glob("/dev/ttyACM*") + glob.glob("/dev/ttyUSB*"))


def ports_of(dev: UsbDevice) -> list[str]:
    """The serial ports in WSL that belong to `dev`: the same USB ID and, when both sides know it, serial number."""
    return sorted(port for port in serial_ports() if is_port_of(port, dev))


def wait_for_tty(before: set[str], dev: UsbDevice, timeout_s: float) -> str | None:
    """The port that `dev` got in WSL. One that was there `before` only counts, at the end, if the serial number says it
    is the device's."""
    deadline = time.monotonic() + timeout_s
    while True:
        added = sorted(serial_ports() - before)
        if added:
            return next((port for port in added if is_port_of(port, dev)), added[0])
        if time.monotonic() >= deadline:
            return next(iter(ports_of(dev)), None) if dev.serial else None
        time.sleep(0.2)


def wait_for_access(path: str, timeout_s: float = 2.0) -> bool:
    """A new device node is root-only until udev gives it to its group: give udev a moment before calling it denied."""
    deadline = time.monotonic() + timeout_s
    while not os.access(path, os.R_OK | os.W_OK):
        if time.monotonic() >= deadline:
            return False
        time.sleep(0.1)
    return True


def check_access(tty: str) -> None:
    if not wait_for_access(tty):
        log.warn(
            f"the current user cannot read and write {tty}",
            f"quick fix: sudo chmod a+rw {tty}\npermanent: sudo usermod -aG dialout $USER (then restart WSL)".replace("\n", "\n        "),
        )


def wait_for_device(
    usbipd: str,
    busid: str | None,
    vidpid: str | None,
    timeout_s: float,
    quiet: bool = False,
    skip_bootloader: bool = False,
) -> UsbDevice | None:
    """Polls usbipd until a matching device is listed (or `timeout_s` runs out; 0 means check once)."""
    deadline = time.monotonic() + timeout_s
    printed_wait = False
    while True:
        dev = select_device(list_devices(usbipd), busid, vidpid, skip_bootloader)
        if dev is not None or time.monotonic() >= deadline:
            return dev
        if not printed_wait and not quiet:
            log.note(log.dim("waiting for the Pico's USB serial device on Windows..."))
            printed_wait = True
        time.sleep(0.5)


def attach_device(usbipd: str, dev: UsbDevice, allow_uac: bool = True, tty_timeout_s: float = 8.0) -> str | None:
    """Binds (once) and attaches `dev` to WSL2 and returns its /dev/tty* node, or None if none appeared."""
    with log.phase("Attach", f"{dev.busid} to WSL2") as step:
        if not dev.shared:
            bind_device(usbipd, dev.busid, allow_uac=allow_uac, step=step)

        before_ttys = serial_ports()
        already_there = ports_of(dev) if dev.attached else []
        if len(already_there) > 1 and not dev.serial:
            raise ToolError(
                f"several boards like {dev.busid} are attached, and they have no serial number to tell them apart",
                f"give the port instead of --attach: one of {', '.join(already_there)}",
            )

        if not dev.attached:
            step.update(f"attaching {dev.busid}")
            res = run_usbipd([usbipd, "attach", "--wsl", "--busid", dev.busid])
            if res.returncode != 0:
                raise ToolError(
                    f"usbipd could not attach {dev.busid} (exit {res.returncode})\n" + usbipd_complaint(res),
                    "the device may have re-enumerated (the Pico restarting); try again",
                )

        tty = already_there[0] if already_there else wait_for_tty(before_ttys, dev, tty_timeout_s)
        if not tty:
            others = f" (there: {', '.join(sorted(serial_ports()))})" if serial_ports() else ""
            step.fail(f"attached, but no serial port of {dev.busid} appeared{others}")
            log.warn("check `dmesg | tail -n 20` and `lsusb` in WSL")
            return None
        already = " (was already attached)" if dev.attached else ""
        step.ok(f"{log.value(dev.busid)} -> {log.value(tty)} " + log.dim(f"({dev.description}){already}"), took=not dev.attached)
    check_access(tty)
    return tty


def wait_until_gone(path: str, timeout_s: float) -> bool:
    """Waits for a device node to disappear (the Pico resetting into the new app takes its serial port with it)."""
    deadline = time.monotonic() + timeout_s
    while os.path.exists(path):
        if time.monotonic() >= deadline:
            return False
        time.sleep(0.1)
    return True


def port_attributes(path: str, names: tuple[str, ...], sys_tty: str = "/sys/class/tty") -> tuple[str, ...] | None:
    """Attributes of the USB device behind a serial port, from sysfs; None if it is not one, or it is gone."""
    node = os.path.realpath(os.path.join(sys_tty, os.path.basename(os.path.realpath(path)), "device"))
    # The port hangs off an interface ("1-1:1.0"; ttyUSB one level further down) of the device ("1-1").
    while not re.fullmatch(r"\d+-\d+(\.\d+)*", os.path.basename(node)):
        if node == os.path.dirname(node):
            return None
        node = os.path.dirname(node)
    values = []
    try:
        for name in names:
            with open(os.path.join(node, name)) as attribute:
                values.append(attribute.read().strip().lower())
    except OSError:
        return None
    return tuple(values)


def port_usb_id(path: str) -> tuple[str, ...] | None:
    return port_attributes(path, ("idVendor", "idProduct"))


def port_serial(path: str) -> str:
    return usable_serial((port_attributes(path, ("serial",)) or ("",))[0])


def is_port_of(path: str, dev: UsbDevice) -> bool:
    if port_usb_id(path) != (dev.vid, dev.pid):
        return False
    # The last look is for a port that went away while its serial number was read.
    return (not dev.serial or port_serial(path) in ("", dev.serial)) and os.path.exists(path)


def is_bootloader_port(path: str) -> bool:
    return port_usb_id(path) == (CONSULATE_VID, CONSULATE_BOOTLOADER_PID)


def is_board_port(path: str) -> bool:
    """The Pico's own USB port, as opposed to a USB-serial adapter (a Debug Probe is one) wired to its UART."""
    vid, pid = port_usb_id(path) or ("", "")
    return (vid == RPI_VID and pid not in DEBUG_PROBE_PIDS) or (vid == CONSULATE_VID and pid in CONSULATE_PRODUCTS)


def is_app_port(path: str) -> bool:
    """The port is there and is not the bootloader's. The second look is for one that went away while its ID was read."""
    return os.path.exists(path) and not is_bootloader_port(path) and os.path.exists(path)


def wait_until_present(path: str, timeout_s: float, skip_bootloader: bool = False) -> bool:
    """Waits for a device node. With `skip_bootloader` the bootloader's port does not count, as in select_device()."""
    deadline = time.monotonic() + timeout_s
    while not (is_app_port(path) if skip_bootloader else os.path.exists(path)):
        if time.monotonic() >= deadline:
            return False
        time.sleep(0.1)
    return True


def add_link_arguments(parser) -> None:
    """The options every tool that talks to a board over serial shares."""
    parser.add_argument(
        "-a", "--attach", action="store_true",
        help="WSL2: first attach the Pico's USB serial port from Windows with usbipd-win (see attach-serial) and use it as the port.",
    )
    parser.add_argument("-w", "--wait", action="store_true", help="Wait up to --timeout seconds for the board to answer.")
    parser.add_argument("--timeout", type=float, default=30.0, help="Wait timeout in seconds (default: 30).")
    parser.add_argument("--no-uac", action="store_true", help="With --attach: no Windows UAC prompt for `usbipd bind`.")
    parser.add_argument("--baud", type=int, default=115200, help="UART / monitor baud rate (default: 115200).")
    parser.add_argument(
        "-r", "--reset", action="store_true",
        help="Restart the board over SWD with a debug probe first. Without a port, use the probe's UART; --attach then attaches the probe. For flash, watch that UART with --monitor-uart.",
    )


def attach_pico(args, missing_hint: str) -> tuple[str, str]:
    """--attach: finds the Pico on Windows (waiting for it with --wait), attaches it to WSL and returns (its bus ID, the
    /dev/tty node). The bus ID stays the same while the board is in the same USB socket, whatever it runs."""
    usbipd = find_usbipd()
    dev = wait_for_device(usbipd, None, None, args.timeout if args.wait else 0.0)
    if dev is None:
        raise ToolError("no Consulate or Raspberry Pi USB serial device found on Windows", missing_hint)
    log.debug(f"found {dev.busid} ({dev.vidpid}) [{dev.state_label}]: {dev.description}")
    tty = attach_device(usbipd, dev, allow_uac=not args.no_uac)
    if not tty:
        raise ToolError("the Pico attached, but no serial device node appeared", "check `dmesg | tail` and `lsusb` in WSL")
    return dev.busid, tty
