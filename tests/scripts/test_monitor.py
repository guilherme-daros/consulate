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
            (wsl_usb, "port_usb_id", lambda path: None),  # whatever is really plugged in here is not part of the test
            (wsl_usb, "wait_for_access", lambda path: True),
            (monitor_module.os.path, "exists", self.exists),
            (monitor_module, "BOOT_WINDOW_S", 0.0),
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

    real_exists = staticmethod(os.path.exists)

    def exists(self, path):
        return path == "/dev/ttyACM0" or self.real_exists(path)  # where the fake attach puts the app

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

    def test_a_port_that_users_cannot_open_yet_is_waited_for(self):
        asked = []
        with tempfile.NamedTemporaryFile() as port:
            with mock.patch.object(wsl_usb, "wait_for_access", lambda path: asked.append(path) or True):
                monitor_module.monitor_after_reset(port.name, baud=115200, timeout=5, uart=True)
            self.assertEqual(asked, [port.name])


APP_ID, BOOTLOADER_ID = ("cafe", "1001"), ("cafe", "1011")
PORT, OTHER_PORT = "/dev/ttyACM0", "/dev/ttyACM1"


class Board:
    """A Pico that resets at 0.3 s, usbipd and WSL's device nodes, on a clock that only sleeping moves."""

    def __init__(self, phases, auto_attach=False, attached=True, others=(), late_listing=None):
        self.now = 0.0
        self.phases = phases  # (start, USB ID or None while it is off the bus)
        self.auto_attach = auto_attach
        self.attached_phase = 0 if attached else None  # which phase's device WSL has
        self.others = list(others)
        self.late_listing = late_listing  # until when Windows lists the first phase's device, and whether as attached
        self.attached = []
        self.opened = []

    def phase(self, at=None):
        at = self.now if at is None else at
        return max(i for i, (start, _) in enumerate(self.phases) if start <= at)

    def sleep(self, seconds):
        self.now += seconds

    def usb_id(self, path):
        if path == OTHER_PORT:
            return APP_ID
        return self.phases[self.phase()][1] if self.exists(path) else None

    def exists(self, path):
        if path == OTHER_PORT:
            return True
        start, usb_id = self.phases[self.phase()]
        auto = self.auto_attach and self.now >= start + 0.5
        return path == PORT and usb_id is not None and (auto or self.attached_phase == self.phase())

    def list_devices(self, usbipd):
        phase, attached = self.phase(), None
        if self.late_listing and self.now < self.late_listing[0]:
            phase, attached = 0, self.late_listing[1]
        usb_id = self.phases[phase][1]
        if attached is None:
            attached = self.auto_attach or self.attached_phase == phase
        mine = [wsl_usb.UsbDevice("2-2", *usb_id, "USB Serial Device", True, attached)] if usb_id else []
        return self.others + mine

    def attach_device(self, usbipd, dev, allow_uac=True):
        self.attached.append((dev.busid, round(self.now, 1)))
        self.now += 1.0
        if dev.busid != "2-2":
            return OTHER_PORT
        if self.phases[self.phase()][1] is None:
            raise ui.ToolError("usbipd could not attach 2-2", "try again")
        self.attached_phase = self.phase()
        return PORT

    def monitor(self, attach=True, timeout=30.0, **options):
        fakes = (
            (monitor_module.time, "monotonic", lambda: self.now),
            (monitor_module.time, "sleep", self.sleep),
            (os.path, "exists", self.exists),
            (wsl_usb, "find_usbipd", lambda: "usbipd"),
            (wsl_usb, "list_devices", self.list_devices),
            (wsl_usb, "attach_device", self.attach_device),
            (wsl_usb, "port_usb_id", self.usb_id),
            (wsl_usb, "wait_for_access", lambda path: True),
            (monitor_module, "launch_monitor", lambda tty, baud: self.opened.append((tty, self.usb_id(tty)))),
            (ui.log, "quiet", True),
        )
        patchers = [mock.patch.object(*fake) for fake in fakes]
        for patcher in patchers:
            patcher.start()
        try:
            busid = "2-2" if attach else None
            monitor_module.monitor_after_reset(PORT, baud=115200, timeout=timeout, attach=attach, busid=busid, **options)
        finally:
            for patcher in reversed(patchers):
                patcher.stop()


# The app updated over OTA resets, the bootloader waits 3 s, and the new app starts.
OTA = [(0.0, APP_ID), (0.3, None), (0.8, BOOTLOADER_ID), (3.8, None), (4.3, APP_ID)]
# The bootloader starts what it just flashed at once.
FLASHED = [(0.0, BOOTLOADER_ID), (0.3, None), (0.8, APP_ID)]
STUCK = [(0.0, APP_ID), (0.3, None), (0.8, BOOTLOADER_ID)]


