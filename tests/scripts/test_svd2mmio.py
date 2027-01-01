#!/usr/bin/env python3
"""scripts/internal/svd2mmio: grouping registers, the override rules, and that the committed headers are up to date."""

import os
import subprocess
import sys
import tempfile
import unittest
from dataclasses import replace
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


def find_svd():
    """RP2040_SVD (CI downloads just that file), else the copy inside pico-sdk."""
    sdk = Path(os.environ.get("PICO_SDK_PATH") or "/nonexistent") / "src" / "rp2040" / "hardware_regs" / "RP2040.svd"
    path = Path(os.environ.get("RP2040_SVD") or sdk)
    return path if path.is_file() else None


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


    def test_array_instances_must_agree(self):
        array = {"array": [{"match": "A{n}", "count": 2, "type": "A", "member": "a"}]}
        with self.assertRaisesRegex(ValueError, "access modes"):
            emit([register("A0", 0), register("A1", 4, access="RO")], array)
        with self.assertRaisesRegex(ValueError, "different fields"):
            emit([register("A0", 0, ("X", 0, 1)), register("A1", 4, ("Y", 0, 1))], array)

    def test_struct_instances_must_agree(self):
        group = {"struct": [{"type": "C", "member": "c", "prefix": "C{n}_", "count": 2}]}
        with self.assertRaisesRegex(ValueError, "share an offset"):
            emit([register("C0_B", 0), register("C1_Z", 4)], group)
        with self.assertRaisesRegex(ValueError, "different registers"):
            emit([register("C0_B", 0), register("C0_Z", 4), register("C1_B", 8)], group)


class Overrides(unittest.TestCase):
    def test_enum_and_access(self):
        header = emit([register("ICR", 0, ("MODE", 0, 2))], {"enums": {"Icr.Mode": "Mode"}, "access": {"Icr": "W1C"}})
        self.assertIn("mmio::EnumField<Icr, 0, 2, Mode>", header)
        self.assertIn("mmio::access::W1C", header)

    def test_an_override_that_matches_nothing_is_an_error(self):
        for spec in ({"enums": {"Icr.Nope": "Mode"}}, {"access": {"Nope": "RO"}}):
            with self.assertRaisesRegex(ValueError, "match no"):
                emit([register("ICR", 0, ("MODE", 0, 2))], spec)

    def test_typos_are_errors(self):
        for spec, message in (
            ({"value_field": True}, "unknown keys"),
            ({"strip_prefix": "UART"}, "matches no register"),
            ({"array": [{"match": "ICR", "count": 1, "type": "I", "member": "i", "feilds": False}]}, "unknown keys"),
            ({"struct": [{"type": "C", "member": "c", "prefix": "C_", "raw_fields": ["Ctrl.No"]}]}, "raw_fields"),
        ):
            with self.assertRaisesRegex(ValueError, message):
                emit([register("ICR", 0), register("C_CTRL", 4, ("SRC", 0, 2))], spec)
        with self.assertRaisesRegex(ValueError, "no register"):
            block = svd2mmio.SvdPeripheral("PPB", 0, None, "", [register("ICR", 0)])
            svd2mmio.make_view("Nvic", {"source": "PPB", "base_offset": 0, "prefix": "NVCI_"}, [block])


    def test_broken_entries_are_reported(self):
        for spec, message in (
            ({"array": [{"match": "ICR", "count": 1, "type": "I"}]}, "missing keys"),
            ({"struct": [{"type": "C", "member": "c", "prefix": "NOPE_"}]}, "matches no register"),
            ({"access": {"Icr": "W1c"}}, "unknown access modes"),
        ):
            with self.assertRaisesRegex(ValueError, message):
                emit([register("ICR", 0)], spec)
        with self.assertRaisesRegex(ValueError, "no peripheral"):
            svd2mmio.make_view("Nvic", {"source": "PBP", "base_offset": 0, "prefix": "NVIC_"}, [])


class Output(unittest.TestCase):
    def test_repeated_enums_are_aliases(self):
        def control(name, offset, *values):
            enums = [svd2mmio.SvdEnumVal(f"V{value}", value) for value in values]
            return replace(
                register(name, offset), fields=[svd2mmio.SvdField("MODE", 0, 2, "read-write", False, False, enums)]
            )

        header = emit([control("CH0", 0, 1, 2), control("CH1", 4, 1, 2), control("CH2", 8, 1), control("X", 12, 1)], {})
        self.assertIn("using BlockCh1Mode = BlockCh0Mode;", header)
        self.assertIn("mmio::EnumField<Ch1, 0, 2, BlockCh1Mode>", header)
        for name in ("BlockCh0Mode", "BlockCh2Mode", "BlockXMode"):  # other values, or not the same register
            self.assertIn(f"enum class {name} ", header)

    def test_a_long_description_is_wrapped(self):
        block = svd2mmio.SvdPeripheral("BLOCK", 0x40000000, None, "many words " * 50, [register("ICR", 0)])
        lines = svd2mmio.emit_header("Block", block, [block], {}).splitlines()
        self.assertLessEqual(max(map(len, lines)), 120)
        self.assertEqual(sum(line.count("words") for line in lines if line.startswith("// ")), 50)


class Selection(unittest.TestCase):
    @unittest.skipUnless(find_svd(), "needs RP2040_SVD or PICO_SDK_PATH")
    def test_selecting_by_the_new_name_leaves_the_umbrella_alone(self):
        with tempfile.TemporaryDirectory() as out:
            self.assertEqual(svd2mmio.generate(find_svd(), Path(out), ["Pll"]), ["Pll"])
            self.assertEqual([p.name for p in Path(out).iterdir()], ["Pll.hpp"])
            with self.assertRaisesRegex(ValueError, "nothing to generate"):
                svd2mmio.generate(find_svd(), Path(out), ["Nope"])
            with self.assertRaisesRegex(ValueError, "nope"):
                svd2mmio.generate(find_svd(), Path(out), ["Pll", "Nope"])


class CommittedHeaders(unittest.TestCase):
    @unittest.skipUnless(find_svd(), "needs RP2040_SVD or PICO_SDK_PATH")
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
