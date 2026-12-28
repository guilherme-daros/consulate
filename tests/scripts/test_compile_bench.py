#!/usr/bin/env python3
"""scripts/compile-bench: that accesses with constant values through the typed registers compile to the same code as
bare pointers at -O2, and that its generator still reads all of the register headers."""

import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
REGS = ROOT / "libs" / "rp2040" / "include" / "rp2040" / "regs"
sys.path.insert(0, str(ROOT / "scripts" / "internal"))

import regbench  # noqa: E402


@unittest.skipUnless(shutil.which("arm-none-eabi-g++"), "arm-none-eabi-g++ is not installed")
class ZeroCost(unittest.TestCase):
    def check(self, *options: str) -> subprocess.CompletedProcess:
        command = [sys.executable, ROOT / "scripts" / "compile-bench", "--check", "--no-color", *options]
        return subprocess.run(command, capture_output=True, text=True, check=False)

    def test_the_machine_code_is_that_of_bare_pointers(self):
        result = self.check()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertRegex(result.stdout, r"all \d+ functions have the same machine code")

    def test_a_difference_is_reported(self):
        # Nothing is inlined at -O0, so there every function differs.
        result = self.check("--levels", "O0", "--split")
        self.assertEqual(result.returncode, 1, result.stdout)
        self.assertRegex(result.stderr, r"at -O0 the typed registers give other machine code .*\buart1\b")


class Generator(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        directory = tempfile.TemporaryDirectory()
        cls.addClassCleanup(directory.cleanup)
        cls.out = pathlib.Path(directory.name)
        cls.made = regbench.generate(REGS, cls.out)

    def statements(self, side: str, name: str) -> list[str]:
        """The accesses of a file."""
        lines = (self.out / side / f"{name}.cpp").read_text().splitlines()
        return [line.strip() for line in lines if re.match(r"  (regs|sink|\*)", line)]

    def test_every_peripheral_is_there(self):
        headers = {path.stem for path in (REGS / "svd").glob("*.hpp")} - {"All"}
        for side in ("consulate", "bare"):
            self.assertEqual({path.stem for path in (self.out / side).glob("*.cpp")}, headers | {"Big", "Masks"})
        for name in headers:
            self.assertTrue(self.statements("consulate", name), name)

    def test_every_register_is_used(self):
        # Counted from the headers' own comments on the offset of each member, without the generator's parser.
        for header in (REGS / "svd").glob("*.hpp"):
            if header.stem != "All":
                members = re.findall(r"^  \w+ (\w+)(?:\[\d+\])?;", header.read_text(), re.M)
                used = set(re.findall(r"regs\.(\w+)", "\n".join(self.statements("consulate", header.stem))))
                self.assertEqual(used, set(members), header.stem)

    def test_both_sides_do_the_same_number_of_accesses(self):
        for path in set((self.out / "bare").glob("*.cpp")) - {self.out / "bare" / "Masks.cpp"}:
            typed, bare = self.statements("consulate", path.stem), self.statements("bare", path.stem)
            self.assertEqual(len(typed), len(bare), path.stem)
        self.assertEqual(len(self.statements("bare", "Big")), self.made.accesses)
        functions = re.findall(r"^void exercise_", (self.out / "bare" / "Big.cpp").read_text(), re.M)
        self.assertEqual(len(functions), self.made.functions)

    def test_a_header_it_cannot_read_is_an_error(self):
        # (header, what is changed in it, the error)
        changes = (
            ("Pll", "Lock = mmio::FlagField<", "Lock = mmio::NewField<", "Pll.hpp: cannot parse: using Lock"),
            ("Pll", "Pwr pwr;  // 0x0004", "Pwr pwr;  // offset 4", "Pll.hpp: cannot parse: Pwr pwr"),
            ("Pll", "FbdivInt fbdiv_int;  // 0x0008", "", "Pll.hpp: does not follow the member before it: Prim prim"),
            ("Pll", "Prim prim;  // 0x000c", "", "Pll.hpp: its registers do not add up to its size"),
            ("Pll", "pll_usb() noexcept", "pll_usb()", "Pll.hpp: found 1 of its 2 instances"),
            ("Pll", "mmio::access::RW,", "mmio::access::New,", "Pll.hpp: unknown access"),
        )
        for name, old, new, error in changes:
            with self.subTest(error=error), tempfile.TemporaryDirectory() as directory:
                regs = pathlib.Path(directory) / "regs"
                shutil.copytree(REGS, regs)
                header = regs / "svd" / f"{name}.hpp"
                text = header.read_text()
                self.assertIn(old, text)
                header.write_text(text.replace(old, new))
                with self.assertRaisesRegex(regbench.ToolError, error):
                    regbench.generate(regs, pathlib.Path(directory) / "out")


if __name__ == "__main__":
    unittest.main()
