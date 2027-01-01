"""scripts/internal/ui.py: plain output on a pipe, colour only where asked for, live steps only on a terminal."""

import argparse
import io
import re
import sys
import time
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts" / "internal"))
import ui  # noqa: E402

ESCAPE = re.compile(r"\x1b")


class FakeTerminal(io.StringIO):
    def isatty(self):
        return True


class Clock:
    """Stands still unless a test moves it: on a busy machine a step takes long enough to show its time."""

    def __init__(self):
        self.now = 100.0

    def __call__(self):
        return self.now


def make(**kwargs):
    out, err = io.StringIO(), io.StringIO()
    return ui.Ui(out, err, **{"color": False, "live": False, "clock": Clock(), **kwargs}), out, err


class PlainOutput(unittest.TestCase):
    def test_a_finished_step_is_one_line_with_a_tag_a_label_and_detail(self):
        log, out, _ = make()
        with log.phase("Erase") as step:
            step.ok("8 sectors")
        self.assertEqual(out.getvalue(), " [ ok ] Erase      8 sectors\n")

    def test_a_step_that_took_time_shows_it_in_a_column(self):
        log, out, _ = make()
        step = log.phase("Write")
        step.started -= 2.5
        step.ok("31.2 KB")
        line = out.getvalue().rstrip("\n")
        self.assertTrue(line.endswith("2.50 s"), line)
        self.assertEqual(line.index("2.50 s"), ui.TIMING_COLUMN)

    def test_a_block_left_by_an_exception_is_marked_failed_and_the_exception_goes_on(self):
        log, out, _ = make()
        with self.assertRaises(ValueError):
            with log.phase("Signature"):
                raise ValueError("boom")
        self.assertIn("[fail] Signature  failed", out.getvalue())

    def test_a_step_finished_by_hand_is_not_marked_again_when_the_block_ends(self):
        log, out, _ = make()
        with self.assertRaises(ValueError):
            with log.phase("Signature") as step:
                step.fail("rejected by the device")
                raise ValueError("boom")
        self.assertEqual(out.getvalue().count("[fail]"), 1)
        self.assertIn("rejected by the device", out.getvalue())

    def test_a_pipe_gets_no_running_lines_and_no_escape_codes(self):
        log, out, _ = make()
        step = log.phase("Write")
        step.progress(5, 10, "31.2 KB")
        step.ok("done")
        self.assertEqual(out.getvalue().count("\n"), 1)
        self.assertFalse(ESCAPE.search(out.getvalue()))

    def test_errors_go_to_stderr_with_the_hint_under_them(self):
        log, out, err = make()
        log.error("the signature does not match", hint="build with the key the bootloader trusts")
        self.assertEqual(out.getvalue(), "")
        self.assertEqual(
            err.getvalue(),
            "   error: the signature does not match\n   hint:  build with the key the bootloader trusts\n",
        )

    def test_a_multi_line_error_is_indented_under_the_first_line(self):
        log, _, err = make()
        log.error("first\nsecond", hint="one\ntwo")
        self.assertEqual(err.getvalue().splitlines(), ["   error: first", "          second", "   hint:  one", "          two"])

    def test_quiet_hides_progress_and_success_but_not_warnings_or_errors(self):
        log, out, err = make(quiet=True)
        log.heading("tool", "file", "target")
        log.note("a note")
        with log.phase("Erase") as step:
            step.ok("8 sectors")
        log.phase("Boot").warn("late")
        log.warn("careful")
        log.error("broken")
        self.assertNotIn("Erase", out.getvalue())
        self.assertNotIn("tool", out.getvalue())
        self.assertIn("[warn] Boot", out.getvalue())
        self.assertIn("careful", err.getvalue())
        self.assertIn("broken", err.getvalue())

    def test_debug_lines_need_verbose(self):
        log, out, _ = make()
        log.debug("usbipd: info")
        self.assertEqual(out.getvalue(), "")
        log, out, _ = make(verbose=True)
        log.debug("usbipd: info")
        self.assertIn("usbipd: info", out.getvalue())

    def test_table_columns_line_up_and_ignore_colour_codes_when_measuring(self):
        log, out, _ = make(color=True)
        log.table(["SLOT", "STATE"], [["> A", log.paint("trial", "yellow")], ["  B", "confirmed"]], marker_width=0)
        plain = re.sub(r"\x1b\[[0-9;]*m", "", out.getvalue()).splitlines()
        self.assertEqual([line.index("trial") if "trial" in line else line.index("confirmed") for line in plain[1:]], [6, 6])

    def test_plurals(self):
        self.assertEqual(ui.plural(1, "sector"), "1 sector")
        self.assertEqual(ui.plural(8, "sector"), "8 sectors")
        self.assertEqual(ui.plural(0, "sector"), "0 sectors")

    def test_sizes_and_durations(self):
        self.assertEqual(ui.format_size(512), "512 B")
        self.assertEqual(ui.format_size(31248), "30.5 KB")
        self.assertEqual(ui.format_duration(0.349), "0.35 s")
        self.assertEqual(ui.format_duration(12.34), "12.3 s")


