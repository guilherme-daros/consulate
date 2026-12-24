#!/usr/bin/env python3
"""Every RAM function needs a section name of its own.

GCC puts all inline functions that share a named section into one COMDAT group, keyed by the first. When two translation
units use different sets of them, the linker keeps one unit's group, drops the other's, and silently turns calls to the
missing (weak) functions into no-ops.
"""

import collections
import pathlib
import re
import unittest

LIBS = pathlib.Path(__file__).resolve().parents[2] / "libs"
SECTION = re.compile(r'section\(\s*"(\.time_critical[^"]*)"')


class RamSections(unittest.TestCase):
    def test_section_names_are_unique(self):
        names = collections.Counter(
            name
            for path in LIBS.rglob("*")
            if path.suffix in (".hpp", ".cpp")
            for name in SECTION.findall(path.read_text(encoding="utf-8"))
        )
        self.assertTrue(names, "found no .time_critical sections; is the pattern still right?")
        self.assertEqual([name for name, count in names.items() if count > 1], [])


if __name__ == "__main__":
    unittest.main()
