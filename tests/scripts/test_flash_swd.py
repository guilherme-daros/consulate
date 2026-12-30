"""scripts/flash --swd against a fake openocd: what it asks OpenOCD to do, and what it refuses before touching a board."""

import argparse
import os
import stat
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

os.environ.pop("FORCE_COLOR", None)  # the scripts are run in a pipe: plain lines, whatever the machine sets
os.environ["NO_COLOR"] = "1"

ROOT = Path(__file__).resolve().parents[2]
FLASH = ROOT / "scripts" / "flash"
RESET = ROOT / "scripts" / "reset"
sys.path.insert(0, str(ROOT / "scripts" / "internal"))
import swd  # noqa: E402
import ui  # noqa: E402
import wsl_usb  # noqa: E402

FAKE_OPENOCD = """#!/usr/bin/env python3
import os, sys
commands = [sys.argv[i + 1] for i, arg in enumerate(sys.argv) if arg == "-c"]
with open(os.environ["OPENOCD_LOG"], "w") as log:
    for command in commands:
        log.write(command + "\\n")
        if command.startswith("program {"):
            path = command[len("program {") : command.index("}")]
            log.write("size %d\\n" % os.path.getsize(path))
if os.environ.get("FAKE_PROBE") == "absent":
    print("Error: unable to find a matching CMSIS-DAP device", file=sys.stderr)
    sys.exit(1)
"""


def uf2_block(address, data, family=0xE48BFF56):
    head = struct.pack("<8I", 0x0A324655, 0x9E5D5157, 0x2000, address, len(data), 0, 1, family)
    return head + data.ljust(476, b"\0") + struct.pack("<I", 0x0AB16F30)


def elf(address, length):
    header = b"\x7fELF\x01\x01".ljust(28, b"\0") + struct.pack("<I", 52) + b"\0" * 10 + struct.pack("<HH", 32, 1)
    return header.ljust(52, b"\0") + struct.pack("<8I", 1, 0, address, address, length, length, 5, 4)


