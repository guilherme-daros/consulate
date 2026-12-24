#!/usr/bin/env python3
"""Every RAM function needs a section name of its own.

GCC puts all inline functions that share a named section into one COMDAT group, keyed by the first. When two translation
units use different sets of them, the linker keeps one unit's group, drops the other's, and silently turns calls to the
missing (weak) functions into no-ops.

A function template has the same problem, since all its instantiations share one section, so it must not name one.
Limit: this reads the source, so it does not see a RAM function that is a member of a class template, takes `auto`
parameters, or has braces or semicolons in its template header.
"""

import collections
import pathlib
import re
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
SECTION = re.compile(r'section\(\s*"(\.time_critical[^"]*)"')
# A template header with a section attribute before its declaration ends.
TEMPLATE_SECTION = re.compile(r'\btemplate\s*<[^;{}]*?section\(\s*"\.time_critical')


def sources():
    for directory in ("libs", "demo"):
        for path in sorted((ROOT / directory).rglob("*")):
            if path.suffix in (".hpp", ".cpp"):
                yield path, path.read_text(encoding="utf-8")


class RamSections(unittest.TestCase):
    def test_section_names_are_unique(self):
        names = collections.Counter(name for _, text in sources() for name in SECTION.findall(text))
        self.assertTrue(names, "found no .time_critical sections; is the pattern still right?")
        self.assertEqual([name for name, count in names.items() if count > 1], [])

    def test_no_template_names_a_section(self):
        self.assertEqual([str(path) for path, text in sources() if TEMPLATE_SECTION.search(text)], [])

    def test_the_template_pattern_matches(self):
        self.assertTrue(TEMPLATE_SECTION.search('template <int N>\n[[gnu::section(".time_critical.x")]] void f();'))
        self.assertFalse(TEMPLATE_SECTION.search('template <int N>\nvoid f();\n[[gnu::section(".time_critical.x")]]'))


if __name__ == "__main__":
    unittest.main()
