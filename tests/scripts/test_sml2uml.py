"""scripts/sml2uml: the repository's own transition tables, the syntax it must survive, and what it writes."""

import importlib.machinery
import importlib.util
import os
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

os.environ.pop("FORCE_COLOR", None)  # the scripts are run in a pipe: plain lines, whatever the machine sets
os.environ["NO_COLOR"] = "1"

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "scripts" / "sml2uml"

loader = importlib.machinery.SourceFileLoader("sml2uml", str(SCRIPT))
spec = importlib.util.spec_from_loader("sml2uml", loader)
sml2uml = importlib.util.module_from_spec(spec)
sys.modules["sml2uml"] = sml2uml  # dataclass looks its module up
loader.exec_module(sml2uml)

# file -> machine, states, initial states (one for each region), external and internal transitions
TABLES = {
    "demo/uart_bootloader/Main.cpp": ("BootloaderStateMachine", 3, ["Startup"], 5, 7),
    "libs/rp2040/include/rp2040/hal/I2cSlaveMemEngine.hpp": ("I2cSlaveMemEngine", 3, ["Idle"], 15, 0),
    "libs/rp2040/include/rp2040/hal/UsbHostPort.hpp": ("UsbHostPortTransitionTable", 4, ["UsbHostPortDetached"], 11, 0),
    "libs/rp2040/include/rp2040/boot/UartBootFrame.hpp": ("FrameTransitionTable", 4, ["WaitMagic0"], 7, 2),
    "libs/wifi/include/wifi/Station.hpp": ("Station", 4, ["Off"], 13, 1),
    "libs/ble/include/ble/Advertiser.hpp": ("AdvertiserTransitionTable", 9, ["Off"], 9, 6),
    "libs/ble/Peripheral.cpp": ("PeripheralMachine", 4, ["Off"], 4, 2),
    "libs/ble/Central.cpp": ("CentralMachine", 14, ["Off", "NoRequest", "NotPairing"], 29, 7),
}

TRICKY = """
struct Tricky {
  auto operator()() const {
    auto idle = state<app::Idle>;
    return make_transition_table(
        *idle + on_entry<_> / start,
        idle + event<Tick> [a || b] / blink,
        idle + event<Go> / [](Ctx& c) { c.x = 1; } = state<app::Busy>,
        state<app::Busy> + event<Stop> [n != 0 && n <= 3] = idle,
        *state<Other> = state<Other>);
  }
};
"""


def parse(relative):
    machines = sml2uml.parse_file(ROOT / relative)
    assert len(machines) == 1, machines
    return machines[0]


class Parse(unittest.TestCase):
    def test_the_repository_tables(self):
        for path, (name, states, initial, external, internal) in TABLES.items():
            with self.subTest(path):
                sm = parse(path)
                self.assertEqual(len(sm.transitions), external)
                self.assertEqual(sum(len(rows) for rows in sm.internal_transitions.values()), internal)
                self.assertEqual(sm.name, name)
                self.assertEqual(len(sm.states), states)
                self.assertEqual(sm.initial_states, initial)
                self.assertEqual(sorted(sml2uml.order_states(sm)), sorted(sm.states))  # each drawn once

    def test_a_transition_from_the_bootloader(self):
        sm = parse("demo/uart_bootloader/Main.cpp")
        first = sm.transitions[0]
        self.assertEqual((first.src, first.event, first.guard, first.dst), ("Startup", "Start", "stay_requested", "FlashMode"))

    def test_the_wildcard_has_a_name(self):
        sm = parse("libs/ble/include/ble/Advertiser.hpp")
        self.assertEqual([tr.dst for tr in sm.transitions if tr.src == "AnyState"], ["Resetting", "Failed"])

    def test_namespaces_lambdas_and_regions(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "Tricky.cpp"
            path.write_text(TRICKY, encoding="utf-8")
            sm = sml2uml.parse_file(path)[0]
        self.assertEqual(sm.states, ["app::Idle", "app::Busy", "Other"])
        self.assertEqual(sm.initial_states, ["app::Idle", "Other"])
        self.assertEqual(sm.transitions[0].action, "[](Ctx& c) { c.x = 1; }")
        self.assertEqual(sm.transitions[1].guard, "n != 0 && n <= 3")
        dot = sml2uml.to_dot(sm)
        self.assertNotIn("record", dot)
        self.assertIn("Stop [n != 0 && n <= 3]", dot)
        self.assertIn("Tick [a || b] / blink", dot)
        self.assertIn('state "app::Idle" as app__Idle', sml2uml.to_mermaid(sm))


class Svg(unittest.TestCase):
    def test_no_label_covers_another_or_a_state(self):
        for path in TABLES:
            with self.subTest(path):
                root = ET.fromstring(sml2uml.render_svg(parse(path)))
                ns = "{http://www.w3.org/2000/svg}"
                boxes = [
                    (float(r.get("x")), float(r.get("x")) + float(r.get("width")))
                    for r in root.iter(ns + "rect")
                    if r.get("class") == "state-box"
                ]
                labels = [t for t in root.iter(ns + "text") if t.get("class") == "edge-label"]
                rows = sorted(float(t.get("y")) for t in labels)
                self.assertTrue(all(b - a >= 14 for a, b in zip(rows, rows[1:])), rows)
                right_of_boxes = max(end for _, end in boxes)
                widest = max(float(t.get("x")) + len(t.text) * sml2uml.CHAR_W for t in labels)
                self.assertTrue(all(float(t.get("x")) > right_of_boxes for t in labels))
                lanes = [float(p.get("d").split(" H ")[1].split(" V ")[0]) for p in root.iter(ns + "path") if " V " in p.get("d")]
                self.assertGreater(min(lanes), widest)


class Cli(unittest.TestCase):
    def run_script(self, *args):
        return subprocess.run([sys.executable, str(SCRIPT), *args], capture_output=True, text=True, cwd=ROOT)

    def test_every_format_and_quiet(self):
        with tempfile.TemporaryDirectory() as tmp:
            for fmt, ext in (("svg", "svg"), ("mermaid", "mmd"), ("dot", "dot")):
                done = self.run_script("-q", "-f", fmt, "--out-dir", tmp, "demo/uart_bootloader/Main.cpp")
                self.assertEqual(done.returncode, 0, done.stderr)
                self.assertTrue((Path(tmp) / f"BootloaderStateMachine.{ext}").is_file())

    def test_errors_have_a_hint(self):
        done = self.run_script("no/such/file.cpp")
        self.assertEqual(done.returncode, 1)
        self.assertIn("hint:", done.stdout + done.stderr)


if __name__ == "__main__":
    unittest.main()
