#!/usr/bin/env python3
"""scripts/internal/bootproto: what the host says about a fault the bootloader reports."""

import struct
import sys
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts" / "internal"))

import bootproto
import slots


class BadValue(unittest.TestCase):
    def describe(self, r0=bootproto.BAD_VALUE_TAG, r1=0x40050090, r2=0x00040001, r3=16):
        return bootproto.describe_stop({"r0": r0, "r1": r1, "r2": r2, "r3": r3})

    def test_names_the_register_field_and_operation(self):
        self.assertEqual(self.describe(), "value 16 does not fit bits 3:0 of register 0x40050090 (write)")
        self.assertEqual(
            self.describe(r2=0x00051402, r3=33), "value 33 does not fit bits 24:20 of register 0x40050090 (modify)"
        )

    def test_shifted_has_no_register(self):
        self.assertEqual(
            self.describe(r1=0, r2=0x00040003), "value 16 does not fit bits 3:0 (shifted(): register unknown)"
        )

    def test_a_gpio_claimed_twice(self):
        self.assertEqual(
            self.describe(r0=bootproto.PIN_CLAIMED_TAG, r1=25, r2=0x10003278),
            "GP25 was claimed at 0x10003278 while it already had an owner",
        )
        self.assertIsNone(self.describe(r0=bootproto.PIN_CLAIMED_TAG, r1=30))

    def test_other_faults_are_left_alone(self):
        self.assertIsNone(self.describe(r0=0))
        self.assertIsNone(self.describe(r2=0x00040004))
        self.assertIsNone(self.describe(r2=0x00000001))


class Report(unittest.TestCase):
    def lines(self, **changed):
        regs = dict.fromkeys(bootproto.FAULT_REGISTERS, 0) | {"pc": 0x10010100, "lr": 0x10010201} | changed
        payload = struct.pack("<9I", *(regs[name] for name in bootproto.FAULT_REGISTERS))
        with mock.patch.object(bootproto, "send_command", return_value=(0, payload)):
            with mock.patch.object(bootproto.log, "warn") as warn:
                bootproto.report_last_fault(None, 0x10010000)
        return warn.call_args.kwargs["lines"]

    def test_a_bad_value_comes_first_and_the_hint_covers_the_caller(self):
        lines = self.lines(r0=bootproto.BAD_VALUE_TAG, r1=0x40050090, r2=0x00040001, r3=16)
        self.assertEqual(lines[0], "value 16 does not fit bits 3:0 of register 0x40050090 (write)")
        self.assertTrue(lines[-1].endswith("<app>.elf 0x10010100 0x10010201"), lines[-1])

    def test_a_gpio_claimed_twice_points_at_the_second_claim(self):
        lines = self.lines(r0=bootproto.PIN_CLAIMED_TAG, r1=25, r2=0x10013278)
        self.assertEqual(lines[0], "GP25 was claimed at 0x10013278 while it already had an owner")
        self.assertTrue(lines[-1].endswith("<app>.elf 0x10013278"), lines[-1])

    def test_other_faults_only_have_the_registers(self):
        lines = self.lines()
        self.assertTrue(lines[0].startswith("pc=0x10010100"), lines[0])
        self.assertTrue(lines[-1].endswith("<app>.elf 0x10010100"), lines[-1])


class SlotTable(unittest.TestCase):
    ENTRY = struct.pack("<BBBBIIIIII", 3, 0, 0, 0, 0x10000, 0xF8000, 100, 1, 0x10010000, 2)
    OLD = struct.pack("<BBBBI", 0, 255, 2, 0, 7) + 2 * ENTRY  # what a bootloader from before the versions sends

    def read(self, payload):
        with mock.patch.object(slots, "send_command", return_value=(0, payload)):
            return slots.read_table(mock.Mock())

    def printed(self, table):
        with mock.patch.object(slots.log, "note") as note, mock.patch.object(slots.log, "table") as rows:
            slots.print_table(table)
        return str(rows.call_args) + str(note.call_args_list)

    def test_a_reply_without_versions_is_read_too(self):
        table = self.read(self.OLD)
        self.assertEqual([slot["version"] for slot in table["slots"]], [None, None])
        self.assertIsNone(table["min_version"])
        self.assertNotIn("version", self.printed(table))

    def test_versions_are_read_and_a_zero_is_shown_once_there_are_others(self):
        table = self.read(self.OLD + struct.pack("<III", 0, 7, 7))
        self.assertEqual([slot["version"] for slot in table["slots"]], [0, 7])
        self.assertEqual(table["min_version"], 7)
        shown = self.printed(table)
        for text in ("version 0", "version 7", "Highest confirmed version: 7"):
            self.assertIn(text, shown)
        self.assertNotIn("version", self.printed(self.read(self.OLD + bytes(12))))

    def test_a_reply_of_another_length_is_no_table(self):
        self.assertIsNone(self.read(self.OLD + b"\0"))


if __name__ == "__main__":
    unittest.main()
