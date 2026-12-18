"""Flashing a .uf2 to a Pico in BOOTSEL mode from WSL2, by copying through Windows PowerShell."""

import os
import re
import shutil
import subprocess
import time
from pathlib import Path

import ui
from ui import ToolError, log

BOOTSEL_LABELS = ("RPI-RP2", "RP2350")
POWERSHELL_FALLBACK = "/mnt/c/Windows/System32/WindowsPowerShell/v1.0/powershell.exe"


def find_powershell() -> str | None:
    ps = shutil.which("powershell.exe")
    if ps:
        return ps
    if os.path.isfile(POWERSHELL_FALLBACK):
        return POWERSHELL_FALLBACK
    return None


def detect_pico_drive() -> tuple[str, str] | None:
    """Ask Windows for the drive letter of a mounted RPI-RP2 or RP2350 volume."""
    ps = find_powershell()
    if not ps:
        return None

    ps_script = (
        "Get-Volume | Where-Object { $_.FileSystemLabel -in @('RPI-RP2','RP2350') -and $_.DriveLetter } "
        "| Select-Object -First 1 | ForEach-Object { \"$($_.DriveLetter):$($_.FileSystemLabel)\" }"
    )
    res = subprocess.run(
        [ps, "-NoProfile", "-NonInteractive", "-Command", ps_script],
        capture_output=True,
        text=True,
        check=False,
    )
    if res.returncode != 0:
        return None

    output = res.stdout.strip()
    if not output:
        return None

    match = re.fullmatch(r"([A-Za-z]):(.+)", output)
    if not match:
        return None
    return match.group(1).upper(), match.group(2).strip()


def normalize_drive(raw: str) -> str:
    cleaned = raw.strip().rstrip(":/\\").upper()
    if not re.fullmatch(r"[A-Z]", cleaned):
        raise ValueError(f"'{raw}' is not a Windows drive letter: use a single letter, e.g. --drive E or --drive E:")
    return cleaned


def wait_for_drive(explicit_drive: str | None, timeout_s: float) -> tuple[str, str]:
    deadline = time.monotonic() + timeout_s
    printed_wait = False

    while True:
        if explicit_drive:
            return explicit_drive, "specified"

        detected = detect_pico_drive()
        if detected:
            return detected

        if time.monotonic() >= deadline:
            break

        if not printed_wait:
            log.note(log.dim("waiting for a Pico in BOOTSEL mode (RPI-RP2 / RP2350)..."))
            printed_wait = True
        time.sleep(0.5)

    if find_powershell() is None:
        raise ToolError("powershell.exe was not found, so the drive letter cannot be detected", "pass it with --drive (e.g. --drive E)")
    raise ToolError(
        "no RPI-RP2 / RP2350 drive found",
        "hold BOOTSEL while plugging the Pico in, then try again (or pass --wait, or --drive <LETTER>)",
    )


def run_powershell(script: str, env_extra: dict[str, str]) -> subprocess.CompletedProcess[str]:
    """Run a PowerShell snippet; values are passed via environment variables so no quoting is needed."""
    ps = find_powershell()
    if not ps:
        raise ToolError("powershell.exe was not found", "is Windows PowerShell installed and on the PATH of WSL?")
    env = dict(os.environ)
    env.update(env_extra)
    # WSLENV forwards the listed variables from WSL into the Windows process.
    env["WSLENV"] = ":".join(filter(None, [env.get("WSLENV", ""), *env_extra.keys()]))
    return subprocess.run(
        [ps, "-NoProfile", "-NonInteractive", "-Command", script],
        capture_output=True,
        text=True,
        env=env,
        check=False,
    )


def flash(uf2_path: Path, drive_letter: str, force: bool) -> None:
    """Copies the .uf2 to the BOOTSEL drive through Windows PowerShell (no sudo, no mount): Bootloader (the INFO_UF2.TXT
    check), then Copy."""
    env = {"PICO_DRIVE": drive_letter, "UF2_SRC": subprocess.check_output(["wslpath", "-w", str(uf2_path)], text=True).strip()}

    info = run_powershell(
        "$p = $env:PICO_DRIVE + ':\\INFO_UF2.TXT'; "
        "if (Test-Path -LiteralPath $p) { Get-Content -LiteralPath $p -TotalCount 1; exit 0 } else { exit 3 }",
        env,
    )
    if info.returncode == 0:
        log.phase("Bootloader").ok(info.stdout.strip(), took=False)
    elif not force:
        raise ToolError(f"INFO_UF2.TXT is not on {drive_letter}:, so this does not look like a Pico", "pass --force to flash it anyway")

    step = log.phase("Copy", f"{uf2_path.name} ({ui.format_size(uf2_path.stat().st_size)}) via PowerShell")
    # The Pico reboots as soon as the last block lands, so Copy-Item can fail while the drive vanishes.
    # That is success; only a failure while the drive is still present is a real error.
    copy = run_powershell(
        "$ErrorActionPreference = 'Stop'; $dst = $env:PICO_DRIVE + ':\\'; "
        "try { Copy-Item -LiteralPath $env:UF2_SRC -Destination $dst -Force } "
        "catch { if (Test-Path -LiteralPath $dst) { Write-Error $_; exit 1 } }",
        env,
    )
    if copy.returncode != 0:
        step.fail("failed")
        raise ToolError("the PowerShell copy failed\n" + copy.stderr.strip())
    step.ok(f"{uf2_path.name} -> {log.value(drive_letter + ':')}")
    log.done(log.bold("Done") + ". The Pico reboots into the new firmware.")
