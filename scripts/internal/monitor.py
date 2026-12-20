"""Opening a serial monitor on the board, once the app that was just started has its port up."""

import os
import shutil
import subprocess
import time

import wsl_usb
from ui import ToolError, log

# The bootloader holds the board for about 3 s after a reset (it enumerates as the same USB device as the app), so
# attaching earlier would grab an entry that disappears when the app takes over.
BOOT_WINDOW_S = 4.5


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


def monitor_after_reset(
    port_path: str | None,
    *,
    baud: int,
    timeout: float,
    attach: bool = False,
    no_uac: bool = False,
    uart: bool = False,
    settle: float = 0.0,
) -> None:
    """Waits for the board to restart into the app, finds the app's port and hands the terminal to a monitor.

    With `attach` (WSL2) the app enumerates as a new USB device, so Windows has to hand it to WSL again; the attach is
    retried if the device re-enumerates under us. `uart` watches `port_path` itself (a USB-serial adapter on the app's
    UART) instead of the app's own USB port. `settle` waits out a bootloader that holds the board for a moment after a
    reset (BOOT_WINDOW_S) before looking for the app."""
    with log.phase("Reset", "the board restarts") as step:
        if port_path and not uart:
            wsl_usb.wait_until_gone(port_path, 5.0)
        if settle > 0:
            step.update(f"waiting {settle:.1f}s for the bootloader to start the new image")
            time.sleep(settle)
        step.ok("the new image is starting", took=False)

    deadline = time.monotonic() + timeout
    with log.phase("Monitor", "waiting for the app's port") as step:
        if attach and not uart:
            usbipd = wsl_usb.find_usbipd()
            while True:
                # The bootloader is still on the bus for a moment after the reset (its boot window): skip it, the app is
                # what we are waiting for.
                dev = wsl_usb.wait_for_device(
                    usbipd, None, None, max(deadline - time.monotonic(), 0.0), quiet=True, skip_bootloader=True
                )
                if dev is None:
                    if any(d.is_consulate_bootloader for d in wsl_usb.list_devices(usbipd)):
                        raise ToolError(
                            "the app's USB serial port did not show up on Windows: the bootloader (cafe:1011) is still "
                            "running",
                            "the new image may not have been accepted or has nothing to boot; check `scripts/slot status`",
                        )
                    raise ToolError(
                        "the app's USB serial port did not show up on Windows", "does the new app have USB serial?"
                    )
                try:
                    tty = wsl_usb.attach_device(usbipd, dev, allow_uac=not no_uac)
                except ToolError as exc:
                    if time.monotonic() >= deadline:
                        raise ToolError(str(exc), getattr(exc, "hint", ""))
                    step.update("the device changed while attaching; trying again")
                    time.sleep(1.0)
                    continue
                if tty:
                    break
                if time.monotonic() >= deadline:
                    raise ToolError(
                        "the app attached, but no serial device node appeared in WSL", "check `dmesg | tail` in WSL"
                    )
        else:
            tty = port_path
            if not tty or not wsl_usb.wait_until_present(tty, timeout):
                raise ToolError(f"{tty} did not come back after the board restarted", "is the app running, and is this its port?")
        step.ok(f"{log.value(tty)} @ {baud} " + log.dim("(ctrl-t q quits tio)"), took=False)
    launch_monitor(tty, baud)
