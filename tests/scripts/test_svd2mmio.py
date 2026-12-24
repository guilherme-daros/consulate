#!/usr/bin/env python3
"""scripts/internal/svd2mmio: grouping registers, the override rules, and that the committed headers are up to date."""

import os
import subprocess
import sys
import tempfile
import unittest
from importlib.machinery import SourceFileLoader
from importlib.util import module_from_spec, spec_from_loader
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "scripts" / "internal" / "svd2mmio"
HEADERS = ROOT / "libs" / "rp2040" / "include" / "rp2040" / "regs" / "svd"

sys.path.insert(0, str(SCRIPT.parent))
loader = SourceFileLoader("svd2mmio", str(SCRIPT))
svd2mmio = module_from_spec(spec_from_loader(loader.name, loader))
sys.modules[loader.name] = svd2mmio
loader.exec_module(svd2mmio)


def register(name, offset, *fields, access="RW"):
    """A register with (name, lsb, width) fields."""
    return svd2mmio.SvdRegister(
        name, offset, 32, access, [svd2mmio.SvdField(n, lsb, width, "read-write", False, False) for n, lsb, width in fields]
    )


def emit(registers, spec):
    block = svd2mmio.SvdPeripheral("BLOCK", 0x40000000, None, "", registers)
    return svd2mmio.emit_header("Block", block, [block], spec)


class Grouping(unittest.TestCase):
    def test_an_array_of_one_register(self):
        header = emit(
            [register(f"ALARM{n}", 4 * n) for n in range(10, -1, -1)],
            {"array": [{"match": "ALARM{n}", "count": 11, "type": "Alarm", "member": "alarm"}]},
        )
        self.assertIn("Alarm alarm[11];", header)

    def test_an_array_of_structs(self):
        registers = [register(f"CH{n}_{name}", 8 * n + i * 4) for n in range(2) for i, name in enumerate(("CSR", "CC"))]
        header = emit(registers, {"struct": [{"type": "Slice", "member": "slice", "prefix": "CH{n}_", "count": 2}]})
        self.assertIn("Slice slice[2];", header)
        self.assertIn("static_assert(sizeof(HwBlock::Slice) == 0x0008);", header)

    def test_instances_that_differ_need_union(self):
        registers = [register("CLK_A_DIV", 0, ("INT", 8, 2)), register("CLK_B_DIV", 4, ("INT", 8, 24))]
        group = {"type": "Clock", "member": "clk", "prefix": "CLK_{n}_", "ids": ["A", "B"]}
        with self.assertRaisesRegex(ValueError, "position differs"):
            emit(registers, {"struct": [group]})
        self.assertIn("Field<Div, 8, 24>", emit(registers, {"struct": [{**group, "union": True}]}))

    def test_a_gap_between_instances_is_an_error(self):
        registers = [register("CH0_CC", 0), register("CH1_CC", 8)]
        with self.assertRaisesRegex(ValueError, "not contiguous"):
            emit(registers, {"struct": [{"type": "Slice", "member": "slice", "prefix": "CH{n}_", "count": 2}]})


class Overrides(unittest.TestCase):
    def test_enum_and_access(self):
        header = emit([register("ICR", 0, ("MODE", 0, 2))], {"enums": {"Icr.Mode": "Mode"}, "access": {"Icr": "W1C"}})
        self.assertIn("mmio::EnumField<Icr, 0, 2, Mode>", header)
        self.assertIn("mmio::access::W1C", header)

    def test_an_override_that_matches_nothing_is_an_error(self):
        for spec in ({"enums": {"Icr.Nope": "Mode"}}, {"access": {"Nope": "RO"}}):
            with self.assertRaisesRegex(ValueError, "match no"):
                emit([register("ICR", 0, ("MODE", 0, 2))], spec)


def find_svd():
    sdk = os.environ.get("PICO_SDK_PATH")
    path = Path(sdk or "/nonexistent") / "src" / "rp2040" / "hardware_regs" / "RP2040.svd"
    return path if path.is_file() else None


class CommittedHeaders(unittest.TestCase):
    @unittest.skipUnless(find_svd(), "needs PICO_SDK_PATH for RP2040.svd")
    def test_they_are_what_the_generator_writes(self):
        with tempfile.TemporaryDirectory() as out:
            subprocess.run([sys.executable, str(SCRIPT), str(find_svd()), "-o", out, "-q"], check=True)
            generated = {p.name: p.read_text() for p in Path(out).glob("*.hpp")}
        committed = {p.name: p.read_text() for p in HEADERS.glob("*.hpp")}
        self.assertEqual(sorted(committed), sorted(generated))
        for name, text in generated.items():
            self.assertEqual(committed[name], text, f"{name} is stale: rerun scripts/internal/svd2mmio")


if __name__ == "__main__":
    unittest.main()
