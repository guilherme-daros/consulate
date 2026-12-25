#!/usr/bin/env python3
"""The traps (a bad value, a GPIO claimed twice) must still have their tag in r0, and have set r1..r3, when they stop the CPU.

The registers are asm variables, which a function call in between may overwrite; only an unoptimised build shows it. So
this compiles each for the RP2040 at several levels and looks at the code before the `udf`. It does not
check which value r1..r3 hold.
"""

import itertools
import pathlib
import re
import shutil
import subprocess
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
COMPILER = shutil.which("arm-none-eabi-g++")
BAD_VALUE = """
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AtomicOps.hpp"
struct Reg : mmio::Register<Reg, mmio::access::RW, rp2040::HwAtomicOps> {
  using Count = mmio::Field<Reg, 4, 4>;
};
void write(Reg& reg, unsigned value) { reg.write(Reg::Count::value(value)); }
"""

PIN_CLAIM = """
#include "rp2040/hal/PinClaims.hpp"
void claim(unsigned pin) { rp2040::hal::PinClaimPolicy<rp2040::HwAtomicOps>::claim(pin); }
"""
TRAPS = ((BAD_VALUE, 0xBADF1E1D), (PIN_CLAIM, 0xBAD91091))


@unittest.skipUnless(COMPILER, "arm-none-eabi-g++ is not installed")
class BadValueTrap(unittest.TestCase):
    def test_no_call_between_the_registers_and_the_trap(self):
        for (source, tag), level in itertools.product(TRAPS, ("-O0", "-Og", "-Os", "-O2")):
            with self.subTest(tag=hex(tag), level=level):
                result = subprocess.run(
                    [COMPILER, "-std=c++23", "-mcpu=cortex-m0plus", "-mthumb", "-fno-exceptions", level, "-S", "-o", "-",
                     f"-I{ROOT}/libs/mmio/include", f"-I{ROOT}/libs/rp2040/include", "-x", "c++", "-"],
                    input=source, capture_output=True, text=True, check=False,
                )
                self.assertEqual(result.returncode, 0, result.stderr)
                code = [line.strip() for line in result.stdout.splitlines() if re.match(r"\s+[a-z]", line)]
                traps = [index for index, line in enumerate(code) if line.startswith("udf")]
                self.assertEqual(len(traps), 1)
                loads = [index for index in range(traps[0]) if re.match(r"(ldr|movs?)\s+r0,", code[index])]
                self.assertTrue(loads, "r0 is never loaded")
                # The last write to r0 has to be the tag, which only fits in a literal.
                label = re.match(r"ldr\s+r0, (\.L\d+)(?:\+(\d+))?$", code[loads[-1]])
                self.assertTrue(label, code[loads[-1]])
                words = re.findall(r"\.word\s+(\S+)", result.stdout.split(f"\n{label[1]}:", 1)[1])
                self.assertEqual(int(words[int(label[2] or 0) // 4], 0) & 0xFFFFFFFF, tag)
                for register in ("r1", "r2", "r3"):
                    self.assertTrue(
                        [line for line in code[:traps[0]] if re.match(rf"(ldr|movs?|adds?|lsls?)\s+{register},", line)],
                        f"{register} is never written",
                    )
                between = code[loads[-1]:traps[0]]
                self.assertEqual([line for line in between if re.match(r"blx?\s", line)], [])


if __name__ == "__main__":
    unittest.main()