class Colour(unittest.TestCase):
    def test_forced_colour_wraps_and_resets(self):
        log, _, _ = make(color=True)
        self.assertEqual(log.paint("ok", "green"), "\x1b[32mok\x1b[0m")
        self.assertEqual(log.paint("hint", "yellow", "bold"), "\x1b[33;1mhint\x1b[0m")

    def test_status_tags_carry_their_colour(self):
        log, out, _ = make(color=True)
        log.phase("Erase").ok("x")
        log.phase("Erase").warn("x")
        log.phase("Erase").fail("x")
        self.assertIn("\x1b[32m[ ok ]", out.getvalue())
        self.assertIn("\x1b[33m[warn]", out.getvalue())
        self.assertIn("\x1b[31m[fail]", out.getvalue())

    def test_the_environment_decides_when_nobody_asked(self):
        terminal, pipe = FakeTerminal(), io.StringIO()
        self.assertTrue(ui.wants_color(terminal, {}))
        self.assertFalse(ui.wants_color(pipe, {}))
        self.assertFalse(ui.wants_color(terminal, {"NO_COLOR": "1"}))
        self.assertFalse(ui.wants_color(terminal, {"TERM": "dumb"}))
        self.assertTrue(ui.wants_color(pipe, {"FORCE_COLOR": "1"}))
        self.assertFalse(ui.wants_color(pipe, {"FORCE_COLOR": "0"}))
        self.assertFalse(ui.wants_color(pipe, {"FORCE_COLOR": "1", "NO_COLOR": "1"}))  # NO_COLOR wins

    def test_a_stream_without_isatty_is_not_a_terminal(self):
        class Bare:
            pass

        self.assertFalse(ui.wants_color(Bare(), {}))


class LiveTerminal(unittest.TestCase):
    def test_a_running_step_is_rewritten_in_place_and_settles_on_one_line(self):
        out = FakeTerminal()
        log = ui.Ui(out, io.StringIO(), color=False, live=True, clock=Clock())
        step = log.phase("Write", "start")
        step.progress(5, 10, "31.2 KB")
        step.progress(10, 10, "31.2 KB")
        step.ok("31.2 KB")
        text = out.getvalue()
        self.assertIn("[ .. ] Write", text)
        self.assertIn("[##########----------]  50%", text)
        self.assertTrue(text.splitlines()[-1].endswith("[ ok ] Write      31.2 KB"), text.splitlines()[-1])
        self.assertEqual(text.count("\n"), 1)  # everything before the last line was rewritten with \r

    def test_the_same_percentage_is_not_drawn_twice(self):
        out = FakeTerminal()
        log = ui.Ui(out, io.StringIO(), color=False, live=True, clock=Clock())
        step = log.phase("Write")
        step.progress(50, 100, "x")
        before = out.getvalue()
        step.progress(50, 100, "x")
        self.assertEqual(out.getvalue(), before)

    def test_a_message_in_the_middle_of_a_step_does_not_leave_it_half_drawn(self):
        out, err = FakeTerminal(), io.StringIO()
        log = ui.Ui(out, err, color=False, live=True, verbose=True, clock=Clock())
        step = log.phase("Erase", "8 sectors")
        log.debug("usbipd: attached")
        step.ok("done")
        lines = out.getvalue().replace("\x1b[K", "").split("\r")
        self.assertTrue(any("usbipd: attached" in piece for piece in lines))
        self.assertTrue(out.getvalue().rstrip("\n").splitlines()[-1].endswith("done"))


class NestedSteps(unittest.TestCase):
    def test_a_step_inside_a_step_never_shares_a_line_with_it(self):
        out = FakeTerminal()
        log = ui.Ui(out, io.StringIO(), color=False, live=True, clock=Clock())
        outer = log.phase("Monitor", "attaching the port")
        inner = log.phase("Attach", "2-2")
        inner.ok("2-2 -> /dev/ttyACM0")
        outer.ok("monitoring")
        shown = out.getvalue().replace("\x1b[K", "")
        for piece in shown.split("\r"):  # every redraw is one step, at most one tag per drawn line
            for line in piece.split("\n"):
                self.assertLessEqual(len(re.findall(r"\[ (?:\.\.|ok) \]", line)), 1, repr(line))
        lines = shown.rstrip("\n").split("\n")
        self.assertTrue(lines[-1].split("\r")[-1].endswith("[ ok ] Monitor    monitoring"), lines[-1])
        self.assertTrue(any(line.split("\r")[-1].endswith("[ ok ] Attach     2-2 -> /dev/ttyACM0") for line in lines))

    def test_the_outer_step_is_drawn_again_when_the_inner_one_ends(self):
        out = FakeTerminal()
        log = ui.Ui(out, io.StringIO(), color=False, live=True, clock=Clock())
        outer = log.phase("Monitor", "waiting")
        log.phase("Attach").ok("done")
        outer.update("still waiting")
        self.assertTrue(out.getvalue().replace("\x1b[K", "").split("\r")[-1].startswith(" [ .. ] Monitor    still waiting"))
        outer.ok("monitoring")