class AfterResetInTime(unittest.TestCase):
    def assert_opens_the_app(self, board, by):
        self.assertEqual(board.opened, [(PORT, APP_ID)])
        self.assertLessEqual(board.now, by)

    def test_attach_opens_the_app_as_soon_as_it_is_there(self):
        for phases, by in ((OTA, 6.0), (FLASHED, 2.5)):
            with self.subTest(phases=phases):
                board = Board(phases)
                board.monitor()
                self.assert_opens_the_app(board, by)
                self.assertEqual(len(board.attached), 1)

    def test_another_device_is_not_taken_for_the_board(self):
        for vid, pid, attached in (("cafe", "1001", False), ("cafe", "1001", True), ("2e8a", "000c", False)):
            with self.subTest(vid=vid, pid=pid, attached=attached):
                board = Board(OTA, others=[wsl_usb.UsbDevice("1-1", vid, pid, "USB Serial Device", True, attached)])
                board.monitor()
                self.assert_opens_the_app(board, 6.0)
                self.assertEqual({busid for busid, _ in board.attached}, {"2-2"})

    def test_an_attach_that_lands_on_the_bootloader_is_not_opened(self):
        board = Board(OTA, late_listing=(1.0, False))  # the old app, listed as free: the attach then gets the bootloader
        board.monitor()
        self.assert_opens_the_app(board, 7.0)
        self.assertGreater(len(board.attached), 1)

    def test_the_old_app_still_listed_as_attached_is_waited_out(self):
        board = Board(OTA, late_listing=(2.0, True))
        board.monitor()
        self.assert_opens_the_app(board, 6.0)
        self.assertEqual(len(board.attached), 1)

    def test_a_device_attached_without_a_port_is_attached_again_after_a_while(self):
        board = Board([(0.0, APP_ID), (0.3, None), (0.8, APP_ID)], late_listing=(60.0, True))
        board.attached_phase = None
        board.monitor()
        self.assert_opens_the_app(board, 7.0)
        self.assertGreaterEqual(board.attached[0][1], monitor_module.ATTACHED_PORT_S)

    def test_auto_attach_needs_no_attach_of_ours(self):
        for phases, by in ((OTA, 5.5), (FLASHED, 2.0)):
            with self.subTest(phases=phases):
                board = Board(phases, auto_attach=True)
                board.monitor()
                self.assert_opens_the_app(board, by)
                self.assertEqual(board.attached, [])

    def test_without_attach_the_bootloader_port_is_passed_over(self):
        for phases, by in ((OTA, 5.5), (FLASHED, 2.0)):
            with self.subTest(phases=phases):
                board = Board(phases, auto_attach=True)
                board.monitor(attach=False)
                self.assert_opens_the_app(board, by)

    def test_the_boot_window_does_not_count_as_time_out(self):
        board = Board(OTA)
        board.monitor(timeout=2.0)
        self.assert_opens_the_app(board, 6.0)

    def test_a_board_that_stays_in_the_bootloader_is_named(self):
        for attach in (True, False):
            with self.subTest(attach=attach):
                board = Board(STUCK, auto_attach=True)
                with self.assertRaises(ui.ToolError) as caught:
                    board.monitor(attach=attach, timeout=5.0)
                self.assertIn("still", str(caught.exception))
                self.assertIn("bootloader (cafe:1011)", str(caught.exception))
                self.assertIn("slot status", caught.exception.hint)
                self.assertEqual(board.opened, [])
                self.assertLess(board.now, 10.0)

    def test_a_uart_adapter_is_opened_at_once(self):
        board = Board([(0.0, ("10c4", "ea60"))])
        board.monitor(uart=True)
        self.assertEqual((board.opened, board.now), ([(PORT, ("10c4", "ea60"))], 0.0))


class PortKinds(unittest.TestCase):
    def test_the_boards_own_port(self):
        for usb_id, own in (
            (("cafe", "1001"), True), (("cafe", "1011"), True), (("2e8a", "000a"), True), (("cafe", "4001"), False),
            (("2e8a", "000c"), False), (("2e8a", "0004"), False), (("10c4", "ea60"), False), (None, False),
        ):
            with self.subTest(usb_id=usb_id), mock.patch.object(wsl_usb, "port_usb_id", lambda path: usb_id):
                self.assertEqual(wsl_usb.is_board_port("/dev/ttyACM0"), own)

    def test_a_port_that_goes_away_during_the_check_is_not_the_app(self):
        there = iter([True, False])
        with mock.patch.object(wsl_usb, "port_usb_id", lambda path: None):
            with mock.patch.object(os.path, "exists", lambda path: next(there)):
                self.assertFalse(wsl_usb.is_app_port("/dev/ttyACM0"))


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

    def test_a_link_to_a_port_is_followed(self):
        self.port("ttyACM90", self.usb / "1-1:1.0")
        node, link = self.root / "ttyACM90", self.root / "usb-Consulate-if00"
        node.write_text("")
        link.symlink_to(node)
        self.assertEqual(wsl_usb.port_usb_id(str(link), str(self.root / "tty")), ("cafe", "1011"))

    def test_a_device_that_is_going_away_is_not_taken_for_its_hub(self):
        hub = self.root / "devices" / "usb1" / "1-2"
        (hub / "1-2.1" / "1-2.1:1.0").mkdir(parents=True)
        (hub / "idVendor").write_text("1d6b\n")
        (hub / "idProduct").write_text("0002\n")
        self.assertIsNone(self.port("ttyACM90", hub / "1-2.1" / "1-2.1:1.0"))

    def test_other_ports_have_no_id(self):
        self.assertIsNone(self.port("ttyS90", self.root / "devices" / "platform" / "serial8250"))
        self.assertIsNone(wsl_usb.port_usb_id("/dev/ttyACM91", str(self.root / "tty")))


if __name__ == "__main__":
    unittest.main()
