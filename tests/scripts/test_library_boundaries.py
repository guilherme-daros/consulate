#!/usr/bin/env python3
"""libs/mmio, libs/core and libs/drivers must not depend on a chip: everything RP2040 (or ARM) lives in libs/rp2040.

Three checks: what the files include, what they say (inline assembly, architecture macros, chip names, comments
included), and that every header compiles with nothing but its own library on the include path.

The one thing core asks of a chip library is `consulate/port/Cpu.hpp`, which tests/support/host_port also provides.
"""

import os
import pathlib
import re
import subprocess
import tempfile
import unittest
from concurrent.futures import ThreadPoolExecutor

ROOT = pathlib.Path(__file__).resolve().parents[2]
PORT = "consulate/port/Cpu.hpp"
# The one header that may name libstdc++'s internal chrono, or <chrono> itself (slow to compile since C++20).
CHRONO = ROOT / "libs" / "core" / "include" / "consulate" / "time" / "Chrono.hpp"
LIGHT_CHRONO = "bits/chrono.h"
HOST_PORT = ROOT / "tests" / "support" / "host_port"
# Library -> the include prefix that is its own.
LIBRARIES = {"mmio": "mmio/", "core": "consulate/", "drivers": "drivers/"}

INCLUDE = re.compile(r'^\s*#\s*include\s*([<"])([^>"]+)[>"]', re.MULTILINE)
# Case-sensitive parts are words with an everyday meaning: arm a timer, a rule of thumb.
CHIP = re.compile(
    # Chips, boards and their SDKs.
    r"rp2\d{3}|raspberry|\bpicos?\b|\bpico[_-]\w+|\bhw_(write_masked|(set|clear|xor)_bits)\b|tinyusb|stm32|esp32|\bnrf5\d|atmega|\bavr\b|"
    # CPU architectures.
    r"cortex|armv\d|\barm-none|(?-i:\bARM\b|\bThumb\b)|\bM\d+\+|risc-?v|xtensa|"
    r"__arm\w*|__thumb\w*|__riscv\w*|__avr\w*|"
    # Core registers, exceptions and instructions.
    r"primask|basepri|\bnvic\b|\bvtor\b|systick|hard-?fault|"
    r"\b(wfi|wfe|cpsi[de]|ldrex|strex|bkpt|udf|dmb|dsb|isb|mrs|msr)\b|\b__asm(__)?\b|\basm\b|"
    # Buses, peripherals and pins.
    r"\bsio\b|\bapb\b|\bxip\b|\bpl0\d\d\b|(?-i:\bGPIO\d+\b|\bUART[A-Z]+\b|\b[A-Z0-9]+_INT[RSEF]\b)",
    re.IGNORECASE,
)


def files(library):
    return sorted(path for path in (ROOT / "libs" / library).rglob("*") if path.is_file())


def headers(library):
    return [path for path in files(library) if path.suffix == ".hpp"]


def bad_includes(library, text):
    own = ROOT / "libs" / library / "include"
    bad = []
    for bracket, name in INCLUDE.findall(text):
        if bracket == "<":
            # Standard C++ headers have neither a directory nor an extension.
            ok = re.fullmatch(r"[a-z_]+", name) is not None
            ok = ok or (library == "core" and name == LIGHT_CHRONO)
        else:
            ok = name.startswith(LIBRARIES[library]) and (own / name).is_file()
            ok = ok or (library == "core" and name == PORT)
        if not ok:
            bad.append(name)
    return bad


def compile_header(header, *include_dirs):
    with tempfile.TemporaryDirectory() as out:
        source = pathlib.Path(out) / "header.cpp"
        source.write_text(f'#include "{header}"\n', encoding="utf-8")
        flags = [f"-I{path}" for path in include_dirs]
        return subprocess.run(
            [os.environ.get("CXX", "c++"), "-std=c++23", "-fsyntax-only", "-Wall", "-Wextra", "-Wpedantic", "-Werror",
             *flags, str(source)],
            capture_output=True, text=True, check=False,
        )


