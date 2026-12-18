"""Tests for scripts/internal/rpimg.py (the .rpimg format), `rpimg build`'s pairing logic and `rpimg inspect`."""

import os
import json
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

os.environ.pop("FORCE_COLOR", None)  # the scripts are run in a pipe: plain lines, whatever the machine sets
os.environ["NO_COLOR"] = "1"

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts" / "internal"))
import rpimg  # noqa: E402

RPIMG = ROOT / "scripts" / "rpimg"
BASE_A, BASE_B = 0x10010000, 0x10108000


def make_pair(words=64):
    """The same tiny program linked for two slots: vector table, code, self pointers, constants, a RAM pointer."""
    a, b = bytearray(), bytearray()
    for base, out in ((BASE_A, a), (BASE_B, b)):
        out += struct.pack("<II", 0x2003FFC0, base + 0x41)  # SP (RAM), reset (Thumb, in image)
        out += struct.pack("<I", base + 0x20)  # a pointer into the image
        out += struct.pack("<I", 0x20000100)  # a pointer to RAM: must not move
        out += struct.pack("<I", 0xDEADBEEF)  # a constant
        out += b"\x00" * (words * 4 - len(out))
        out[0x20 : 0x20 + 4] = struct.pack("<I", base + 0x40 + 1)  # another Thumb pointer
    return (BASE_A, bytes(a)), (BASE_B, bytes(b))


def image():
    return rpimg.build_image(*make_pair())


class BuildImage(unittest.TestCase):
    def test_relocations_are_exactly_the_words_that_move(self):
        img = image()
        self.assertEqual(img.link_base, BASE_A)
        self.assertEqual(img.relocs, [4, 8, 0x20])

    def test_relocating_a_reproduces_b(self):
        a, b = make_pair()
        img = rpimg.build_image(a, b)
        self.assertEqual(rpimg.relocate(img.data, img.relocs, BASE_B - BASE_A), b[1])
        self.assertEqual(rpimg.relocate(rpimg.relocate(img.data, img.relocs, 0x8000), img.relocs, -0x8000), img.data)

    def test_builds_that_differ_by_more_than_the_slot_distance_are_refused(self):
        a, b = make_pair()
        broken = bytearray(b[1])
        broken[0x30] ^= 1
        with self.assertRaisesRegex(rpimg.ImageError, "more than the slot distance"):
            rpimg.build_image(a, (b[0], bytes(broken)))

    def test_size_mismatch_identical_builds_and_same_base_are_refused(self):
        a, b = make_pair()
        with self.assertRaisesRegex(rpimg.ImageError, "differ in size"):
            rpimg.build_image(a, (b[0], b[1] + b"\0\0\0\0"))
        with self.assertRaisesRegex(rpimg.ImageError, "identical"):
            rpimg.build_image(a, (b[0], a[1]))
        with self.assertRaisesRegex(rpimg.ImageError, "same address"):
            rpimg.build_image(a, a)


class Container(unittest.TestCase):
    def blob(self, **kw):
        return rpimg.pack_rpimg(image(), app_version=7, build_id=0x1234, **kw)

    def test_round_trip(self):
        parsed = rpimg.parse_rpimg(self.blob())
        self.assertEqual(rpimg.check_image(parsed), [])
        self.assertEqual((parsed.header.app_version, parsed.header.build_id), (7, 0x1234))
        self.assertEqual(parsed.relocs, [4, 8, 0x20])
        self.assertEqual(len(parsed.header.pack()), rpimg.HEADER_SIZE)

    def test_structural_problems_are_found(self):
        good = self.blob()
        with self.assertRaisesRegex(rpimg.ImageError, "magic"):
            rpimg.parse_rpimg(b"XXXX" + good[4:])
        with self.assertRaisesRegex(rpimg.ImageError, "truncated"):
            rpimg.parse_rpimg(good[:-1])
        with self.assertRaisesRegex(rpimg.ImageError, "shorter"):
            rpimg.parse_rpimg(good[:50])

        def problems(mutate):
            blob = bytearray(good)
            mutate(blob)
            return rpimg.check_image(rpimg.parse_rpimg(bytes(blob)))

        self.assertTrue(any("digest" in p for p in problems(lambda b: b.__setitem__(rpimg.HEADER_SIZE + 0x30, 0xAA))))
        self.assertTrue(any("digest" in p for p in problems(lambda b: b.__setitem__(len(b) - 1, b[-1] ^ 1))))
        self.assertTrue(any("digest" in p for p in problems(lambda b: struct.pack_into("<I", b, 16, BASE_B))))
        self.assertTrue(any("reserved" in p for p in problems(lambda b: b.__setitem__(40, 1))))

    def test_vector_table_and_relocation_sanity(self):
        def checked(img):
            return rpimg.check_image(rpimg.parse_rpimg(rpimg.pack_rpimg(img)))

        a, b = make_pair()
        for label, mutate, expect in [
            ("sp in flash", lambda d: struct.pack_into("<I", d, 0, 0x10000000), "stack pointer"),
            ("no thumb bit", lambda d: struct.pack_into("<I", d, 4, BASE_A + 0x100), "Thumb"),
            ("reset outside", lambda d: struct.pack_into("<I", d, 4, 0x10200001), "outside the image"),
        ]:
            data = bytearray(a[1])
            mutate(data)
            img = rpimg.Image(BASE_A, bytes(data), [8])
            self.assertTrue(any(expect in p for p in checked(img)), label)
        self.assertTrue(any("not a word" in p for p in checked(rpimg.Image(BASE_A, a[1], [6]))))
        self.assertTrue(any("ascending" in p for p in checked(rpimg.Image(BASE_A, a[1], [8, 4]))))
        self.assertTrue(any("does not point" in p for p in checked(rpimg.Image(BASE_A, a[1], [12]))))  # the RAM pointer


