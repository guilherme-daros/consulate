"""Terminal output shared by the host scripts (standard library only).

One look for every tool: a heading, then one line per step with a status tag, a short label, its values and how long
it took, and errors that say what to do next. ASCII only.

    flash  ShellApp.rpimg -> slot B

     [ ok ] Device     Pico on /dev/ttyACM0 (bootloader v2)
     [ ok ] Erase      8 sectors                                  0.32 s
     [ .. ] Write      18.4 KB  [###########---------]  59%

Colour means status, never decoration: green is done, yellow a warning or something in progress, red a failure, cyan a
value (an address, a path), grey detail, bold a heading or the result that matters. Colour and the in-place rewriting of
a running step happen only on a terminal; a pipe or a log file gets the same lines, one per finished step, without
escape codes. NO_COLOR turns colour off, FORCE_COLOR turns it on, --no-color does the first.

    log = ui.log                      # the shared instance
    ui.add_arguments(parser)          # -v / --verbose, -q / --quiet, --no-color
    ui.configure(args)                # after parse_args()

    log.heading("flash", "app.bin", "slot B")
    with log.phase("Erase") as step:
        ...
        step.ok("8 sectors")          # the time it took is added; leaving the block without it marks the step failed
    log.error("the signature does not match", hint="build with the key the bootloader trusts")
"""

import argparse
import os
import re
import sys
import threading
import time

_STYLES = {"bold": "1", "dim": "90", "red": "31", "green": "32", "yellow": "33", "cyan": "36"}
_ANSI = re.compile(r"\x1b\[[0-9;]*m")

LABEL_WIDTH = 10  # the step names ("Signature", "Activate") fit in this
TIMING_COLUMN = 58  # where a step's time starts, when the line before it is shorter

# A step that has run for a while shows a bouncing bar in its tag and a counting time, so it does not look stuck.
FRAMES = ("=   ", " =  ", "  = ", "   =", "  = ", " =  ")
FRAMES_PER_SECOND = 8
ANIMATE_AFTER = 0.3  # a step shorter than this keeps the still "[ .. ]"
COUNT_AFTER = 1.0  # from here on the time it has taken so far is shown, and counts up

_TAGS = {
    "run": ("[ .. ]", "dim"),
    "ok": ("[ ok ]", "green"),
    "warn": ("[warn]", "yellow"),
    "fail": ("[fail]", "red"),
    "skip": ("[skip]", "dim"),
}


def visible_len(text: str) -> int:
    """The width of `text` on screen: escape codes take no room."""
    return len(_ANSI.sub("", text))


def wants_color(stream, env=None) -> bool:
    """Colour on a terminal, unless NO_COLOR (any value) or TERM=dumb; FORCE_COLOR (not 0) turns it on anywhere."""
    env = os.environ if env is None else env
    if env.get("NO_COLOR"):
        return False
    if env.get("FORCE_COLOR") not in (None, "", "0"):
        return True
    return _is_terminal(stream) and env.get("TERM") != "dumb"


def _is_terminal(stream) -> bool:
    try:
        return bool(stream.isatty())
    except (AttributeError, ValueError):
        return False


def plural(count: int, word: str) -> str:
    """'1 sector', '8 sectors'."""
    return f"{count} {word}" if count == 1 else f"{count} {word}s"


def format_duration(seconds: float) -> str:
    return f"{seconds:.2f} s" if seconds < 10 else f"{seconds:.1f} s"


def format_size(count: int) -> str:
    """31248 -> '31.2 KB' (1 KB = 1024 B), small sizes in bytes."""
    return f"{count} B" if count < 1024 else f"{count / 1024.0:.1f} KB"


