"""scripts/attach-serial against a fake usbipd.exe: the list table, the chatter kept out of the way, failures with hints."""

import json
import os
import re
import stat
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

os.environ.pop("FORCE_COLOR", None)  # the scripts are run in a pipe: plain lines, whatever the machine sets
os.environ["NO_COLOR"] = "1"

ROOT = Path(__file__).resolve().parents[2]
ATTACH = ROOT / "scripts" / "attach-serial"
USBIPD_FALLBACK = "/mnt/c/Program Files/usbipd-win/usbipd.exe"

sys.path.insert(0, str(ROOT / "scripts" / "internal"))
import wsl_usb  # noqa: E402

FAKE_USBIPD = """#!/usr/bin/env python3
import json, os, sys
if sys.argv[1] == "state":
    devices = json.loads(os.environ["FAKE_DEVICES"]) if "FAKE_DEVICES" in os.environ else [
        ["2-2", "2E8A", "000A", "Dispositivo Serial USB (COM5)"]]
    print(json.dumps({"Devices": [{
        "BusId": busid, "InstanceId": "USB\\\\VID_%s&PID_%s\\\\E6614103E7" % (vid, pid), "Description": description,
        "PersistedGuid": "guid"} for busid, vid, pid, description in devices]}))
elif sys.argv[1] == "attach":
    print("usbipd: info: Using WSL distribution 'Ubuntu' to attach; the device will be available in all WSL 2 distributions.")
    print("usbipd: info: Detected networking mode 'mirrored'.")
    print("usbipd: error: Failed to attach device with busid '2-2'.", file=sys.stderr)
    sys.exit(1)
"""


class WaitForAccess(unittest.TestCase):
    def test_permissions_that_arrive_late_are_not_reported_as_denied(self):
        with mock.patch.object(wsl_usb.os, "access", side_effect=[False, False, True]) as access:
            self.assertTrue(wsl_usb.wait_for_access("/dev/ttyACM0", timeout_s=5.0))
        self.assertEqual(access.call_count, 3)

    def test_permissions_that_never_arrive_are_denied(self):
        with mock.patch.object(wsl_usb.os, "access", return_value=False):
            self.assertFalse(wsl_usb.wait_for_access("/dev/ttyACM0", timeout_s=0.2))