class Manual(ui.Ui):
    """A live Ui whose redraws the test makes itself, on a clock the test moves."""

    def _start_ticker(self):
        pass


def animated():
    clock, out = Clock(), FakeTerminal()
    return Manual(out, io.StringIO(), color=False, live=True, animate=True, clock=clock), out, clock


def last_drawn(out):
    return out.getvalue().replace("\x1b[K", "").split("\r")[-1]


class Animation(unittest.TestCase):
    def test_a_short_step_keeps_the_still_tag(self):
        log, out, clock = animated()
        log.phase("Erase", "8 sectors")
        clock.now += 0.2
        log._redraw()
        self.assertEqual(last_drawn(out), " [ .. ] Erase      8 sectors")

    def test_a_longer_step_shows_the_bouncing_bar(self):
        log, out, clock = animated()
        log.phase("Signature", "waiting")
        seen = []
        for _ in range(12):
            clock.now += 0.125
            log._redraw()
            if clock.now - 100.0 < 1.0:
                seen.append(last_drawn(out)[:8])
        self.assertIn(" [=   ] ", seen)
        self.assertIn(" [   =] ", seen)
        self.assertGreaterEqual(len(set(seen)), 4)  # it moves
        self.assertTrue(all(len(frame) == 8 for frame in seen))  # the tag is always six characters wide

    def test_the_time_so_far_counts_up_after_a_second(self):
        log, out, clock = animated()
        log.phase("Signature", "waiting")
        clock.now += 0.9
        log._redraw()
        self.assertNotIn(" s", last_drawn(out))
        clock.now += 1.3
        log._redraw()
        self.assertTrue(last_drawn(out).rstrip().endswith("2.2 s"), last_drawn(out))
        self.assertIn("Signature  waiting", last_drawn(out))

    def test_a_finished_step_settles_on_its_tag_and_final_time(self):
        log, out, clock = animated()
        step = log.phase("Signature")
        clock.now += 2.5
        log._redraw()
        step.ok("Ed25519")
        self.assertTrue(last_drawn(out).startswith(" [ ok ] Signature  Ed25519"), last_drawn(out))
        self.assertTrue(last_drawn(out).rstrip().endswith(ui.format_duration(2.5)))

    def test_nothing_animates_on_a_pipe_or_when_quiet(self):
        for kwargs in ({"live": False}, {"live": True, "quiet": True}):
            out, clock = FakeTerminal(), Clock()
            log = Manual(out, io.StringIO(), color=False, animate=True, clock=clock, **kwargs)
            step = log.phase("Erase")
            clock.now += 5
            log._redraw()
            step.ok("done")
            self.assertNotIn("[=", out.getvalue())

    def test_the_ticker_redraws_a_running_step_and_ends_with_it(self):
        out = FakeTerminal()
        log = ui.Ui(out, io.StringIO(), color=False, live=True, animate=True)
        step = log.phase("Wait", "for the board")
        deadline = time.monotonic() + 3
        while "[=" not in out.getvalue() and "[ =" not in out.getvalue() and time.monotonic() < deadline:
            time.sleep(0.05)
        step.ok("done")
        self.assertRegex(out.getvalue(), r"\[ ?=")
        ticker = log._ticker
        if ticker is not None:
            ticker.join(2)
        self.assertIsNone(log._ticker)
        self.assertTrue(last_drawn(out).startswith(" [ ok ] Wait"), last_drawn(out))


class OutputThatFails(unittest.TestCase):
    def test_a_closed_stdout_does_not_turn_an_error_into_a_traceback(self):
        err, saved = io.StringIO(), sys.stdout
        sys.stdout = None
        try:
            log = ui.Ui(None, err, color=False, live=False)
            log.phase("Erase").ok("done")
            log.error("it broke", "try again")
        finally:
            sys.stdout = saved
        self.assertIn("error: it broke", err.getvalue())

    def test_a_broken_pipe_is_ignored(self):
        log = ui.Ui(_Broken(), _Broken(), color=False, live=False)
        log.heading("tool", "x")
        log.phase("Erase").ok("done")
        log.error("it broke")

    def test_quiet_wins_over_verbose(self):
        log, out, _ = make(verbose=True, quiet=True)
        log.debug("chatter")
        self.assertEqual(out.getvalue(), "")


class _Broken(io.StringIO):
    def write(self, text):
        raise BrokenPipeError(32, "Broken pipe")

    def flush(self):
        raise BrokenPipeError(32, "Broken pipe")


class Arguments(unittest.TestCase):
    def test_the_shared_options_configure_the_shared_instance(self):
        parser = argparse.ArgumentParser()
        ui.add_arguments(parser)
        saved = (ui.log.verbose, ui.log.quiet, ui.log.color_out, ui.log.color_err)
        try:
            ui.configure(parser.parse_args(["-v", "--no-color"]))
            self.assertTrue(ui.log.verbose)
            self.assertFalse(ui.log.quiet)
            self.assertFalse(ui.log.color_out or ui.log.color_err)
        finally:
            ui.log.verbose, ui.log.quiet, ui.log.color_out, ui.log.color_err = saved


if __name__ == "__main__":
    unittest.main()