class Phase:
    """One step of a run. Finish it with ok / warn / fail / skip; as a context manager it is marked failed if the block
    ends with an exception that nobody finished it for (the exception goes on to whoever reports it)."""

    def __init__(self, log: "Ui", label: str, detail: str) -> None:
        self._log = log
        self.label = label
        self.detail = detail
        self.started = log._clock()
        self.finished = False
        self._percent = -1

    def __enter__(self) -> "Phase":
        return self

    def __exit__(self, exc_type, exc, tb) -> bool:
        if not self.finished:
            self.fail("interrupted" if exc_type is KeyboardInterrupt else "failed")
        return False

    def update(self, detail: str) -> None:
        """Changes what a running step says (a live terminal rewrites the line; a pipe says nothing yet)."""
        self.detail = detail
        self._log._redraw()

    def progress(self, done: int, total: int, text: str = "") -> None:
        """A running step with a bar. Redrawn only when the percentage moves."""
        percent = 100 if total <= 0 else min(100, done * 100 // total)
        if percent != self._percent:
            self._percent = percent
            self.update(f"{text}  {self._log.bar(done, total, 'yellow')} {percent:3d}%".strip())

    def ok(self, detail: str = "", took: bool = True) -> None:
        self._finish("ok", detail, took)

    def warn(self, detail: str = "", took: bool = True) -> None:
        self._finish("warn", detail, took)

    def fail(self, detail: str = "", took: bool = False) -> None:
        self._finish("fail", detail, took)

    def skip(self, detail: str = "") -> None:
        self._finish("skip", detail, False)

    def _finish(self, kind: str, detail: str, took: bool) -> None:
        if self.finished:
            return
        self.finished = True
        elapsed = self._log._clock() - self.started if took else None
        self._log._finish_phase(self, kind, detail or self.detail, elapsed)


class _Stream:
    """A stream that never raises on output: a closed stdout (None), a broken pipe (`| head`) or a full disk must not turn
    a status line into a traceback."""

    def __init__(self, stream) -> None:
        self._stream = stream

    def write(self, text: str) -> None:
        if self._stream is not None:
            try:
                self._stream.write(text)
            except (OSError, ValueError):
                pass

    def flush(self) -> None:
        if self._stream is not None:
            try:
                self._stream.flush()
            except (OSError, ValueError):
                pass

    def isatty(self) -> bool:
        return _is_terminal(self._stream)


class Ui:
    def __init__(
        self, out=None, err=None, *, color=None, verbose: bool = False, quiet: bool = False, live=None, animate=None,
        clock=time.monotonic,
    ):
        out = sys.stdout if out is None else out
        err = sys.stderr if err is None else err
        self.color_out = wants_color(out) if color is None else color
        self.color_err = wants_color(err) if color is None else color
        # A running step is rewritten in place only where there is a terminal to rewrite.
        self.live = (_is_terminal(out) and os.environ.get("TERM") != "dumb") if live is None else live
        self.out = _Stream(out)
        self.err = _Stream(err)
        self._clock = clock
        self._lock = threading.RLock()
        self._animate = self.live if animate is None else animate and self.live
        self._ticker = None
        self._stack: list = []  # the steps whose line is on screen without a newline: the last is the visible one
        self.verbose = verbose
        self.quiet = quiet

    # ---- styling -----------------------------------------------------------------------------------------------------

    def paint(self, text, *styles: str, err: bool = False) -> str:
        text = str(text)
        enabled = self.color_err if err else self.color_out
        if not enabled or not styles:
            return text
        codes = ";".join(_STYLES[s] for s in styles)
        return f"\x1b[{codes}m{text}\x1b[0m"

    def value(self, text) -> str:
        """An address, path, size or other value the eye looks for."""
        return self.paint(text, "cyan")

    def dim(self, text) -> str:
        return self.paint(text, "dim")

    def bold(self, text) -> str:
        return self.paint(text, "bold")

    def bar(self, done: int, total: int, style: str = "green", width: int = 20) -> str:
        filled = width if total <= 0 else min(width, done * width // total)
        return self.paint("[" + "#" * filled + "-" * (width - filled) + "]", style)

    @property
    def _running(self):
        return self._stack[-1] if self._stack else None

    # ---- plain lines -------------------------------------------------------------------------------------------------

    def _write(self, text: str, stream) -> None:
        """A whole line, kept clear of a running step's line."""
        with self._lock:
            running = self._running
            if running is not None and self.live:
                self.out.write("\r\x1b[K")
            stream.write(text + "\n")
            if running is not None and self.live:
                self.out.write(self._running_line(running))
            stream.flush()
            if stream is not self.out:
                self.out.flush()

    def heading(self, tool: str, subject: str = "", target: str = "") -> None:
        if self.quiet:
            return
        line = self.bold(tool)
        if subject:
            line += "  " + self.value(subject)
        if target:
            line += " -> " + self.bold(target)
        self._write(line + "\n", self.out)

    def note(self, text: str = "") -> None:
        if not self.quiet:
            self._write(text, self.out)

    def done(self, text: str) -> None:
        """The closing line of a run: what is now true."""
        if not self.quiet:
            self._write("\n" + text, self.out)

    def debug(self, text: str) -> None:
        """Detail from the tools underneath (usbipd, cmake); only with -v."""
        if self.verbose and not self.quiet:
            self._write("       " + self.dim(text), self.out)

    def warn(self, text: str, hint: str = "", lines=()) -> None:
        self._write(" " + self.paint("[warn]", "yellow", err=True) + " " + text, self.err)
        for extra in lines:
            self._write("        " + extra, self.err)
        if hint:
            self._write("        " + self.paint("hint:", "yellow", "bold", err=True) + " " + hint, self.err)

    def error(self, message: str, hint: str = "") -> None:
        """A failure, on stderr: what happened and, if known, what to do about it."""
        lines = str(message).splitlines() or [""]
        self._write(
            "   " + self.paint("error:", "red", "bold", err=True) + " " + lines[0],
            self.err,
        )
        for extra in lines[1:]:
            self._write("          " + extra, self.err)
        if hint:
            first, *rest = hint.splitlines() or [""]
            self._write("   " + self.paint("hint:", "yellow", "bold", err=True) + "  " + first, self.err)
            for extra in rest:
                self._write("          " + extra, self.err)

    def block(self, lines, *, err: bool = True, indent: int = 6) -> None:
        """Lines of output from another program (a compiler error, a test failure), set apart and dimmed."""
        stream = self.err if err else self.out
        for line in lines:
            self._write(" " * indent + self.paint(line.rstrip(), "dim", err=err), stream)

    # ---- steps -------------------------------------------------------------------------------------------------------

    def phase(self, label: str, detail: str = "") -> Phase:
        step = Phase(self, label, detail)
        if not self.quiet and self.live:
            with self._lock:
                if self._stack:
                    self.out.write("\r\x1b[K")  # a step inside a step: the outer one comes back when this one ends
                self._stack.append(step)
                self.out.write(self._running_line(step))
                self.out.flush()
                self._start_ticker()
        return step

    def _running_line(self, step: Phase) -> str:
        """A step that is still going: the still tag at first, then the bouncing bar and the time so far."""
        age = self._clock() - step.started
        frame = None
        if self._animate and age >= ANIMATE_AFTER:
            frame = FRAMES[int(age * FRAMES_PER_SECOND) % len(FRAMES)]
        line = self._phase_line("run", step.label, step.detail, None, frame)
        if age >= COUNT_AFTER:  # tenths of a second: hundredths would only flicker
            line += " " * max(2, TIMING_COLUMN - visible_len(line)) + self.dim(f"{age:.1f} s")
        return line

    def _start_ticker(self) -> None:
        """Redraws the running step a few times a second. Ends by itself when no step is running."""
        if not self._animate or self._ticker is not None:
            return
        self._ticker = threading.Thread(target=self._tick_loop, name="ui-ticker", daemon=True)
        self._ticker.start()

    def _tick_loop(self) -> None:
        while True:
            time.sleep(1 / FRAMES_PER_SECOND)
            with self._lock:
                if not self._stack:
                    self._ticker = None
                    return
                self._redraw()

    def _phase_line(self, kind: str, label: str, detail: str, elapsed, frame=None) -> str:
        """The step's line, without a newline. `frame` replaces the dots of a running step with a frame of the bar."""
        tag, style = _TAGS[kind]
        if frame is not None:
            tag, style = "[" + frame + "]", "yellow"
        text = " " + self.paint(tag, style) + " " + f"{label:<{LABEL_WIDTH}} " + detail
        if elapsed is not None and elapsed >= 0.005:
            text += " " * max(2, TIMING_COLUMN - visible_len(text)) + self.dim(format_duration(elapsed))
        return text

    def _redraw(self) -> None:
        with self._lock:
            step = self._running
            if step is not None and self.live and not self.quiet:
                self.out.write("\r\x1b[K" + self._running_line(step))
                self.out.flush()

    def _finish_phase(self, step: Phase, kind: str, detail: str, elapsed) -> None:
        with self._lock:
            was_running = step in self._stack
            if was_running:
                self._stack.remove(step)
            outer = self._running
            if self.quiet and kind not in ("warn", "fail"):
                if was_running and self.live:
                    self.out.write("\r\x1b[K")
                return
            clear = "\r\x1b[K" if was_running and self.live else ""
            self.out.write(clear + self._phase_line(kind, step.label, detail, elapsed) + "\n")
            if outer is not None and self.live and not self.quiet:
                self.out.write(self._running_line(outer))
            self.out.flush()

    # ---- tables ------------------------------------------------------------------------------------------------------

    def table(self, headers, rows, *, marker_width: int = 2) -> None:
        """Aligned columns under a grey header. Cells may carry colour; `marker_width` leaves room for a '>' column
        that the caller puts in front of the first cell."""
        widths = [visible_len(h) for h in headers]
        for row in rows:
            for i, cell in enumerate(row):
                widths[i] = max(widths[i], visible_len(str(cell)))

        def line(cells) -> str:
            parts = []
            for i, cell in enumerate(cells):
                cell = str(cell)
                parts.append(cell + " " * (widths[i] - visible_len(cell)))
            return " ".join(parts).rstrip()

        self._write(" " * (1 + marker_width) + self.dim(line(headers)), self.out)
        for row in rows:
            self._write(" " * (1 + marker_width) + line(row), self.out)

    def fields(self, pairs, indent: int = 2) -> None:
        """label / value pairs with the labels aligned."""
        width = max((len(label) for label, _ in pairs), default=0)
        for label, value in pairs:
            self._write(" " * indent + f"{label:<{width}}  {value}", self.out)


log = Ui()


def add_arguments(parser: argparse.ArgumentParser) -> None:
    group = parser.add_argument_group("output")
    group.add_argument("-v", "--verbose", action="store_true", help="also show what the tools underneath say")
    group.add_argument("-q", "--quiet", action="store_true", help="only warnings, errors and results")
    group.add_argument("--no-color", action="store_true", help="no colour (NO_COLOR does the same)")


def configure(args: argparse.Namespace) -> Ui:
    """Applies the options from add_arguments to the shared instance."""
    log.verbose = bool(getattr(args, "verbose", False))
    log.quiet = bool(getattr(args, "quiet", False))
    if getattr(args, "no_color", False):
        log.color_out = log.color_err = False
    return log


class ToolError(Exception):
    """A failure with something to do about it: the message says what happened, the hint what to try."""

    def __init__(self, message: str, hint: str = "") -> None:
        super().__init__(message)
        self.hint = hint


def run(main) -> None:
    """The end of every script: runs `main`, and turns what escapes it into one `error:` (with its hint) and exit status 1
    (130 for ctrl-C). `-v` adds the traceback of an error nobody expected."""
    try:
        main()
    except KeyboardInterrupt:
        log.warn("interrupted")
        sys.exit(130)
    except ToolError as exc:
        log.error(str(exc), exc.hint)
        sys.exit(1)
    except Exception as exc:  # timeouts, OS errors, a protocol mismatch: say what, not a traceback
        log.error(str(exc) or type(exc).__name__)
        if log.verbose:
            import traceback

            traceback.print_exc()
        sys.exit(1)