class FlashSwd(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.dir = Path(self.tmp.name)
        tool = self.dir / "openocd"
        tool.write_text(FAKE_OPENOCD)
        tool.chmod(tool.stat().st_mode | stat.S_IXUSR)
        self.log = self.dir / "openocd.log"

    def image(self, name, content):
        path = self.dir / name
        path.write_bytes(content)
        return str(path)

    def run_script(self, *args, **env):
        env = {**os.environ, "PATH": str(self.dir) + os.pathsep + os.environ["PATH"], "OPENOCD_LOG": str(self.log), **env}
        return subprocess.run([sys.executable, str(FLASH), *args], capture_output=True, text=True, env=env, timeout=60)

    def commands(self):
        return self.log.read_text().splitlines()

    def test_an_elf_is_programmed_verified_and_reset(self):
        path = self.image("Boot.elf", elf(0x10000000, 256))
        result = self.run_script("--swd", path)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("adapter speed 5000", self.commands())
        self.assertIn(f"program {{{Path(path).resolve()}}} verify", self.commands())
        self.assertEqual(self.commands()[-2:], ["reset run", "shutdown"])
        self.assertNotIn("slot table", result.stdout + result.stderr)

    def test_a_uf2_becomes_one_binary_per_contiguous_run(self):
        blocks = uf2_block(0x10000100, b"b" * 256) + uf2_block(0x10000000, b"a" * 256) + uf2_block(0x10002000, b"c" * 256)
        result = self.run_script("--swd", "--swd-speed", "1000", self.image("App.uf2", blocks))
        self.assertEqual(result.returncode, 0, result.stderr)
        commands = self.commands()
        self.assertIn("adapter speed 1000", commands)
        programs = [command for command in commands if command.startswith("program")]
        self.assertEqual([command.rsplit(" ", 1)[1] for command in programs], ["0x10000000", "0x10002000"])
        self.assertEqual([line for line in commands if line.startswith("size")], ["size 512", "size 256"])

    def test_writing_a_slot_warns_that_the_table_is_not_updated(self):
        result = self.run_script("--swd", self.image("ShellApp.elf", elf(0x10010000, 256)))
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("slot table", result.stdout + result.stderr)

    def test_an_openocd_failure_is_explained(self):
        result = self.run_script("--swd", self.image("Boot.elf", elf(0x10000000, 256)), FAKE_PROBE="absent")
        self.assertEqual(result.returncode, 1)
        self.assertIn("[fail] SWD", result.stdout)
        self.assertIn("unable to find a matching CMSIS-DAP device", result.stderr)
        self.assertIn("hint:", result.stderr)

    def test_reset_runs_openocd_once(self):
        env = {**os.environ, "PATH": str(self.dir) + os.pathsep + os.environ["PATH"], "OPENOCD_LOG": str(self.log)}
        result = subprocess.run([sys.executable, str(RESET)], capture_output=True, text=True, env=env, timeout=60)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(self.commands()[-3:], ["init", "reset run", "shutdown"])

    def test_reset_refuses_the_boards_own_port_and_a_missing_one(self):
        args = argparse.Namespace(attach=False, wait=False, timeout=1.0)
        with mock.patch.object(swd, "require_openocd"), mock.patch.object(swd, "reset_board") as reset:
            with mock.patch.object(wsl_usb, "is_board_port", return_value=True), self.assertRaises(ui.ToolError):
                swd.reset_through_probe(args, "/dev/ttyACM0")
            with self.assertRaises(ui.ToolError):
                swd.reset_through_probe(args, str(self.dir / "ttyACM9"))
            reset.assert_not_called()

    def test_a_reset_that_hangs_is_explained(self):
        hang = subprocess.TimeoutExpired("openocd", swd.RESET_TIMEOUT_S)
        with mock.patch.object(swd, "require_openocd"), mock.patch.object(subprocess, "run", side_effect=hang):
            with self.assertRaises(ui.ToolError) as caught:
                swd.reset_board(argparse.Namespace())
        self.assertIn("--swd-speed", caught.exception.hint)

    def test_the_probe_port_is_found_by_its_usb_id(self):
        ids = {"/dev/ttyACM0": ("cafe", "1001"), "/dev/ttyACM1": ("2e8a", "000c"), "/dev/ttyUSB0": None}
        with mock.patch.object(wsl_usb, "serial_ports", return_value=set(ids)), \
                mock.patch.object(wsl_usb, "port_usb_id", side_effect=ids.get), \
                mock.patch.object(wsl_usb, "check_access"):
            self.assertEqual(swd.probe_port(0.0), "/dev/ttyACM1")

    def test_a_probe_is_never_taken_for_the_app_that_was_flashed(self):
        probe = wsl_usb.UsbDevice("1-1", "2e8a", "000c", "CMSIS-DAP", True, True)
        app = wsl_usb.UsbDevice("2-2", "cafe", "1001", "USB Serial Device", True, False)
        self.assertIsNone(wsl_usb.select_device([probe], None, None, skip_bootloader=True))
        self.assertEqual(wsl_usb.select_device([probe, app], None, None, skip_bootloader=True), app)

    def test_bad_files_and_options_never_reach_openocd(self):
        good = self.image("Boot.elf", elf(0x10000000, 256))
        cases = {
            "takes an .elf or .uf2": ["--swd", self.image("App.rpimg", b"x")],
            "add --swd": [good],
            "give no serial port": ["--swd", "/dev/ttyACM0", good],
            "--slot": ["--swd", "--slot", "a", good],
            "--reset": ["--swd", "--reset", good],
            "no OtaApp listens": ["--reset", "--via", "ota", self.image("Signed.rpimg", b"x")],
            "another chip": ["--swd", self.image("Pico2.uf2", uf2_block(0x10000000, b"a" * 256, family=0xE48BFF59))],
            "bad block": ["--swd", self.image("Junk.uf2", b"\0" * 512)],
            "not a 32-bit": ["--swd", self.image("Junk.elf", b"junk")],
            "into flash only": ["--swd", self.image("Ram.elf", elf(0x20000000, 256))],
        }
        for message, args in cases.items():
            with self.subTest(message):
                result = self.run_script(*args)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(message, result.stderr)
                self.assertFalse(self.log.exists())


if __name__ == "__main__":
    unittest.main()
