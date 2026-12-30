"""scripts/monitor with a fake tio: which tool it starts and with what, and what it says when it cannot."""

import importlib.machinery
import importlib.util
import json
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
import swd  # noqa: E402
import ui  # noqa: E402
import wsl_usb  # noqa: E402

APP_ID, BOOTLOADER_ID = ("cafe", "1001"), ("cafe", "1011")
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

    def test_a_tio_that_can_be_muted_is(self):
        tool = self.tools / "tio"
        tool.write_text('#!/bin/sh\nif [ "$1" = --help ]; then echo "      --mute  Mute tio messages"; else echo "started tio $*"; fi\n')
        tool.chmod(0o755)
        result = self.run_script(str(self.port))
        self.assertIn(f"started tio --no-reconnect --mute -b 115200 {self.port}", result.stdout)
        self.assertIn("ctrl-t q quits", result.stdout)

    def test_a_tio_that_fails_without_a_word_is_reported(self):
        tool = self.tools / "tio"
        tool.write_text("#!/bin/sh\n[ \"$1\" = --help ] && exit 0\nexit 1\n")
        tool.chmod(0o755)
        result = self.run_script(str(self.port))
        self.assertEqual(result.returncode, 1)
        self.assertIn("tio stopped (exit 1)", result.stderr)
        self.assertIn("another monitor", result.stderr)

    def test_without_a_port_the_boards_own_comes_before_the_probes(self):
        ids = {"/dev/ttyACM0": ("2e8a", "000c"), "/dev/ttyACM1": ("cafe", "1001"), "/dev/ttyACM2": ("cafe", "1011")}
        with mock.patch.object(wsl_usb, "serial_ports", return_value=set(ids)), \
                mock.patch.object(wsl_usb, "port_usb_id", side_effect=ids.get), \
                mock.patch.object(wsl_usb, "check_access"):
            self.assertEqual(swd.console_port(0.0), "/dev/ttyACM1")
            del ids["/dev/ttyACM1"]
            with mock.patch.object(wsl_usb, "serial_ports", return_value=set(ids)):
                self.assertEqual(swd.console_port(0.0), "/dev/ttyACM0")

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

    def test_without_a_port_and_nothing_plugged_in_it_says_what_to_do(self):
        script = (
            "import runpy, sys; sys.path.insert(0, sys.argv[1]); import wsl_usb; wsl_usb.serial_ports = set; "
            "sys.argv = sys.argv[2:]; runpy.run_path(sys.argv[0], run_name='__main__')"
        )
        internal = str(MONITOR.parent / "internal")
        result = subprocess.run([sys.executable, "-c", script, internal, str(MONITOR)],
                                capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 1)
        self.assertIn("--attach", result.stderr)