class AttachSerial(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        fake = Path(self.tmp.name) / "usbipd.exe"
        fake.write_text(FAKE_USBIPD)
        fake.chmod(fake.stat().st_mode | stat.S_IXUSR)

    def run_script(self, *args, path=True, devices=None):
        env = {**os.environ, "PATH": self.tmp.name + os.pathsep + os.environ["PATH"] if path else "/usr/bin:/bin"}
        if devices is not None:
            env["FAKE_DEVICES"] = json.dumps(devices)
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

    def test_list_names_consulate_products_and_marks_only_serial_candidates(self):
        result = self.run_script(
            "--list",
            devices=[
                ["1-1", "CAFE", "1011", "USB Serial Device (COM6)"],
                ["1-2", "CAFE", "100B", "USB Composite Device"],
                ["1-3", "2E8A", "0003", "RP2 Boot"],
                ["1-4", "10C4", "EA60", "CP210x"],
            ],
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        rows = {line.split()[0]: line for line in result.stdout.splitlines() if line.strip().startswith("1-")}
        self.assertIn("cafe:1011", rows["1-1"])
        self.assertIn("[Consulate bootloader]", rows["1-1"])
        self.assertTrue(rows["1-1"].rstrip().endswith("*"), rows["1-1"])
        self.assertIn("[Consulate serial + MSC + MIDI]", rows["1-2"])
        self.assertTrue(rows["1-2"].rstrip().endswith("*"), rows["1-2"])
        for busid in ("1-3", "1-4"):
            self.assertFalse(rows[busid].rstrip().endswith("*"), rows[busid])
            self.assertNotIn("[Consulate", rows[busid])

    def test_a_consulate_device_is_chosen_before_a_raspberry_pi_one(self):
        result = self.run_script(
            "--no-uac",
            devices=[
                ["1-1", "2E8A", "000A", "Pico SDK Serial (COM5)"],
                ["1-2", "CAFE", "1001", "Consulate Serial (COM6)"],
            ],
        )
        self.assertIn("usbipd could not attach 1-2", result.stderr)

    def test_the_product_table_matches_the_firmware_header(self):
        header = (ROOT / "libs/rp2040/usb/include/rp2040/usb/UsbIds.hpp").read_text()
        bits = {name: int(value, 16) for name, value in re.findall(r"(k(?:Class|Role)\w+) = (0x[0-9A-Fa-f]+)u", header)}
        base = int(re.search(r"kProductBase = (0x[0-9A-Fa-f]+)u", header).group(1), 16)
        vendor = re.search(r"kVendorId = 0x([0-9A-Fa-f]+)u", header).group(1).lower()
        firmware = {}
        for name, expr in re.findall(r"(k\w+ProductId) = product_id\(([^;]+)\);", header, re.S):
            value = base
            for bit in expr.replace("(", " ").replace(")", " ").split("|"):
                value |= bits[bit.strip()]
            firmware[name] = f"{value:04x}"
        self.assertEqual(len(firmware), 4, f"could not read the product IDs from UsbIds.hpp: {firmware}")
        sys.path.insert(0, str(ROOT / "scripts" / "internal"))
        try:
            import wsl_usb
        finally:
            sys.path.pop(0)

        self.assertEqual(vendor, wsl_usb.CONSULATE_VID)
        products = wsl_usb.CONSULATE_PRODUCTS
        self.assertEqual(sorted(firmware.values()), sorted(products), firmware)
        for name, word in [
            ("kSerialProductId", "serial"),
            ("kBootloaderProductId", "bootloader"),
            ("kHidProductId", "hid"),
            ("kMscMidiProductId", "msc"),
        ]:
            self.assertIn(word, products[firmware[name]].lower(), f"{name} is labelled {products[firmware[name]]!r}")
        docs = (ROOT / "docs" / "usb-ids.md").read_text()
        for pid in firmware.values():
            self.assertIn(f"`{vendor}:{pid}`", docs, f"docs/usb-ids.md does not list {vendor}:{pid}")

    def test_a_consulate_product_wins_even_when_its_description_is_plain_and_other_cafe_devices_are_ignored(self):
        result = self.run_script(
            "--no-uac",
            devices=[
                ["1-1", "2E8A", "000A", "USB Serial Device (COM5)"],
                ["1-2", "CAFE", "4004", "TinyUSB HID"],
                ["1-3", "CAFE", "1011", "Gadget"],
            ],
        )
        self.assertIn("usbipd could not attach 1-3", result.stderr)
        listing = self.run_script("--list", devices=[["1-2", "CAFE", "4004", "TinyUSB HID"]])
        self.assertFalse(listing.stdout.split("1-2")[1].splitlines()[0].rstrip().endswith("*"), listing.stdout)

    def test_skip_bootloader_leaves_the_app_and_only_the_default_choice_is_affected(self):
        sys.path.insert(0, str(ROOT / "scripts" / "internal"))
        try:
            import wsl_usb
        finally:
            sys.path.pop(0)
        boot = wsl_usb.UsbDevice("1-1", "cafe", "1011", "Consulate RP2040 Bootloader", True, False)
        app = wsl_usb.UsbDevice("1-2", "cafe", "1001", "Gadget", True, False)
        self.assertIs(wsl_usb.select_device([boot, app], None, None), boot)
        self.assertIs(wsl_usb.select_device([boot, app], None, None, skip_bootloader=True), app)
        self.assertIsNone(wsl_usb.select_device([boot], None, None, skip_bootloader=True))
        self.assertIs(wsl_usb.select_device([boot, app], "1-1", None), boot)
        self.assertIsNone(wsl_usb.select_device([boot, app], "1-1", None, skip_bootloader=True))
        self.assertIs(wsl_usb.select_device([boot, app], "1-2", None, skip_bootloader=True), app)
        for vid, pid, wanted in (("2e8a", "0003", False), ("0000", "0002", False), ("1209", "0001", True)):
            other = wsl_usb.UsbDevice("1-3", vid, pid, "", True, False)
            self.assertEqual(wsl_usb.select_device([other], "1-3", None, skip_bootloader=True) is other, wanted)
        self.assertIs(wsl_usb.select_device([boot, app], None, "cafe:1011", skip_bootloader=True), boot)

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
