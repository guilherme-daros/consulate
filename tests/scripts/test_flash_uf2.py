"""scripts/flash with a .uf2 against a fake powershell.exe and wslpath: the steps, and what it says when something is missing."""

import os
import stat
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

os.environ.pop("FORCE_COLOR", None)  # the scripts are run in a pipe: plain lines, whatever the machine sets
os.environ["NO_COLOR"] = "1"

ROOT = Path(__file__).resolve().parents[2]
FLASH = ROOT / "scripts" / "flash"

FAKE_POWERSHELL = """#!/usr/bin/env python3
import os, sys
script = sys.argv[-1]
mode = os.environ.get("FAKE_PICO", "ok")
if "Get-Volume" in script:
    print("E:RPI-RP2" if mode != "absent" else "")
elif "INFO_UF2" in script:
    print("UF2 Bootloader v3.0")
elif "Copy-Item" in script:
    if mode == "copy-fails":
        print("Access to the path is denied", file=sys.stderr)
        sys.exit(1)
"""


class FlashUf2(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        tools = Path(self.tmp.name) / "bin"
        tools.mkdir()
        for name, body in (("powershell.exe", FAKE_POWERSHELL), ("wslpath", "#!/bin/sh\nshift; echo \"C:\\\\fake\\\\$(basename $1)\"\n")):
            tool = tools / name
            tool.write_text(body)
            tool.chmod(tool.stat().st_mode | stat.S_IXUSR)
        self.tools = str(tools)
        self.uf2 = Path(self.tmp.name) / "App.uf2"
        self.uf2.write_bytes(b"UF2\n" * 100)

    def run_script(self, *args, mode="ok"):
        env = {**os.environ, "PATH": self.tools + os.pathsep + os.environ["PATH"], "FAKE_PICO": mode}
        return subprocess.run([sys.executable, str(FLASH), *args], capture_output=True, text=True, env=env, timeout=60)

    def test_a_flash_is_a_few_steps_and_a_done_line(self):
        result = self.run_script(str(self.uf2))
        self.assertEqual(result.returncode, 0, result.stderr)
        lines = result.stdout.splitlines()
        self.assertEqual(lines[0], "flash  App.uf2")
        for step in ("[ ok ] Drive", "[ ok ] Bootloader", "[ ok ] Copy"):
            self.assertTrue(any(step in line for line in lines), step + "\n" + result.stdout)
        self.assertIn("E: (RPI-RP2)", result.stdout)
        self.assertIn("UF2 Bootloader v3.0", result.stdout)
        self.assertIn("Done", lines[-1])

    def test_no_pico_in_bootsel_mode_says_what_to_do(self):
        result = self.run_script(str(self.uf2), mode="absent")
        self.assertEqual(result.returncode, 1)
        self.assertIn("error: no RPI-RP2 / RP2350 drive found", result.stderr)
        self.assertIn("hold BOOTSEL", result.stderr)

    def test_a_failed_copy_is_marked_and_explained(self):
        result = self.run_script(str(self.uf2), mode="copy-fails")
        self.assertEqual(result.returncode, 1)
        self.assertIn("[fail] Copy", result.stdout)
        self.assertIn("the PowerShell copy failed", result.stderr)
        self.assertIn("Access to the path is denied", result.stderr)

    def test_a_missing_file_and_a_wrong_extension_are_refused(self):
        missing = self.run_script(str(self.uf2.with_name("Nope.uf2")))
        self.assertEqual(missing.returncode, 1)
        self.assertIn("does not exist", missing.stderr)
        wrong = self.uf2.with_name("App.txt")
        wrong.write_bytes(b"x")
        refused = self.run_script(str(wrong))
        self.assertEqual(refused.returncode, 2)
        self.assertIn("expected a .uf2, .bin or .rpimg file", refused.stderr)

    def test_a_uf2_takes_no_serial_port_or_monitor(self):
        for extra in (("/dev/ttyACM0",), ("--monitor",), ("--attach",)):
            args = (*extra, str(self.uf2)) if extra[0].startswith("/dev") else (str(self.uf2), *extra)
            result = self.run_script(*args)
            self.assertEqual(result.returncode, 2, extra)
            self.assertIn("goes to the BOOTSEL drive", result.stderr)

    def test_a_bad_drive_letter_is_refused(self):
        result = self.run_script(str(self.uf2), "--drive", "EE")
        self.assertEqual(result.returncode, 2)
        self.assertIn("is not a Windows drive letter", result.stderr)

    def test_quiet_prints_nothing_on_success(self):
        result = self.run_script(str(self.uf2), "-q")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout, "")


if __name__ == "__main__":
    unittest.main()
