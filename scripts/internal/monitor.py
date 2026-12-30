"""Opening a serial monitor on the board, once the app that was just started has its port up."""

import os
import shutil
import signal
import subprocess
import time

import wsl_usb
from ui import ToolError, log

BOOT_WINDOW_S = 3.0  # the bootloader may hold the board this long after a reset; allowed on top of --timeout
RENUMBERED_PORT_S = 5.0  # how long an attached device without a serial number may take to come back on the same port
BOOTLOADER_STAYED_HINT = (
    "the new image may not have been accepted or has nothing to boot: check `scripts/slot status`\n"
    "GP14 held low, or another program that opened the bootloader's port, also keeps it there"
)


def tio_quiet() -> list[str]:
    """The option that keeps tio's own timestamped lines out of the board's output, where this tio has it."""
    help_text = subprocess.run(["tio", "--help"], capture_output=True, text=True, check=False).stdout
    return ["--mute"] if "--mute" in help_text else []


def run_tio(command: list[str]) -> None:
    """Runs tio as a child, not in place of this script: muted, it says nothing when it fails, so that is said here."""
    log.note(log.dim("ctrl-t q quits tio"))
    # A ctrl-C before tio has the terminal raw must not end this script and leave tio behind. A handler (unlike SIG_IGN)
    # is not inherited by the child.
    previous = signal.signal(signal.SIGINT, lambda *_: None)
    try:
        status = subprocess.run(command, check=False).returncode
    finally:
        signal.signal(signal.SIGINT, previous)
    if status != 0:
        raise ToolError(
            f"tio stopped (exit {status})",
            "is the port open in another monitor, or did the board or adapter go away?",
        )


def launch_monitor(tty: str, baud: int) -> None:
    # A fresh tty has ECHO on, so the kernel bounces whatever the board prints before the monitor switches the port to
    # raw mode straight back at the board (it then reads its own banner as keystrokes). Make it raw first.
    if shutil.which("stty"):
        subprocess.run(["stty", "-F", tty, "raw", "-echo"], check=False)
    if shutil.which("tio"):
        run_tio(["tio", "--no-reconnect", *tio_quiet(), "-b", str(baud), tty])
        return
    if shutil.which("picocom"):
        os.execvp("picocom", ["picocom", "-b", str(baud), tty])
    if shutil.which("minicom"):
        os.execvp("minicom", ["minicom", "-b", str(baud), "-D", tty])
    if shutil.which("screen"):
        os.execvp("screen", ["screen", tty, str(baud)])
    raise ToolError(
        "no serial monitor (tio, picocom, minicom or screen) is installed",
        f"install one with: sudo apt install tio\nor read the raw output with: cat {tty}",
    )


def missing_app_error(on_socket: list[wsl_usb.UsbDevice]) -> ToolError:
    """Why no app showed up, from what Windows lists on the board's USB socket."""
    if any(d.is_consulate_bootloader for d in on_socket):
        return ToolError(
            "the app's USB serial port did not show up on Windows: the bootloader (cafe:1011) is still running",
            BOOTLOADER_STAYED_HINT,
        )
    if any(d.is_bootsel for d in on_socket):
        return ToolError(
            "the app's USB serial port did not show up on Windows: the board is in BOOTSEL mode",
            "reset it without holding BOOTSEL; if it comes back, flash the bootloader's .uf2 again",
        )
    return ToolError("the app's USB serial port did not show up on Windows", "does the new app have USB serial?")


def no_port_error() -> ToolError:
    return ToolError("the app attached, but its serial port did not appear in WSL", "check `dmesg | tail` in WSL")


def attach_app(busid: str | None, port_path: str | None, deadline: float, no_uac: bool, step) -> str:
    """Attaches the app that the board on `busid` starts to WSL (Windows sees it as a new device) and returns its port.

    What Windows lists can be out of date right after the reset, so nothing is trusted until the port in WSL agrees."""
    usbipd = wsl_usb.find_usbipd()
    attached_since = None
    while True:
        dev = wsl_usb.wait_for_device(usbipd, busid, None, 0.0, quiet=True, skip_bootloader=True)
        now = time.monotonic()
        if dev is None:
            if now >= deadline:
                raise missing_app_error([d for d in wsl_usb.list_devices(usbipd) if busid in (None, d.busid)])
            attached_since = None
            time.sleep(0.5)
            continue
        if dev.attached:
            # Either usbipd's auto-attach is bringing the app in, or this is the old app, which is about to go. Its port
            # may have a new number; without a serial number that could also be the port of an identical board, so then
            # it only counts after a while, and if there is just one.
            attached_since = attached_since or now
            ports = wsl_usb.ports_of(dev)
            if not dev.serial and port_path in ports:
                ports = [port_path]
            elif not dev.serial and (now < attached_since + RENUMBERED_PORT_S or len(ports) > 1):
                ports = []
            if ports:
                wsl_usb.check_access(ports[0])
                return ports[0]
            if now >= deadline:
                raise no_port_error()
            time.sleep(0.2)
            continue
        attached_since = None
        try:
            tty = wsl_usb.attach_device(usbipd, dev, allow_uac=not no_uac)
        except ToolError:
            if time.monotonic() >= deadline:
                raise
            step.update("the device changed while attaching; trying again")
            time.sleep(1.0)
            continue
        # The board may have moved on between the listing and the attach. Opening the bootloader's port would keep it
        # there.
        if tty and wsl_usb.is_port_of(tty, dev):
            return tty
        if time.monotonic() >= deadline:
            if tty and wsl_usb.is_bootloader_port(tty):
                raise ToolError(f"{tty} is still the bootloader (cafe:1011), not the app", BOOTLOADER_STAYED_HINT)
            raise no_port_error()
        time.sleep(0.2)


def monitor_after_reset(
    port_path: str | None,
    *,
    baud: int,
    timeout: float,
    attach: bool = False,
    busid: str | None = None,
    no_uac: bool = False,
    uart: bool = False,
) -> None:
    """Waits for the board to restart into the app, finds the app's port and hands the terminal to a monitor.

    The bootloader may hold the board for a few seconds first. It has a USB ID of its own (docs/usb-ids.md), so its port
    is passed over rather than waited out.

    With `attach` (WSL2) the app enumerates as a new USB device, so Windows has to hand it to WSL again; `busid` says
    which USB socket the board is in, so that no other device is taken for it. `uart` says that `port_path` is a
    USB-serial adapter on the app's UART: it stays, and is watched instead of the app's own USB port."""
    with log.phase("Reset", "the board restarts") as step:
        if port_path and not uart and not wsl_usb.wait_until_gone(port_path, 5.0):
            step.warn(
                f"{port_path} stayed: did the board restart? (for a USB-serial adapter, use --monitor-uart)", took=False
            )
        else:
            step.ok("the board restarted", took=False)

    timeout += BOOT_WINDOW_S
    with log.phase("Monitor", "waiting for the app's port") as step:
        if attach and not uart:
            tty = attach_app(busid, port_path, time.monotonic() + timeout, no_uac, step)
        else:
            tty = port_path
            if not tty or not wsl_usb.wait_until_present(tty, timeout, skip_bootloader=True):
                if tty and wsl_usb.is_bootloader_port(tty):
                    raise ToolError(f"{tty} is still the bootloader (cafe:1011), not the app", BOOTLOADER_STAYED_HINT)
                raise ToolError(
                    f"{tty} did not come back after the board restarted", "is the app running, and is this its port?"
                )
            wsl_usb.check_access(tty)
        step.ok(f"{log.value(tty)} @ {baud} ", took=False)
    launch_monitor(tty, baud)
