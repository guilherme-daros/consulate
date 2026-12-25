"""Opening a serial monitor on the board, once the app that was just started has its port up."""

import os
import shutil
import subprocess
import time

import wsl_usb
from ui import ToolError, log

BOOT_WINDOW_S = 3.0  # the bootloader may hold the board this long after a reset; allowed on top of --timeout
ATTACHED_PORT_S = 5.0  # how long a device that Windows lists as attached may take to have its port in WSL
BOOTLOADER_STAYED_HINT = (
    "the new image may not have been accepted or has nothing to boot: check `scripts/slot status`\n"
    "GP14 held low, or another program that opened the bootloader's port, also keeps it there"
)


def launch_monitor(tty: str, baud: int) -> None:
    # A fresh tty has ECHO on, so the kernel bounces whatever the board prints before the monitor switches the port to
    # raw mode straight back at the board (it then reads its own banner as keystrokes). Make it raw first.
    if shutil.which("stty"):
        subprocess.run(["stty", "-F", tty, "raw", "-echo"], check=False)
    if shutil.which("tio"):
        os.execvp("tio", ["tio", "--no-reconnect", "-b", str(baud), tty])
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


def attach_app(busid: str | None, port_path: str | None, deadline: float, no_uac: bool, step) -> str:
    """Attaches the app that the board on `busid` starts to WSL (Windows sees it as a new device) and returns its port.

    What Windows lists can be out of date right after the reset, so nothing is trusted until the port in WSL agrees."""
    usbipd = wsl_usb.find_usbipd()
    attached_since = None
    while True:
        dev = wsl_usb.wait_for_device(
            usbipd, busid, None, max(deadline - time.monotonic(), 0.0), quiet=True, skip_bootloader=True
        )
        now = time.monotonic()
        if dev is None:
            devices = wsl_usb.list_devices(usbipd)
            if any(d.is_consulate_bootloader and busid in (None, d.busid) for d in devices):
                raise ToolError(
                    "the app's USB serial port did not show up on Windows: the bootloader (cafe:1011) is still running",
                    BOOTLOADER_STAYED_HINT,
                )
            raise ToolError("the app's USB serial port did not show up on Windows", "does the new app have USB serial?")
        if dev.attached:
            # Either usbipd's auto-attach is bringing the app in, or this is the old app, which is about to go.
            if port_path and wsl_usb.port_usb_id(port_path) == (dev.vid, dev.pid) and os.path.exists(port_path):
                wsl_usb.check_access(port_path)
                return port_path
            attached_since = attached_since or now
            if now < min(attached_since + ATTACHED_PORT_S, deadline):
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
        if tty and wsl_usb.port_usb_id(tty) in (None, (dev.vid, dev.pid)) and os.path.exists(tty):
            return tty
        if time.monotonic() >= deadline:
            if tty and wsl_usb.is_bootloader_port(tty):
                raise ToolError(f"{tty} is still the bootloader (cafe:1011), not the app", BOOTLOADER_STAYED_HINT)
            raise ToolError("the app attached, but its serial port did not appear in WSL", "check `dmesg | tail` in WSL")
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
        if port_path and not uart:
            wsl_usb.wait_until_gone(port_path, 5.0)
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
        step.ok(f"{log.value(tty)} @ {baud} " + log.dim("(ctrl-t q quits tio)"), took=False)
    launch_monitor(tty, baud)
