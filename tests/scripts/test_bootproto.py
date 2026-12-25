#!/usr/bin/env python3
"""scripts/internal/bootproto: what the host says about a fault the bootloader reports."""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts" / "internal"))

import bootproto


class BadValue(unittest.TestCase):
    def describe(self, r0=bootproto.BAD_VALUE_TAG, r1=0x40050090, r2=0x00040001, r3=16):
        return bootproto.describe_bad_value({"r0": r0, "r1": r1, "r2": r2, "r3": r3})

    def test_names_the_register_field_and_operation(self):
        self.assertEqual(self.describe(), "value 16 does not fit bits 3:0 of register 0x40050090 (write)")
        self.assertEqual(
            self.describe(r2=0x00051402, r3=33), "value 33 does not fit bits 24:20 of register 0x40050090 (modify)"
        )

    def test_shifted_has_no_register(self):
        self.assertEqual(self.describe(r1=0, r2=0x00040003), "value 16 does not fit bits 3:0 (shifted(): register unknown)")

    def test_other_faults_are_left_alone(self):
        self.assertIsNone(self.describe(r0=0))
        self.assertIsNone(self.describe(r2=0x00040004))
        self.assertIsNone(self.describe(r2=0x00000001))


if __name__ == "__main__":
    unittest.main()
