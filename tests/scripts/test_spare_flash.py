#!/usr/bin/env python3
"""has_spare_flash() (rp2040/boot/AppSlot.hpp) tells an application in a slot from a program that is linked for the start of
the flash by __flash_image_start. A wrong answer makes the program erase its own code, and no host test can see that."""

import re
import unittest
from pathlib import Path

BOOT = Path(__file__).resolve().parents[2] / "libs" / "rp2040" / "boot"


class SpareFlash(unittest.TestCase):
    def test_both_linker_scripts_give_the_start_of_the_image(self):
        for name, origin in (("rp2040.ld", "0x10000000"), ("rp2040_app.ld", "0x10010000")):
            with self.subTest(name):
                text = (BOOT / name).read_text()
                self.assertRegex(text, r"__flash_image_start = ORIGIN\(FLASH\);")
                flash = re.search(r"^\s*FLASH .*$", text, re.M)[0]
                self.assertIn(origin, flash)


if __name__ == "__main__":
    unittest.main()
