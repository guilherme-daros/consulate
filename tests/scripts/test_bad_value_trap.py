#!/usr/bin/env python3
"""The traps (a bad value, a GPIO claimed twice) must have their tag in r0, and have set r1..r3, when they stop the CPU.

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


# Instructions that compute something new, with the register it goes to first.
COMPUTES = r"(movs?|adds?|subs?|ands|orrs|eors|bics|mvns|lsls|lsrs|asrs|negs|rsbs|muls|[su]xt[bh]|ldrs?[bh]|mrs)$"


def at_the_trap(lines: list[str]) -> dict:
    """What each register holds at the `udf` of a function that was entered with "pin" in r0 and "caller" in lr. Values
    are followed through moves, the stack and small additions. What is computed otherwise is None, and so is a value
    that depends on the path taken. An instruction it does not know is an error. Stores through a pointer that does not
    come from sp are taken to miss the stack."""
    state, jumps, labels = {"r0": "pin", "lr": "caller", "sp": 0}, {}, {}
    for line in lines:
        if label := re.match(r"(\.L\w+):", line):
            arriving = jumps.get(label[1], []) + ([state] if state is not None else [])
            if arriving:
                state = {
                    key: value for key, value in arriving[0].items() if all(s.get(key) == value for s in arriving)
                }
                labels[label[1]] = dict(state)
            continue
        if state is None or not (code := re.match(r"\s+([a-z]\w*)\s*(.*)", line)):
            continue
        op, args = code[1], [arg.strip() for arg in re.split(r",\s*(?![^\[{]*[\]}])", code[2].split("@")[0])]
        slot = re.match(r"\[(\w+)(?:, #(\d+))?\]", args[1]) if op.startswith(("str", "ldr")) else None
        base = state.get(slot[1]) if slot else None
        address = base + int(slot[2] or 0) if isinstance(base, int) else None
        if op == "udf":
            return state
        if re.match(r"b(eq|ne|cs|cc|hi|ls|ge|lt|gt|le|mi|pl)?$", op):
            jumps.setdefault(args[0], []).append(dict(state))
            if any(state.get(key) != value for key, value in labels.get(args[0], {}).items()):
                raise AssertionError(f"a loop changes a value that is followed: {line}")
            state = None if op == "b" else state
        elif op == "bl":
            state = {key: value for key, value in state.items() if key not in ("r0", "r1", "r2", "r3", "ip", "lr")}
        elif op == "bx" or (op == "pop" and "pc" in expand(args[0])):
            state = None  # returns
        elif op == "push":
            state["sp"] -= 4 * len(expand(args[0]))
            state |= {state["sp"] + 4 * index: state.get(name) for index, name in enumerate(expand(args[0]))}
        elif op == "str":
            if address is not None:
                state[address] = state.get(args[0])
        elif op in ("strb", "strh"):
            if address is not None:
                state[address & ~3] = None
        elif op == "ldr":
            state[args[0]] = state.get(address) if address is not None else None
        elif op in ("mov", "movs") and not args[1].startswith("#"):
            state[args[0]] = state.get(args[1])
        elif op in ("add", "adds", "sub", "subs") and args[-1].startswith("#"):
            value, amount = state.get(args[-2]), int(args[-1][1:]) * (1 if op.startswith("add") else -1)
            if isinstance(value, str) and amount:
                value = f"{value}{amount:+d}"
            elif isinstance(value, int):
                value += amount
            state[args[0]] = value
        elif re.match(COMPUTES, op):
            state[args[0]] = None
        elif op not in ("cmp", "cmn", "tst", "cpsid", "cpsie", "dmb", "nop", "msr"):
            raise AssertionError(f"unknown instruction: {line}")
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
