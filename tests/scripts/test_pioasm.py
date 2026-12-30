#!/usr/bin/env python3
"""scripts/pioasm: encodings (the expected words are the official pioasm's), directives, errors and the header."""

import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts" / "internal"))
import pioasm  # noqa: E402

WS2812 = (ROOT / "demo" / "ws2812" / "ws2812.pio").read_text()

EVERY_INSTRUCTION = """
.program all
start:
    jmp start
    jmp !x, start
    jmp x--, start
    jmp !y start
    jmp y-- start
    jmp x!=y start
    jmp pin start
    jmp !osre start
    wait 1 gpio 3
    wait 0 pin 7
    wait 1 irq 4 rel
    in pins, 1
    in osr, 32
    out pindirs, 8
    out exec, 16
    push
    push iffull noblock
    pull
    pull ifempty noblock
    mov x, !y
    mov isr, ::osr
    irq 2
    irq wait 3 rel
    irq clear 0
    set pindirs, 31
    nop [31]
"""


def words(source):
    return pioasm.assemble(source)[0].instructions


class Encoding(unittest.TestCase):
    def test_every_instruction(self):
        self.assertEqual(
            words(EVERY_INSTRUCTION),
            [
                0x0000, 0x0020, 0x0040, 0x0060, 0x0080, 0x00A0, 0x00C0, 0x00E0,
                0x2083, 0x2027, 0x20D4, 0x4001, 0x40E0, 0x6088, 0x60F0,
                0x8020, 0x8040, 0x80A0, 0x80C0, 0xA02A, 0xA0D7,
                0xC002, 0xC033, 0xC040, 0xE09F, 0xBF42,
            ],
        )  # fmt: skip

    def test_side_set_shares_the_delay_field(self):
        program = pioasm.assemble(WS2812)[0]
        self.assertEqual(program.instructions, [0x6221, 0x1123, 0x1400, 0xA442])
        self.assertEqual((program.sideset_bits, program.wrap_target, program.wrap), (1, 0, 3))
        self.assertEqual(program.public, {"T1": 2, "T2": 5, "T3": 3})

    def test_optional_side_set_uses_the_top_bit_as_enable(self):
        code = words(".program p\n.side_set 1 opt\n nop side 1 [7]\n nop [7]\n")
        self.assertEqual(code, [0xA042 | (0x1F << 8), 0xA042 | (0x07 << 8)])

    def test_defines_labels_and_expressions(self):
        source = """
.define N 3
.program p
.define public TWICE (N * 2)
    set x, TWICE - 1
public here:
    jmp here
"""
        program = pioasm.assemble(source)[0]
        self.assertEqual(program.instructions, [0xE025, 0x0001])
        self.assertEqual(program.public, {"TWICE": 6, "here": 1})

    def test_comments_and_code_blocks_are_skipped(self):
        source = "/* a\nb */\n.pio_version 0\n.program p // c\n nop ; d\n% c-sdk {\n jmp nowhere\n%}\n"
        self.assertEqual(words(source), [0xA042])


class Directives(unittest.TestCase):
    def test_word_is_emitted_as_written(self):
        self.assertEqual(words(".program p\n .word 0x001f\n nop\n"), [0x001F, 0xA042])

    def test_file_level_public_defines_reach_every_program(self):
        programs = pioasm.assemble(".define public N 4\n.program a\n nop\n.program b\n nop\n")
        self.assertEqual([program.public for program in programs], [{"N": 4}, {"N": 4}])


class CommittedHeaders(unittest.TestCase):
    def test_headers_are_current(self):
        for name in ("i2s", "gspi"):
            with self.subTest(name):
                source = ROOT / "libs" / "rp2040" / "pio" / f"{name}.pio"
                header = ROOT / "libs" / "rp2040" / "include" / "rp2040" / "pio" / f"{name}.pio.hpp"
                guard = f"PIO_PROGRAMS_{name.upper()}_PIO_HPP"
                want = pioasm.to_header(pioasm.assemble(source.read_text()), source.name, guard)
                hint = f"run scripts/pioasm on {name}.pio again (see the top of that file)"
                self.assertEqual(header.read_text(), want, hint)


class Errors(unittest.TestCase):
    def assert_error(self, source, line, text):
        with self.assertRaises(pioasm.PioError) as caught:
            pioasm.assemble(source)
        self.assertEqual(caught.exception.line, line)
        self.assertIn(text, caught.exception.message)

    def test_messages_name_the_line(self):
        self.assert_error(".program p\n jmp nowhere\n", 2, "unknown name 'nowhere'")
        self.assert_error(".program p\n set x, 32\n", 2, "out of range")
        self.assert_error(".program p\n.side_set 1\n nop\n", 3, "needs `side`")
        self.assert_error(".program p\n nop side 1\n", 2, ".side_set")
        self.assert_error(".program p\n.side_set 2\n nop side 0 [8]\n", 3, "delay 8 is out of range")
        self.assert_error(".program p\n frob x\n", 2, "not an instruction")
        self.assert_error(".program p\n" + " nop\n" * 33, 1, "33 instructions")
        self.assert_error("nop\n", 1, ".program")
        self.assert_error(".program p\n jmp 1\n", 2, "past the end")
        self.assert_error(".program p\n .word 0x1234 [3]\n", 2, "unexpected '['")
        self.assert_error(".program p\n.define A 1\n.define A 2\n nop\n", 3, "defined twice")
        self.assert_error(".program p\n nop\n.wrap\n nop\n.wrap\n", 5, "twice")
        self.assert_error(".program p\n.wrap_target\n.wrap_target\n nop\n", 3, "twice")
        self.assert_error(".program p\n nop\n.origin 0\n", 3, "before the first instruction")


class CommandLine(unittest.TestCase):
    def run_tool(self, *args):
        return subprocess.run(
            [sys.executable, str(ROOT / "scripts" / "pioasm"), *args],
            capture_output=True,
            text=True,
            env={**os.environ, "NO_COLOR": "1"},
        )

    def test_writes_a_header(self):
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / "ws2812.pio"
            source.write_text(WS2812)
            header = Path(folder) / "out" / "ws2812.pio.hpp"
            result = self.run_tool(str(source), "-o", str(header))
            self.assertEqual(result.returncode, 0, result.stderr)
            text = header.read_text()
        self.assertIn("#ifndef PIO_PROGRAMS_WS2812_PIO_HPP", text)
        self.assertIn("kWs2812Instructions = std::array<std::uint16_t, 4>", text)
        self.assertIn("0x6221u, 0x1123u, 0x1400u, 0xa442u,", text)
        self.assertIn("inline constexpr auto kT3 = std::int32_t{3};", text)

    def test_reports_the_file_and_line(self):
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / "bad.pio"
            source.write_text(".program p\n frob\n")
            result = self.run_tool(str(source))
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("bad.pio:2:", result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
