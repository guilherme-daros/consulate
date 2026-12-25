"""scripts/monitor with a fake tio: which tool it starts and with what, and what it says when it cannot."""

import os
import stat
import subprocess
import sys
import tempfile
import threading
import unittest
from pathlib import Path
from unittest import mock

os.environ.pop("FORCE_COLOR", None)  # the scripts are run in a pipe: plain lines, whatever the machine sets
os.environ["NO_COLOR"] = "1"

ROOT = Path(__file__).resolve().parents[2]
MONITOR = ROOT / "scripts" / "monitor"
sys.path.insert(0, str(ROOT / "scripts" / "internal"))
import monitor as monitor_module  # noqa: E402
import ui  # noqa: E402
import wsl_usb  # noqa: E402

APP = wsl_usb.UsbDevice("2-2", "cafe", "1001", "USB Serial Device", True, False)


class Monitor(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.tools = Path(self.tmp.name) / "bin"
        self.tools.mkdir()
        self.port = Path(self.tmp.name) / "ttyFAKE"
        self.port.write_text("")

    def install(self, name):
        tool = self.tools / name
        tool.write_text('#!/bin/sh\necho "started %s $@"\n' % name)
        tool.chmod(tool.stat().st_mode | stat.S_IXUSR)

    def run_script(self, *args):
        env = {**os.environ, "PATH": str(self.tools)}
        return subprocess.run([sys.executable, str(MONITOR), *args], capture_output=True, text=True, env=env, timeout=30)

    def test_it_starts_tio_on_the_port_with_the_baud_rate(self):
        self.install("tio")
        result = self.run_script(str(self.port), "--baud", "9600")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn(f"started tio --no-reconnect -b 9600 {self.port}", result.stdout)
        self.assertIn(f"monitor  {self.port} @ 9600", result.stdout)

    def test_it_falls_back_to_the_next_monitor_that_is_installed(self):
        self.install("picocom")
        self.assertIn(f"started picocom -b 115200 {self.port}", self.run_script(str(self.port)).stdout)

    def test_no_monitor_installed_says_how_to_get_one(self):
        result = self.run_script(str(self.port))
        self.assertEqual(result.returncode, 1)
        self.assertIn("no serial monitor", result.stderr)
        self.assertIn("sudo apt install tio", result.stderr)

    def test_a_port_that_is_not_there_is_named(self):
        self.install("tio")
        result = self.run_script(str(self.port) + "-nope")
        self.assertEqual(result.returncode, 1)
        self.assertIn("does not exist", result.stderr)

    def test_without_a_port_or_attach_it_is_a_usage_error(self):
        result = self.run_script()
        self.assertEqual(result.returncode, 2)
        self.assertIn("--attach", result.stderr)


class AfterReset(unittest.TestCase):
    """monitor_after_reset with the usbipd parts replaced by fakes: the retry logic, without a board."""

    def setUp(self):
        self.launched = []
        self.attaches = []
        for target, name, value in (
            (wsl_usb, "find_usbipd", lambda: "usbipd"),
            (wsl_usb, "wait_for_device", lambda *args, **kwargs: APP),
            (monitor_module, "launch_monitor", lambda tty, baud: self.launched.append((tty, baud))),
        ):
            patcher = mock.patch.object(target, name, value)
            patcher.start()
            self.addCleanup(patcher.stop)
        sleeper = mock.patch.object(monitor_module.time, "sleep", lambda seconds: None)  # no real waiting between retries
        sleeper.start()
        self.addCleanup(sleeper.stop)
        quiet = mock.patch.object(ui.log, "quiet", True)
        quiet.start()
        self.addCleanup(quiet.stop)

    def attach_with(self, function):
        patcher = mock.patch.object(wsl_usb, "attach_device", function)
        patcher.start()
        self.addCleanup(patcher.stop)

    def test_a_device_that_re_enumerates_is_attached_again(self):
        def attach(usbipd, dev, allow_uac=True):
            self.attaches.append(dev)
            if len(self.attaches) < 3:
                raise ui.ToolError("usbipd could not attach 2-2", "try again")
            return "/dev/ttyACM0"

        self.attach_with(attach)
        monitor_module.monitor_after_reset("/nonexistent/ttyACM0", baud=9600, timeout=30, attach=True)
        self.assertEqual(len(self.attaches), 3)
        self.assertEqual(self.launched, [("/dev/ttyACM0", 9600)])

    def test_it_gives_up_with_the_attach_error_when_the_time_is_up(self):
        def attach(usbipd, dev, allow_uac=True):
            raise ui.ToolError("usbipd could not attach 2-2", "try again")

        self.attach_with(attach)
        with self.assertRaises(ui.ToolError) as caught:
            monitor_module.monitor_after_reset("/nonexistent/ttyACM0", baud=9600, timeout=0.0, attach=True)
        self.assertIn("could not attach", str(caught.exception))
        self.assertEqual(self.launched, [])

    def missing_device(self, on_windows):
        for name, value in (
            ("wait_for_device", lambda *args, **kwargs: None),
            ("list_devices", lambda usbipd: on_windows),
        ):
            patcher = mock.patch.object(wsl_usb, name, value)
            patcher.start()
            self.addCleanup(patcher.stop)

    def test_a_missing_device_on_windows_says_what_to_check(self):
        self.missing_device([])
        with self.assertRaises(ui.ToolError) as caught:
            monitor_module.monitor_after_reset("/nonexistent/ttyACM0", baud=9600, timeout=0.0, attach=True)
        self.assertIn("USB serial", caught.exception.hint)

    def test_a_bootloader_that_is_still_running_is_named(self):
        self.missing_device([wsl_usb.UsbDevice("2-2", "cafe", "1011", "USB Serial Device", True, False)])
        with self.assertRaises(ui.ToolError) as caught:
            monitor_module.monitor_after_reset("/nonexistent/ttyACM0", baud=9600, timeout=0.0, attach=True)
        self.assertIn("bootloader (cafe:1011) is still running", str(caught.exception))
        self.assertIn("slot status", caught.exception.hint)

    def test_the_bootloader_is_not_a_candidate_for_the_app_port(self):
        calls = []

        def wait(*args, **kwargs):
            calls.append(kwargs)
            return APP

        patcher = mock.patch.object(wsl_usb, "wait_for_device", wait)
        patcher.start()
        self.addCleanup(patcher.stop)
        self.attach_with(lambda usbipd, dev, allow_uac=True: "/dev/ttyACM0")
        monitor_module.monitor_after_reset("/nonexistent/ttyACM0", baud=9600, timeout=30, attach=True)
        self.assertTrue(calls and calls[0].get("skip_bootloader"), calls)

    def test_the_old_app_still_listed_after_the_reset_is_not_attached(self):
        old = wsl_usb.UsbDevice("2-2", "cafe", "1001", "USB Serial Device", True, True)
        listed = iter([old, old, APP])
        self.attach_with(lambda usbipd, dev, allow_uac=True: self.attaches.append(dev) or "/dev/ttyACM0")
        with mock.patch.object(wsl_usb, "wait_for_device", lambda *args, **kwargs: next(listed)):
            monitor_module.monitor_after_reset("/nonexistent/ttyACM0", baud=9600, timeout=30, attach=True)
        self.assertEqual(self.attaches, [APP])

    def test_without_uart_it_waits_for_the_port_to_go_and_come_back(self):
        with tempfile.TemporaryDirectory() as directory:
            port = Path(directory) / "ttyACM0"
            port.write_text("")
            seen = []
            real_wait = wsl_usb.wait_until_gone

            def gone(path, timeout_s):
                threading.Timer(0.05, port.unlink).start()
                real_wait(path, timeout_s)
                seen.append(os.path.exists(path))  # it only returns once the node is really gone
                port.write_text("")  # the app's port comes back, with no timing to starve on a loaded machine

            with mock.patch.object(wsl_usb, "wait_until_gone", gone):
                monitor_module.monitor_after_reset(str(port), baud=115200, timeout=5)
            self.assertEqual(seen, [False])
            self.assertEqual(self.launched, [(str(port), 115200)])

    def test_without_attach_it_waits_for_the_port_to_come_back(self):
        with tempfile.TemporaryDirectory() as directory:
            port = Path(directory) / "ttyACM0"
            port.write_text("")
            monitor_module.monitor_after_reset(str(port), baud=115200, timeout=5, uart=True)
            self.assertEqual(self.launched, [(str(port), 115200)])

    def test_without_attach_the_bootloader_port_is_passed_over(self):
        ids = iter([("cafe", "1011"), ("cafe", "1011"), ("cafe", "1001")])
        with tempfile.NamedTemporaryFile() as port:
            with mock.patch.object(wsl_usb, "port_usb_id", lambda path: next(ids)):
                with mock.patch.object(wsl_usb, "wait_until_gone", lambda path, timeout_s: None):
                    monitor_module.monitor_after_reset(port.name, baud=115200, timeout=5)
            self.assertEqual(self.launched, [(port.name, 115200)])
        self.assertIsNone(next(ids, None))  # it looked until the ID changed

    def test_without_attach_a_bootloader_that_stays_is_named(self):
        with tempfile.NamedTemporaryFile() as port:
            with mock.patch.object(wsl_usb, "port_usb_id", lambda path: ("cafe", "1011")):
                with mock.patch.object(wsl_usb, "wait_until_gone", lambda path, timeout_s: None):
                    with self.assertRaises(ui.ToolError) as caught:
                        monitor_module.monitor_after_reset(port.name, baud=115200, timeout=0.0)
        self.assertIn("still the bootloader (cafe:1011)", str(caught.exception))
        self.assertIn("slot status", caught.exception.hint)
        self.assertEqual(self.launched, [])

    def test_uart_waits_for_the_reset_only_on_the_boards_own_port(self):
        for usb_id, waits in ((("cafe", "1001"), 1), (("10c4", "ea60"), 0), (None, 0)):
            gone = []
            with self.subTest(usb_id=usb_id), tempfile.NamedTemporaryFile() as port:
                with mock.patch.object(wsl_usb, "port_usb_id", lambda path: usb_id):
                    with mock.patch.object(wsl_usb, "wait_until_gone", lambda path, timeout_s: gone.append(path)):
                        monitor_module.monitor_after_reset(port.name, baud=115200, timeout=5, uart=True)
                self.assertEqual(len(gone), waits)


class PortUsbId(unittest.TestCase):
    """port_usb_id on a copy of the sysfs layout."""

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.usb = self.root / "devices" / "usb1" / "1-1"
        self.usb.mkdir(parents=True)
        (self.usb / "idVendor").write_text("cafe\n")
        (self.usb / "idProduct").write_text("1011\n")

    def port(self, name, device):
        device.mkdir(parents=True, exist_ok=True)
        (self.root / "tty" / name).mkdir(parents=True)
        (self.root / "tty" / name / "device").symlink_to(device)
        return wsl_usb.port_usb_id(f"/dev/{name}", str(self.root / "tty"))

    def test_acm_and_usb_ports(self):
        self.assertEqual(self.port("ttyACM90", self.usb / "1-1:1.0"), ("cafe", "1011"))
        self.assertEqual(self.port("ttyUSB90", self.usb / "1-1:1.0" / "ttyUSB90"), ("cafe", "1011"))

    def test_other_ports_have_no_id(self):
        self.assertIsNone(self.port("ttyS90", self.root / "devices" / "platform" / "serial8250"))
        self.assertIsNone(wsl_usb.port_usb_id("/dev/ttyACM91", str(self.root / "tty")))


if __name__ == "__main__":
    unittest.main()