class LibraryBoundaries(unittest.TestCase):
    def test_every_library_has_headers(self):
        for library in LIBRARIES:
            self.assertTrue(headers(library), f"libs/{library} has no headers; did it move?")

    def test_includes_stay_inside_the_library(self):
        for library in LIBRARIES:
            for path in files(library):
                with self.subTest(path=str(path.relative_to(ROOT))):
                    self.assertEqual(bad_includes(library, path.read_text(encoding="utf-8")), [])

    def test_only_one_header_includes_chrono(self):
        found = [
            str(path.relative_to(ROOT))
            for path in sorted((ROOT / "libs").rglob("*.[hc]pp"))
            if path != CHRONO
            and {"chrono", LIGHT_CHRONO} & {name for _, name in INCLUDE.findall(path.read_text(encoding="utf-8"))}
        ]
        self.assertEqual(found, [], "include consulate/time/Chrono.hpp instead of <chrono>")

    def test_nothing_names_a_chip_or_a_cpu(self):
        found = [
            f"{path.relative_to(ROOT)}:{number}: {match.group()!r}"
            for library in LIBRARIES
            for path in files(library)
            for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1)
            for match in CHIP.finditer(line)
        ]
        self.assertEqual(found, [], "these belong in libs/rp2040")

    def test_headers_compile_with_only_their_own_library(self):
        def compile_alone(library, path):
            own = ROOT / "libs" / library / "include"
            dirs = [own, HOST_PORT] if library == "core" else [own]
            return compile_header(path.relative_to(own), *dirs)

        with ThreadPoolExecutor(max_workers=4) as pool:
            results = {
                path: pool.submit(compile_alone, library, path) for library in LIBRARIES for path in headers(library)
            }
        for path, result in results.items():
            with self.subTest(path=str(path.relative_to(ROOT))):
                self.assertEqual(result.result().returncode, 0, result.result().stderr)

    def test_a_missing_cpu_port_is_a_compile_error(self):
        result = compile_header("consulate/async/Async.hpp", ROOT / "libs" / "core" / "include")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(PORT, result.stderr)

    def test_core_does_not_carry_a_port(self):
        self.assertFalse((ROOT / "libs" / "core" / "include" / PORT).exists())

    def test_the_checks_can_fail(self):
        for text in (
            'asm volatile("nop");', "#if defined(__arm__)", "__ARMEL__", "__ARM_ARCH", "__AVR__", "// the RP2040's bus",
            "Cortex-M0+", "an M0+ core", "on ARM", "Thumb code", "arm-none-eabi-gcc", "a Pico", "pico_stdlib", "pico-sdk",
            "#ifdef PICO_ON_DEVICE", "hw_write_masked", "STM32F4", "esp32", "nRF52840", "SysTick", "HardFault", "VTOR",
            "dmb", "cpsie i", "PL011", "UARTICR", "TIMER_INTR", "GPIO0",
        ):
            self.assertTrue(CHIP.search(text), text)
        for text in (
            "hw.arm(target_us);", "// Arm the alarm", "a rule of thumb", "alarm", "charm", "typical", "disarm",
            "picosecond", "harmless", "a UART", "GPIO", "SHOW_INTERNAL",
            "hw_timer", "re-arm-once", "auto sev = Severity{};", "the expander's GP0..GP7",
        ):
            self.assertFalse(CHIP.search(text), text)
        self.assertEqual(bad_includes("mmio", '#include "rp2040/AtomicOps.hpp"\n'), ["rp2040/AtomicOps.hpp"])
        self.assertEqual(bad_includes("drivers", '#include "mmio/Ops.hpp"\n'), ["mmio/Ops.hpp"])
        self.assertEqual(bad_includes("drivers", f'#include "{PORT}"\n'), [PORT])
        self.assertEqual(bad_includes("core", "#include <hardware/gpio.h>\n"), ["hardware/gpio.h"])
        self.assertEqual(bad_includes("core", f'#include "{PORT}"\n#include <array>\n'), [])


if __name__ == "__main__":
    unittest.main()
