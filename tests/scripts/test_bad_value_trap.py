#!/usr/bin/env python3
"""The traps (a bad value, a GPIO claimed twice) must still have their tag in r0, and have set r1..r3, when they stop the CPU.

The registers are asm variables, which a function call in between may overwrite; only an unoptimised build shows it. So
this compiles each for the RP2040 at several levels and looks at the code before the `udf`. For the GPIO it also follows
the pin number and the return address from the start of claim() to the registers.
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


def assembly(source: str, level: str) -> str:
    result = subprocess.run(
        [COMPILER, "-std=c++23", "-mcpu=cortex-m0plus", "-mthumb", "-fno-exceptions", level, "-S", "-o", "-",
         f"-I{ROOT}/libs/mmio/include", f"-I{ROOT}/libs/rp2040/include", "-x", "c++", "-"],
        input=source, capture_output=True, text=True, check=False,
    )
    if result.returncode != 0:
        raise AssertionError(result.stderr)
    return result.stdout


def at_the_trap(lines: list[str]) -> dict[str, str]:
    """What each register holds at the `udf` of a function that was entered with "pin" in r0 and "caller" in lr. Values
    are followed through moves, the stack and small additions; whatever else writes a register makes it unknown."""
    state, frames = {"r0": "pin", "lr": "caller", "sp": 0}, {}
    for line in lines:
        if label := re.match(r"(\.L\w+):", line):
            if state is None and label[1] in frames:
                state = dict(frames[label[1]])
            continue
        if state is None or not (code := re.match(r"\s+([a-z]\w*)\s*(.*)", line)):
            continue
        op, args = code[1], [arg.strip() for arg in re.split(r",\s*(?![^\[{]*[\]}])", code[2].split("@")[0])]
        if op == "udf":
            return state
        if branch := re.match(r"b(?!l|x|ic|kpt)\w*$", op):
            frames[args[0]] = dict(state)
            state = None if branch[0] == "b" else state
        elif op in ("bl", "blx"):
            state = {key: value for key, value in state.items() if key not in ("r0", "r1", "r2", "r3", "ip", "lr")}
        elif op == "bx" or op == "pop":
            state = None  # returns
        elif op == "push":
            state["sp"] -= 4 * len(expand(args[0]))
            state |= {state["sp"] + 4 * index: state.get(name) for index, name in enumerate(expand(args[0]))}
        elif op in ("str", "ldr") and (slot := re.match(r"\[(sp|r7)(?:, #(\d+))?\]", args[1])) and isinstance(
            state.get(slot[1]), int
        ):
            address = state[slot[1]] + int(slot[2] or 0)
            target, source = (address, args[0]) if op == "str" else (args[0], address)
            state[target] = state.get(source)
        elif op in ("mov", "movs") and not args[1].startswith("#"):
            state[args[0]] = state.get(args[1])
        elif op in ("add", "adds", "sub", "subs") and args[-1].startswith("#"):
            value, amount = state.get(args[-2]), int(args[-1][1:]) * (1 if op.startswith("add") else -1)
            if isinstance(value, str) and amount:
                value = f"{value}{amount:+d}"
            elif isinstance(value, int):
                value += amount
            state[args[0]] = value
        elif not op.startswith(("str", "cmp", "cmn", "tst", "cps", "dmb", "nop", "msr")):
            state[args[0]] = None
    raise AssertionError("no udf")


def expand(registers: str) -> list[str]:
    """The names in a list such as {r4, r5, lr}."""
    return [name.strip() for name in registers.strip("{}").split(",")]


@unittest.skipUnless(COMPILER, "arm-none-eabi-g++ is not installed")
class BadValueTrap(unittest.TestCase):
    def test_no_call_between_the_registers_and_the_trap(self):
        for (source, tag), level in itertools.product(TRAPS, ("-O0", "-Og", "-Os", "-O2")):
            with self.subTest(tag=hex(tag), level=level):
                listing = assembly(source, level)
                code = [line.strip() for line in listing.splitlines() if re.match(r"\s+[a-z]", line)]
                traps = [index for index, line in enumerate(code) if line.startswith("udf")]
                self.assertEqual(len(traps), 1)
                loads = [index for index in range(traps[0]) if re.match(r"(ldr|movs?)\s+r0,", code[index])]
                self.assertTrue(loads, "r0 is never loaded")
                # The last write to r0 has to be the tag, which only fits in a literal.
                label = re.match(r"ldr\s+r0, (\.L\d+)(?:\+(\d+))?$", code[loads[-1]])
                self.assertTrue(label, code[loads[-1]])
                words = re.findall(r"\.word\s+(\S+)", listing.split(f"\n{label[1]}:", 1)[1])
                self.assertEqual(int(words[int(label[2] or 0) // 4], 0) & 0xFFFFFFFF, tag)
                for register in ("r1", "r2", "r3"):
                    self.assertTrue(
                        [line for line in code[:traps[0]] if re.match(rf"(ldr|movs?|adds?|lsls?)\s+{register},", line)],
                        f"{register} is never written",
                    )
                between = code[loads[-1]:traps[0]]
                self.assertEqual([line for line in between if re.match(r"blx?\s", line)], [])

    def test_the_gpio_and_the_caller_reach_the_trap(self):
        for level in ("-O0", "-Og", "-Os", "-O2"):
            with self.subTest(level=level):
                listing = assembly(PIN_CLAIM, level).splitlines()
                start = next(i for i, line in enumerate(listing) if re.match(r"_ZN\w*PinClaimPolicy\w*claimEj:", line))
                state = at_the_trap(listing[start + 1:])
                self.assertEqual((state.get("r1"), state.get("r2")), ("pin", "caller-3"))


if __name__ == "__main__":
    unittest.main()