class AfterReset(unittest.TestCase):
    """monitor_after_reset with the usbipd parts replaced by fakes: the retry logic, without a board."""

    def setUp(self):
        self.launched = []
        self.attaches = []
        for target, name, value in (
            (wsl_usb, "find_usbipd", lambda: "usbipd"),
            (wsl_usb, "wait_for_device", lambda *args, **kwargs: APP),
            (wsl_usb, "port_attributes", self.attributes),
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

    def attributes(self, path, names):  # whatever is really plugged in here is not part of the test
        return APP_ID if path == "/dev/ttyACM0" and names == ("idVendor", "idProduct") else None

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
                return True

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


PORT, OTHER_PORT = "/dev/ttyACM0", "/dev/ttyACM1"
SERIAL, OTHER_SERIAL = "e661ac8863189923", "e661ac8863180000"


class Board:
    """A Pico on bus ID 2-2 that resets at 0.3 s, usbipd and WSL's device nodes, on a clock that only sleeping moves."""

    def __init__(self, phases, auto_attach=False, others=(), late_listing=None, app_port=PORT, serial=SERIAL):
        self.now = 0.0
        self.phases = phases  # (start, USB ID or None while it is off the bus)
        self.auto_attach = auto_attach
        self.attached_phase = 0  # which phase's device WSL has
        self.others = list(others)  # attached ones are on OTHER_PORT
        self.late_listing = late_listing  # until when Windows lists the first phase's device, and whether as attached
        self.app_port = app_port  # after the reset
        self.serial = serial
        self.commands = []
        self.access = []
        self.opened = []

    def phase(self):
        return max(i for i, (start, _) in enumerate(self.phases) if start <= self.now)

    def sleep(self, seconds):
        self.now += seconds

    def ports(self):
        """Port -> (USB ID, serial number), as WSL has them now."""
        ports = {OTHER_PORT: ((d.vid, d.pid), OTHER_SERIAL) for d in self.others if d.attached}
        start, usb_id = self.phases[self.phase()]
        auto = self.auto_attach and self.now >= start + 0.5
        if usb_id is not None and (auto or self.attached_phase == self.phase()):
            ports[PORT if self.phase() == 0 else self.app_port] = (usb_id, self.serial or SERIAL)
        return ports

    def attributes(self, path, names):
        if path not in self.ports():
            return None
        usb_id, serial = self.ports()[path]
        return (serial,) if names == ("serial",) else usb_id

    def list_devices(self, usbipd):
        phase, attached = self.phase(), None
        if self.late_listing and self.now < self.late_listing[0]:
            phase, attached = 0, self.late_listing[1]
        usb_id = self.phases[phase][1]
        if attached is None:
            attached = self.auto_attach or self.attached_phase == phase
        shared = usb_id != ("0000", "0002")
        mine = [wsl_usb.UsbDevice("2-2", *usb_id, "USB Serial Device", shared, attached, self.serial)] if usb_id else []
        return self.others + mine

    def usbipd(self, command):
        verb, busid = command[1], command[-1]
        self.commands.append((verb, busid, round(self.now, 1)))
        self.now += 1.0
        gone = busid == "2-2" and self.phases[self.phase()][1] is None
        if verb == "attach" and busid == "2-2" and not gone:
            self.attached_phase = self.phase()
        return subprocess.CompletedProcess(command, 1 if gone else 0, "", "")

    def monitor(self, attach=True, timeout=30.0, port=PORT, **options):
        fakes = (
            (monitor_module.time, "monotonic", lambda: self.now),
            (monitor_module.time, "sleep", self.sleep),
            (os.path, "exists", lambda path: path in self.ports()),
            (wsl_usb, "find_usbipd", lambda: "usbipd"),
            (wsl_usb, "list_devices", self.list_devices),
            (wsl_usb, "run_usbipd", self.usbipd),
            (wsl_usb, "serial_ports", lambda: set(self.ports())),
            (wsl_usb, "port_attributes", self.attributes),
            (wsl_usb, "wait_for_access", lambda path: self.access.append(path) or True),
            (monitor_module, "launch_monitor", lambda tty, baud: self.opened.append((tty, *self.ports()[tty]))),
            (ui.log, "quiet", True),
        )
        patchers = [mock.patch.object(*fake) for fake in fakes]
        for patcher in patchers:
            patcher.start()
        try:
            busid = "2-2" if attach else None
            monitor_module.monitor_after_reset(
                port, baud=115200, timeout=timeout, attach=attach, busid=busid, **options
            )
        finally:
            for patcher in reversed(patchers):
                patcher.stop()


# The app updated over OTA resets, the bootloader waits 3 s, and the new app starts.
OTA = [(0.0, APP_ID), (0.3, None), (0.8, BOOTLOADER_ID), (3.8, None), (4.3, APP_ID)]
# The bootloader starts what it just flashed at once.
FLASHED = [(0.0, BOOTLOADER_ID), (0.3, None), (0.8, APP_ID)]
STUCK = [(0.0, APP_ID), (0.3, None), (0.8, BOOTLOADER_ID)]


class AfterResetInTime(unittest.TestCase):
    def assert_opens_the_app(self, board, by, attaches=1):
        self.assertEqual(board.opened, [(board.app_port, APP_ID, SERIAL)])
        self.assertIn(board.app_port, board.access)
        self.assertLessEqual(board.now, by)
        self.assertEqual([command[:2] for command in board.commands], [("attach", "2-2")] * attaches)

    def test_attach_opens_the_app_as_soon_as_it_is_there(self):
        for phases, by in ((OTA, 6.0), (FLASHED, 2.5)):
            with self.subTest(phases=phases):
                board = Board(phases)
                board.monitor()
                self.assert_opens_the_app(board, by)

    def test_another_device_is_not_taken_for_the_board(self):
        for vid, pid, attached in (("cafe", "1001", False), ("cafe", "1001", True), ("2e8a", "000c", False)):
            with self.subTest(vid=vid, pid=pid, attached=attached):
                board = Board(OTA, others=[wsl_usb.UsbDevice("1-1", vid, pid, "USB Serial Device", True, attached)])
                board.monitor()
                self.assert_opens_the_app(board, 6.0)

    def test_an_identical_board_is_told_apart_without_serial_numbers(self):
        twin = wsl_usb.UsbDevice("1-1", *APP_ID, "USB Serial Device", True, True)
        board = Board(OTA, others=[twin], serial="", late_listing=(2.0, True))  # usbipd's older text list has none
        board.monitor()
        self.assert_opens_the_app(board, 6.0)

    def test_an_attach_that_lands_on_the_bootloader_is_not_opened(self):
        board = Board(OTA, late_listing=(1.0, False))  # the old app, listed as free: the attach then gets the bootloader
        board.monitor()
        self.assert_opens_the_app(board, 7.0, attaches=len(board.commands))
        self.assertGreater(len(board.commands), 1)

    def test_the_old_app_still_listed_as_attached_is_waited_out(self):
        board = Board(OTA, late_listing=(2.0, True))
        board.monitor()
        self.assert_opens_the_app(board, 6.0)

    def test_a_device_that_windows_has_not_identified_is_left_alone(self):
        board = Board([(0.0, APP_ID), (0.3, None), (0.8, ("0000", "0002")), (1.5, APP_ID)])
        board.monitor()
        self.assert_opens_the_app(board, 3.5)  # and no bind, which could ask for permission

    def test_auto_attach_needs_no_attach_of_ours(self):
        for phases, by in ((OTA, 5.5), (FLASHED, 2.0)):
            for port in (PORT, "/dev/ttyACM2"):
                with self.subTest(phases=phases, port=port):
                    board = Board(phases, auto_attach=True, app_port=port)
                    board.monitor()
                    self.assert_opens_the_app(board, by, attaches=0)

    def test_a_renumbered_port_without_a_serial_number_is_used_after_a_while(self):
        board = Board(FLASHED, auto_attach=True, app_port="/dev/ttyACM2", serial="")
        board.monitor()
        self.assert_opens_the_app(board, 6.5, attaches=0)
        self.assertGreaterEqual(board.now, monitor_module.RENUMBERED_PORT_S)

    def test_the_old_app_does_not_use_up_that_time(self):
        # The old app is listed for 4 s and the new one needs 0.5 s: only together is that long enough to take the twin.
        twin = wsl_usb.UsbDevice("1-1", *APP_ID, "USB Serial Device", True, True)
        phases = [(0.0, APP_ID), (0.3, BOOTLOADER_ID), (5.0, APP_ID)]
        board = Board(phases, auto_attach=True, others=[twin], serial="", late_listing=(4.0, True))
        with mock.patch.object(monitor_module, "RENUMBERED_PORT_S", 4.2):
            board.monitor()
        self.assert_opens_the_app(board, 6.0, attaches=0)

    def test_two_identical_boards_without_serial_numbers_are_not_guessed_at(self):
        twin = wsl_usb.UsbDevice("1-1", *APP_ID, "USB Serial Device", True, True)
        board = Board(FLASHED, auto_attach=True, others=[twin], serial="", app_port="/dev/ttyACM2")
        with self.assertRaises(ui.ToolError):
            board.monitor(timeout=20.0)
        self.assertEqual(board.opened, [])

    def test_a_device_attached_without_a_port_is_given_up_on(self):
        board = Board([(0.0, APP_ID), (0.3, APP_ID)], late_listing=(999.0, True))
        with self.assertRaises(ui.ToolError) as caught:
            board.monitor(timeout=10.0)
        self.assertIn("did not appear in WSL", str(caught.exception))
        self.assertLess(board.now, 14.0)

    def test_without_attach_the_bootloader_port_is_passed_over(self):
        for phases, by in ((OTA, 5.5), (FLASHED, 2.0)):
            with self.subTest(phases=phases):
                board = Board(phases, auto_attach=True)
                board.monitor(attach=False)
                self.assert_opens_the_app(board, by, attaches=0)

    def test_the_boot_window_does_not_count_as_time_out(self):
        board = Board(OTA)
        board.monitor(timeout=2.0)
        self.assert_opens_the_app(board, 6.0)

    def test_a_board_that_stays_in_a_bootloader_is_named(self):
        for attach, usb_id, message, hint in (
            (True, BOOTLOADER_ID, "bootloader (cafe:1011) is still", "slot status"),
            (False, BOOTLOADER_ID, "still the bootloader (cafe:1011)", "slot status"),
            (True, ("2e8a", "0003"), "BOOTSEL mode", "without holding BOOTSEL"),
        ):
            with self.subTest(attach=attach, usb_id=usb_id):
                board = Board([(0.0, APP_ID), (0.3, None), (0.8, usb_id)], auto_attach=True)
                with self.assertRaises(ui.ToolError) as caught:
                    board.monitor(attach=attach, timeout=5.0)
                self.assertIn(message, str(caught.exception))
                self.assertIn(hint, caught.exception.hint)
                self.assertEqual(board.opened, [])
                self.assertLess(board.now, 10.0)

    def test_another_boards_bootloader_is_not_blamed(self):
        other = wsl_usb.UsbDevice("1-1", *BOOTLOADER_ID, "USB Serial Device", True, False)
        with self.assertRaises(ui.ToolError) as caught:
            Board([(0.0, APP_ID), (0.3, None)], others=[other]).monitor(timeout=5.0)
        self.assertNotIn("bootloader", str(caught.exception))

    def test_a_uart_adapter_is_opened_at_once(self):
        board = Board([(0.0, ("10c4", "ea60"))])
        board.monitor(uart=True)
        self.assertEqual(([port for port, *_ in board.opened], board.now), ([PORT], 0.0))

    def test_a_port_that_never_goes_away_is_pointed_out(self):
        board = Board([(0.0, APP_ID)])
        with mock.patch.object(ui.Phase, "warn", autospec=True) as warn:
            board.monitor()
        self.assertIn("did the board restart?", warn.call_args.args[1])


class FlashHandsOver(unittest.TestCase):
    """What scripts/flash tells the monitor, with the board, the attach and the install replaced by fakes."""

    def flash(self, *options, own_port=True, port="/dev/ttyACM0", attach=True):
        loader = importlib.machinery.SourceFileLoader("flash_script", str(ROOT / "scripts" / "flash"))
        flash = importlib.util.module_from_spec(importlib.util.spec_from_loader("flash_script", loader))
        with mock.patch.object(sys, "dont_write_bytecode", True):
            loader.exec_module(flash)
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "app.bin"
            image.write_bytes(b"\x00" * 16)
            args = flash.build_parser().parse_args([*(["--attach"] if attach else []), *options, str(image)])
            fakes = (
                (flash.wsl_usb, "attach_pico", lambda args, hint: ("2-2", port)),
                (flash.wsl_usb, "is_board_port", lambda path: own_port),
                (flash, "PosixSerial", mock.MagicMock()),
                (flash.bootproto, "sync_ping", lambda *args: (1, 0x10010000, 1 << 20, 256, 4096)),
                (flash.bootproto, "report_last_fault", lambda *args: None),
                (flash, "read_table", lambda port: None),
                (flash.bootflash, "install", lambda *args: ""),
                (flash.log, "quiet", True),
            )
            patchers = [mock.patch.object(*fake) for fake in fakes]
            for patcher in patchers:
                patcher.start()
                self.addCleanup(patcher.stop)
            with mock.patch.object(flash.monitor, "monitor_after_reset") as monitor_after_reset:
                flash.flash_serial(args, None if attach else port, image, 0.0)
        return monitor_after_reset.call_args

    def test_the_bus_id_the_board_was_flashed_on(self):
        call = self.flash("--monitor")
        self.assertEqual(call.args, ("/dev/ttyACM0",))
        self.assertEqual((call.kwargs["attach"], call.kwargs["busid"], call.kwargs["uart"]), (True, "2-2", False))

    def test_monitor_uart_is_only_for_an_adapter(self):
        self.assertFalse(self.flash("--monitor-uart", own_port=True).kwargs["uart"])
        self.assertTrue(self.flash("--monitor-uart", own_port=False).kwargs["uart"])

    def test_a_link_is_resolved_before_the_reset(self):
        with tempfile.TemporaryDirectory() as directory:
            node, link = Path(directory).resolve() / "ttyACM0", Path(directory) / "usb-Consulate-if00"
            node.write_text("")
            link.symlink_to(node)
            self.assertEqual(self.flash("--monitor", port=str(link), attach=False).args, (str(node),))

    def test_flashed_through_an_adapter_the_boards_own_port_is_looked_for(self):
        call = self.flash("--monitor", own_port=False)
        self.assertEqual((call.args, call.kwargs["busid"], call.kwargs["uart"]), ((None,), None, False))
        self.assertEqual(self.flash("--monitor-uart", own_port=False).args, ("/dev/ttyACM0",))
        self.assertEqual(self.flash("--monitor", own_port=False, attach=False).args, ("/dev/ttyACM0",))

    def test_no_monitor_unless_asked(self):
        self.assertIsNone(self.flash())


class AttachDevice(unittest.TestCase):
    """attach_device, which every --attach uses, with usbipd and the ports in WSL replaced by fakes."""

    def attach(self, before, after=None, attached=False, serial=SERIAL):
        """`before` and `after` the attach: port -> (USB ID, serial number)."""
        now = [0.0]
        ports = [dict(before)]

        def usbipd(command):
            ports[0] = dict(after)
            return subprocess.CompletedProcess(command, 0, "", "")

        def attributes(path, names):
            usb_id, port_serial = ports[0].get(path, (None, None))
            return usb_id and ((port_serial,) if names == ("serial",) else usb_id)

        fakes = (
            (wsl_usb.time, "monotonic", lambda: now[0]),
            (wsl_usb.time, "sleep", lambda seconds: now.__setitem__(0, now[0] + seconds)),
            (os.path, "exists", lambda path: path in ports[0]),
            (wsl_usb, "run_usbipd", usbipd),
            (wsl_usb, "serial_ports", lambda: set(ports[0])),
            (wsl_usb, "port_attributes", attributes),
            (wsl_usb, "wait_for_access", lambda path: True),
            (ui.log, "quiet", True),
        )
        patchers = [mock.patch.object(*fake) for fake in fakes]
        for patcher in patchers:
            patcher.start()
        try:
            tty = wsl_usb.attach_device("usbipd", wsl_usb.UsbDevice("2-2", *APP_ID, "", True, attached, serial))
        finally:
            for patcher in reversed(patchers):
                patcher.stop()
        return tty, now[0]

    MINE, TWIN = (APP_ID, SERIAL), (APP_ID, OTHER_SERIAL)

    def test_an_attached_board_is_found_at_once_next_to_its_twin(self):
        self.assertEqual(self.attach({PORT: self.TWIN, OTHER_PORT: self.MINE}, attached=True), (OTHER_PORT, 0.0))

    def test_an_unrelated_port_that_appears_as_well_is_not_taken(self):
        adapter = (("10c4", "ea60"), "1")
        self.assertEqual(self.attach({}, {PORT: adapter, OTHER_PORT: self.MINE})[0], OTHER_PORT)

    def test_a_port_that_came_back_under_its_old_name_is_found_by_serial_number(self):
        self.assertEqual(self.attach({PORT: self.MINE}, {PORT: self.MINE})[0], PORT)

    def test_the_port_of_another_board_is_not_taken_when_none_appears(self):
        for serial in (SERIAL, ""):
            with self.subTest(serial=serial):
                self.assertIsNone(self.attach({PORT: self.TWIN}, {PORT: self.TWIN}, serial=serial)[0])

    def test_twins_without_a_serial_number_are_not_guessed_between(self):
        with self.assertRaises(ui.ToolError) as caught:
            self.attach({PORT: self.TWIN, OTHER_PORT: self.MINE}, attached=True, serial="")
        self.assertIn(f"{PORT}, {OTHER_PORT}", caught.exception.hint)
        self.assertEqual(self.attach({PORT: self.MINE}, attached=True, serial=""), (PORT, 0.0))


class PortKinds(unittest.TestCase):
    def test_the_boards_own_port(self):
        for usb_id, own in (
            (("cafe", "1001"), True), (("cafe", "1011"), True), (("2e8a", "000a"), True), (("cafe", "4001"), False),
            (("2e8a", "000c"), False), (("2e8a", "0004"), False), (("10c4", "ea60"), False), (None, False),
        ):
            with self.subTest(usb_id=usb_id), mock.patch.object(wsl_usb, "port_usb_id", lambda path: usb_id):
                self.assertEqual(wsl_usb.is_board_port("/dev/ttyACM0"), own)

    def test_the_serial_number_that_windows_lists(self):
        ids = [r"USB\VID_CAFE&PID_1001\E661AC8863189923", r"USB\VID_2E8A&PID_000A\6&2f0ab3c&0&2", None]
        state = json.dumps({"Devices": [{"BusId": f"1-{i}", "InstanceId": instance} for i, instance in enumerate(ids)]})
        with mock.patch.object(subprocess, "run", lambda *args, **kwargs: mock.Mock(returncode=0, stdout=state)):
            devices = wsl_usb.parse_usbipd_state("usbipd")
        self.assertEqual([d.serial for d in devices], [SERIAL, "", ""])  # one with "&" is made up by Windows

    def test_a_port_belongs_to_a_device_by_id_and_serial(self):
        def belongs(serial, port_id=APP_ID, port_serial=SERIAL, exists=True):
            values = {("idVendor", "idProduct"): port_id, ("serial",): port_serial and (port_serial,)}
            there = mock.patch.object(os.path, "exists", lambda path: exists)
            with there, mock.patch.object(wsl_usb, "port_attributes", lambda path, names: values[names]):
                return wsl_usb.is_port_of(PORT, wsl_usb.UsbDevice("2-2", *APP_ID, "", True, True, serial))

        self.assertTrue(belongs(SERIAL))
        self.assertFalse(belongs(OTHER_SERIAL))
        self.assertFalse(belongs(SERIAL, port_id=BOOTLOADER_ID))
        self.assertTrue(belongs(""))  # Windows does not say
        self.assertTrue(belongs(SERIAL, port_serial=None))  # nor does the device
        self.assertFalse(belongs(SERIAL, port_serial=None, exists=False))  # it just went away
        self.assertTrue(belongs("my_board", port_serial="my board"))

    def test_a_serial_number_that_tells_nothing_apart_is_none(self):
        for serial, usable in (("E661 AC", "e661_ac"), ("0" * 16, ""), ("6&2f0ab3c&0&2", ""), ("", "")):
            self.assertEqual(wsl_usb.usable_serial(serial), usable)

    def test_a_port_that_goes_away_during_the_check_is_not_the_app(self):
        there = iter([True, False])
        with mock.patch.object(wsl_usb, "port_usb_id", lambda path: None):
            with mock.patch.object(os.path, "exists", lambda path: next(there)):
                self.assertFalse(wsl_usb.is_app_port("/dev/ttyACM0"))


class PortUsbId(unittest.TestCase):
    """The USB device behind a port, on a copy of the sysfs layout."""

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
        return self.usb_id(f"/dev/{name}")

    def usb_id(self, path):
        return wsl_usb.port_attributes(path, ("idVendor", "idProduct"), str(self.root / "tty"))

    def test_acm_and_usb_ports(self):
        self.assertEqual(self.port("ttyACM90", self.usb / "1-1:1.0"), ("cafe", "1011"))
        self.assertEqual(self.port("ttyUSB90", self.usb / "1-1:1.0" / "ttyUSB90"), ("cafe", "1011"))

    def test_a_link_to_a_port_is_followed(self):
        self.port("ttyACM90", self.usb / "1-1:1.0")
        node, link = self.root / "ttyACM90", self.root / "usb-Consulate-if00"
        node.write_text("")
        link.symlink_to(node)
        self.assertEqual(self.usb_id(str(link)), ("cafe", "1011"))

    def test_a_device_that_is_going_away_is_not_taken_for_its_hub(self):
        hub = self.root / "devices" / "usb1" / "1-2"
        (hub / "1-2.1" / "1-2.1:1.0").mkdir(parents=True)
        (hub / "idVendor").write_text("1d6b\n")
        (hub / "idProduct").write_text("0002\n")
        self.assertIsNone(self.port("ttyACM90", hub / "1-2.1" / "1-2.1:1.0"))

    def test_other_ports_have_no_id(self):
        self.assertIsNone(self.port("ttyS90", self.root / "devices" / "platform" / "serial8250"))
        self.assertIsNone(self.usb_id("/dev/ttyACM91"))


if __name__ == "__main__":
    unittest.main()
