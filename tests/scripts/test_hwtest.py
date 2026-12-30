"""scripts/hwtest without a board: how it reads what it sees, and how checks are counted."""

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
loader = importlib.machinery.SourceFileLoader("hwtest", str(ROOT / "scripts" / "hwtest"))
spec = importlib.util.spec_from_loader("hwtest", loader)
hwtest = importlib.util.module_from_spec(spec)
loader.exec_module(hwtest)


class HwTest(unittest.TestCase):
    def test_pasted_lines_are_counted_by_their_output(self):
        output = "pico> echo line0\r\nline0\r\npico> echo line1\r\nline1\r\npico> ece2\r\nUnknown\r\n"
        self.assertEqual(hwtest.lines_run(output, 3), 2)

    def test_openocd_words(self):
        text = "Info : x\n0x40014084: 0000001f \n\n0xd0000010: 00010000 \n"
        self.assertEqual(hwtest.parse_words(text), {0x40014084: 0x1F, 0xD0000010: 0x10000})

    def test_a_failed_check_does_not_stop_the_rest_and_a_skip_is_no_failure(self):
        def fails(board):
            hwtest.expect(False, "saw something else")

        board = mock.Mock()
        ran = []
        checks = (("One", fails), ("Two", lambda board: "SKIP: not this board"), ("Three", lambda board: ran.append(1) or "ok"))
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            hwtest.log.out, hwtest.log.err = out, err
            self.assertEqual(hwtest.run_checks(board, checks), (1, 1))
        self.assertEqual(ran, [1])
        self.assertIn("saw something else", err.getvalue())
        self.assertEqual(board.settle.call_count, 3)

    def test_a_trial_left_behind_is_confirmed_before_flashing(self):
        board = hwtest.Board("port", None)
        trial = {"active": 0, "slots": [{"state": "trial"}, {"state": "confirmed"}]}
        calls = mock.Mock()
        with mock.patch.object(board, "table", return_value=trial) as table, mock.patch.object(board, "flash") as flash:
            calls.attach_mock(table, "table")
            calls.attach_mock(flash, "flash")
            hwtest.restore(board)
        self.assertEqual(calls.mock_calls,
                         [mock.call.table(), mock.call.table(command_first="confirm"), mock.call.flash(hwtest.SHELL, "--no-trial")])


if __name__ == "__main__":
    unittest.main()