class Inspect(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        self.good = Path(self.dir.name) / "good.rpimg"
        self.good.write_bytes(rpimg.pack_rpimg(image(), app_version=3))
        self.bad = Path(self.dir.name) / "bad.rpimg"
        blob = bytearray(self.good.read_bytes())
        blob[rpimg.HEADER_SIZE + 0x30] ^= 0xFF
        self.bad.write_bytes(bytes(blob))
        self.truncated = Path(self.dir.name) / "short.rpimg"
        self.truncated.write_bytes(self.good.read_bytes()[:100])

    def run_tool(self, *args):
        return subprocess.run([sys.executable, str(RPIMG), "inspect", *map(str, args)], capture_output=True, text=True)

    def test_exit_status_and_verify_only(self):
        self.assertEqual(self.run_tool("--verify-only", self.good).returncode, 0)
        self.assertEqual(self.run_tool("--verify-only", self.bad).returncode, 1)
        self.assertEqual(self.run_tool("--verify-only", self.truncated).returncode, 1)
        self.assertEqual(self.run_tool("--verify-only", self.good, self.bad).returncode, 1)
        self.assertEqual(self.run_tool("--verify-only", self.good).stdout, "")

    def test_report_and_json(self):
        out = self.run_tool(self.good).stdout
        self.assertIn("linked at 0x10010000", out)
        self.assertIn("all passed", out)
        report = json.loads(self.run_tool("--json", self.good, self.bad).stdout)
        self.assertEqual(report[0]["problems"], [])
        self.assertEqual(report[0]["relocations"], 3)
        self.assertTrue(report[1]["problems"])
        self.assertIn("[fail] Checks", self.run_tool(self.bad).stdout)

    def test_rebase_writes_the_other_slots_image(self):
        out = Path(self.dir.name) / "b.bin"
        result = self.run_tool(self.good, "--rebase", hex(BASE_B), "-o", out)
        self.assertEqual(result.returncode, 0)
        self.assertEqual(out.read_bytes(), make_pair()[1][1])
        dump = self.run_tool(self.good, "--dump-relocs", "--rebase", hex(BASE_B)).stdout
        self.assertIn("0x000004: 0x10010041 -> 0x10108041", dump)


def tiny_elf(sections):
    """A 32-bit ARM ELF with one PT_LOAD per (name, type, flags, address, bytes) section, as the linker lays out."""
    shstr = b"\0" + b"".join(name.encode() + b"\0" for name, *_ in sections) + b".shstrtab\0"
    body = b""
    headers = [b"\0" * 40]
    phdrs = b""
    data_off = 52 + 32 * len(sections)
    name_off = 1
    for name, typ, flags, addr, data in sections:
        offset = data_off + len(body)
        headers.append(struct.pack("<IIIIIIIIII", name_off, typ, flags, addr, offset, len(data), 0, 0, 4, 0))
        phdrs += struct.pack("<IIIIIIII", 1, data_off + len(body), addr, addr, len(data), len(data), 5, 4)
        body += data
        name_off += len(name) + 1
    str_off = data_off + len(body)
    headers.append(struct.pack("<IIIIIIIIII", name_off, 3, 0, 0, str_off, len(shstr), 0, 0, 1, 0))
    shoff = str_off + len(shstr)
    ehdr = b"\x7fELF\x01\x01\x01" + b"\0" * 9 + struct.pack(
        "<HHIIIIIHHHHHH", 2, 40, 1, 0, 52, shoff, 0, 52, 32, len(sections), 40, len(headers), len(headers) - 1
    )
    return ehdr + phdrs + body + shstr + b"".join(headers)


class ElfFlatImage(unittest.TestCase):
    TEXT, INIT_ARRAY, PROGBITS, NOBITS, ALLOC = 0, 14, 1, 8, 2

    def test_every_initialised_allocated_section_is_included(self):
        elf = tiny_elf(
            [
                (".text", self.PROGBITS, self.ALLOC, 0x10010000, b"\x01" * 16),
                (".init_array", self.INIT_ARRAY, self.ALLOC, 0x10010010, b"\x02" * 4),
                (".bss", self.NOBITS, self.ALLOC, 0x10010014, b""),
                (".data", self.PROGBITS, self.ALLOC, 0x10010018, b"\x03" * 8),
            ]
        )
        base, data = rpimg.elf_flat_image(elf)
        self.assertEqual(base, 0x10010000)
        self.assertEqual(data, b"\x01" * 16 + b"\x02" * 4 + b"\0" * 4 + b"\x03" * 8)


if __name__ == "__main__":
    unittest.main()
