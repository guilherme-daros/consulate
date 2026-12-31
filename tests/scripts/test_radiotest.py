"""scripts/radiotest without a board: how it reads what the board, Windows and ping say, and how checks are counted."""

import contextlib
import importlib.machinery
import importlib.util
import io
import os
import sys
import unittest
from pathlib import Path
from unittest import mock

os.environ.pop("FORCE_COLOR", None)
os.environ["NO_COLOR"] = "1"

ROOT = Path(__file__).resolve().parents[2]
sys.dont_write_bytecode = True
loader = importlib.machinery.SourceFileLoader("radiotest", str(ROOT / "scripts" / "radiotest"))
spec = importlib.util.spec_from_loader("radiotest", loader)
radiotest = importlib.util.module_from_spec(spec)
loader.exec_module(radiotest)


def good_client() -> dict[str, str]:
    lines = ["first.led-before-pairing ProtocolError", "first.pairing Paired"]
    for round_ in ("first", "again"):
        lines += [f"{round_}.{key} Success" for key in ("services", "temperature", "led-write-1", "led-write-0", "subscribe")]
        lines += [f"{round_}.led-read-1 01", f"{round_}.led-read-0 00", f"{round_}.notifications 2"]
    return radiotest.parse_facts(lines)


class RadioTest(unittest.TestCase):
    def test_what_the_pc_saw(self):
        self.assertEqual(radiotest.client_problem(good_client()), "")
        self.assertIn("missing", radiotest.client_problem({}))
        self.assertEqual(radiotest.client_problem({"error": "no device"}), "no device")
        # The protected LED must be refused before pairing.
        self.assertIn("led-before-pairing", radiotest.client_problem(good_client() | {"first.led-before-pairing": "Success"}))
        self.assertIn("led-read-1", radiotest.client_problem(good_client() | {"again.led-read-1": "00"}))
        self.assertIn("again", radiotest.client_problem(good_client() | {"again.notifications": "0"}))

    def test_the_nearest_device_with_the_service_is_the_pc(self):
        listing = (
            "3 device(s)\n   0  00:11:22:33:44:01   -40  Phone [180a]\n   1  00:11:22:33:44:02   -90  Gadget [fff0]\n"
            "  12  00:11:22:33:44:03   -52  MY-PC [180a] [fff0]\n"
        )
        self.assertEqual(radiotest.strongest_with_service(listing), "12")
        self.assertIsNone(radiotest.strongest_with_service("0 device(s)\n"))

    def test_a_network_is_found_by_its_whole_name(self):
        def row(number, name):
            return f"  {number:>2}  {name:<32}  -50 dBm  WPA2\n"

        listing = row(0, "Home 5G") + row(1, "Home") + row(12, "Caf.")
        self.assertEqual(radiotest.network_number(listing, "Home"), "1")
        self.assertEqual(radiotest.network_number(listing, "Caf."), "12")
        self.assertIsNone(radiotest.network_number(listing, "Cafe"))

    def test_ping(self):
        text = "50 packets transmitted, 49 received, 2% packet loss, time 9800ms\nrtt min/avg/max/mdev = 1.2/3.4/9.9/1.0 ms\n"
        self.assertEqual(radiotest.ping_result(text), (49, "3.4"))
        self.assertEqual(radiotest.ping_result("50 packets transmitted, 0 received"), (0, "-"))

    def test_the_password_is_not_shown(self):
        console = radiotest.Console(mock.Mock())
        console.secret = "hunter2hunter2"
        self.assertEqual(console.hide("typed hunter2hunter2"), "typed <password>")

    def test_a_check_that_fails_does_not_stop_the_rest_and_no_bluetooth_is_a_skip(self):
        def fails(board, ble):
            radiotest.expect(False, "saw something else")

        out, err = io.StringIO(), io.StringIO()
        checks = {"peripheral": fails, "central": lambda board, ble: "fine", "wifi": lambda board, ble: "fine"}
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err), mock.patch.dict(radiotest.CHECKS, checks):
            radiotest.log.out, radiotest.log.err = out, err
            self.assertEqual(radiotest.run_checks(mock.Mock(), list(checks), mock.Mock(), ""), (1, 0))
            self.assertEqual(radiotest.run_checks(mock.Mock(), list(checks), None, "not WSL2"), (0, 2))
        self.assertIn("saw something else", err.getvalue())
        self.assertIn("not WSL2", out.getvalue())


if __name__ == "__main__":
    unittest.main()
