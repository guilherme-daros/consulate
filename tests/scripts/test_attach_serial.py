"""scripts/attach-serial against a fake usbipd.exe: the list table, the chatter kept out of the way, failures with hints."""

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
ATTACH = ROOT / "scripts" / "attach-serial"
USBIPD_FALLBACK = "/mnt/c/Program Files/usbipd-win/usbipd.exe"

FAKE_USBIPD = """#!/usr/bin/env python3
import json, sys
if sys.argv[1] == "state":
    print(json.dumps({"Devices": [{
        "BusId": "2-2", "InstanceId": "USB\\\\VID_2E8A&PID_000A\\\\E6614103E7", "Description": "Dispositivo Serial USB (COM5)",
        "PersistedGuid": "guid"}]}))
elif sys.argv[1] == "attach":
    print("usbipd: info: Using WSL distribution 'Ubuntu' to attach; the device will be available in all WSL 2 distributions.")
    print("usbipd: info: Detected networking mode 'mirrored'.")
    print("usbipd: error: Failed to attach device with busid '2-2'.", file=sys.stderr)
    sys.exit(1)
"""


class AttachSerial(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        fake = Path(self.tmp.name) / "usbipd.exe"
        fake.write_text(FAKE_USBIPD)
        fake.chmod(fake.stat().st_mode | stat.S_IXUSR)

    def run_script(self, *args, path=True):
        env = {**os.environ, "PATH": self.tmp.name + os.pathsep + os.environ["PATH"] if path else "/usr/bin:/bin"}
        return subprocess.run(
            [sys.executable, str(ATTACH), *args], capture_output=True, text=True, env=env, timeout=60
        )

    def test_list_prints_an_aligned_table_and_marks_the_candidate(self):
        result = self.run_script("--list")
        self.assertEqual(result.returncode, 0, result.stderr)
        lines = result.stdout.splitlines()
        header = next(line for line in lines if "BUSID" in line)
        row = next(line for line in lines if "2-2" in line)
        self.assertEqual(header.index("VID:PID"), row.index("2e8a:000a"))
        self.assertIn("Shared", row)
        self.assertTrue(row.rstrip().endswith("*"), row)

    def test_a_failed_attach_names_the_cause_and_hides_the_chatter(self):
        result = self.run_script("--no-uac")
        self.assertEqual(result.returncode, 1)
        self.assertIn("error: usbipd could not attach 2-2", result.stderr)
        self.assertIn("Failed to attach device with busid '2-2'", result.stderr)
        self.assertIn("hint:", result.stderr)
        self.assertNotIn("Using WSL distribution", result.stdout + result.stderr)
        self.assertIn("[fail] Attach", result.stdout)

    def test_verbose_shows_what_usbipd_said(self):
        result = self.run_script("-v", "--no-uac")
        self.assertIn("Using WSL distribution", result.stdout)
        self.assertIn("Detected networking mode", result.stdout)

    def test_no_usbipd_is_explained(self):
        if os.path.isfile(USBIPD_FALLBACK):
            self.skipTest("this machine has usbipd-win at its usual path")
        result = self.run_script("--list", path=False)
        self.assertEqual(result.returncode, 1)
        self.assertIn("usbipd.exe was not found", result.stderr)
        self.assertIn("winget install", result.stderr)


if __name__ == "__main__":
    unittest.main()
