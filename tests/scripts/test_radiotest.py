"""scripts/radiotest without a board: how it reads what the board, Windows and ping say, and how checks are counted."""

import contextlib
import importlib.machinery
import importlib.util
import io
import os
import sys
import tempfile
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

    def test_the_network_is_forgotten_even_if_the_board_has_to_be_restarted(self):
        console = mock.Mock(text="")
        with mock.patch.object(radiotest.time, "sleep"), mock.patch.object(radiotest.swd, "reset_board") as reset:
            console.wait.side_effect = [None] * 6 + [mock.Mock()]
            self.assertTrue(radiotest.forget_network(mock.Mock(), console))
            reset.assert_called_once()
            console.wait.side_effect = None
            console.wait.return_value = None
            self.assertFalse(radiotest.forget_network(mock.Mock(), console))
            # Neither a probe nor a UART that fails may hide that the password is still there.
            reset.side_effect = radiotest.ToolError("openocd failed")
            self.assertFalse(radiotest.forget_network(mock.Mock(), console))
            console.port.write_all.side_effect = OSError(5, "Input/output error")
            self.assertFalse(radiotest.forget_network(mock.Mock(), console))

    def test_the_first_error_survives_a_network_that_is_not_forgotten(self):
        board = mock.Mock()
        board.start.return_value = mock.Mock(text="Running from slot A\n")
        for error in (radiotest.ToolError("no address", "come closer"), KeyboardInterrupt()):
            board.start.return_value.ask.side_effect = error
            with (
                mock.patch.object(radiotest, "PosixSerial"),
                mock.patch.object(radiotest, "forget_network", return_value=False),
                mock.patch.object(radiotest.log, "error") as said,
                self.assertRaises(type(error)) as raised,
            ):
                radiotest.check_ota(board, None)
            self.assertIs(raised.exception, error)
            said.assert_called_once_with(radiotest.NOT_FORGOTTEN)

    def test_the_nearest_device_with_the_service_is_the_pc(self):
        listing = (
            "3 device(s)\n   0  00:11:22:33:44:01   -40  Phone [180a]\n   1  00:11:22:33:44:02   -90  Gadget [c0d0]\n"
            "  12  00:11:22:33:44:03   -52  MY-PC [180a] [c0d0]\n"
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
        self.assertEqual(radiotest.network_number(row(3, "Caf.."), "Caf\u00e9"), "3")

    def test_ping(self):
        text = "50 packets transmitted, 49 received, 2% packet loss, time 9800ms\nrtt min/avg/max/mdev = 1.2/3.4/9.9/1.0 ms\n"
        self.assertEqual(radiotest.ping_result(text), (49, "3.4"))
        self.assertEqual(radiotest.ping_result("50 packets transmitted, 0 received"), (0, "-"))

    def test_the_password_is_not_shown(self):
        console = radiotest.Console(mock.Mock())
        console.secret = "hunter2hunter2"
        self.assertEqual(console.hide("typed hunter2hunter2"), "typed <password>")

    def test_a_password_that_the_board_cannot_take_is_refused_without_showing_it(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "password"
            path.touch(mode=0o600)
            args = mock.Mock(password_file=str(path), wifi="Home")
            path.write_bytes(b"correct horse\n")
            self.assertEqual(radiotest.read_password(args), "correct horse")
            for bad in (b"short", b"password1\nsecondline", "senha\u00e7secreta".encode(), b"senha\xe7secreta"):
                path.write_bytes(bad)
                with self.assertRaises(radiotest.ToolError) as caught:
                    radiotest.read_password(args)
                self.assertNotIn("se", str(caught.exception).replace("console does", ""))

    def test_an_address_is_taken_only_when_all_of_it_is_there(self):
        reads = [b"Try: ping 192.168.1", b".5", b"7\r\n"]
        console = radiotest.Console(mock.Mock(fd=0))
        with (
            mock.patch.object(radiotest.select, "select", return_value=([0], [], [])),
            mock.patch.object(radiotest.os, "read", side_effect=lambda *_: reads.pop(0)),
        ):
            self.assertEqual(console.wait(radiotest.ADDRESS_LINE, 5.0)[1], "192.168.1.57")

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
