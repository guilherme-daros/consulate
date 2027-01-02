#!/usr/bin/env python3
"""The shared libraries must not depend on a chip: everything RP2040 (or ARM) lives in libs/rp2040.

libs/wifi, libs/net and libs/ble must not depend on a radio either: libs/cyw43 is one, and must fit any processor.

Three checks: what the files include, what they say (inline assembly, architecture macros, chip names, comments
included), and that every header compiles with nothing but its own library, and those that it may use, on the include path.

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
LIBRARIES = {
    "mmio": "mmio/", "core": "consulate/", "drivers": "drivers/", "wifi": "wifi/", "net": "net/", "ble": "ble/",
    "cyw43": "cyw43/",
}
# Library -> the others that it may include.
USES = {"net": ["core"], "cyw43": ["drivers", "wifi", "net", "ble"]}
# The libraries whose state machines are boost::sml ones: header-only, and it names no chip either.
SML = "boost/sml.hpp"
USES_SML = ("wifi", "ble")
# ctest says where it is; by hand, the copy that ./scripts/build --tests has fetched.
SML_INCLUDE_DIR = os.environ.get("SML_INCLUDE_DIR", str(ROOT / "build" / "host" / "_deps" / "sml-src" / "include"))
# Library -> what its sources, but not its headers in include/, get from the upstream code that they are built on.
UPSTREAM = {
    "net": r"(lwip|netif|mbedtls|psa)/\w+\.h",
    "ble": r"(ble/)?((att|gatt|le_device|bluetooth|btstack)_\w+|ad_parser|gap|hci|l2cap|sm)\.h|Stack\.hpp",
    "cyw43": r"cyw43\w*\.h",
}
C_HEADERS = {"stddef.h", "stdint.h"}  # for the configuration files in C

INCLUDE = re.compile(r'^\s*#\s*include\s*([<"])([^>"]+)[>"]', re.MULTILINE)
# Case-sensitive parts are words with an everyday meaning: arm a timer, a rule of thumb.
CHIP = re.compile(
    # Chips, boards and their SDKs.
    r"rp2\d{3}|raspberry|\bpicos?\b|\bpico[_-]\w+|\bhw_(write_masked|(set|clear|xor)_bits)\b|tinyusb|stm32|esp32|\besp[-_]|espressif|\bnrf5\d|atmega|\bavr\b|"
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


# What the libraries that work with any radio must not say.
RADIO = re.compile(r"cyw43|cypress|broadcom|infineon", re.IGNORECASE)
RADIO_FREE = ("wifi", "net", "ble")


def files(library):
    return sorted(path for path in (ROOT / "libs" / library).rglob("*") if path.is_file())


def headers(library):
    return [path for path in files(library) if path.suffix == ".hpp" and is_public(library, path)]


def is_public(library, path):
    return path.is_relative_to(ROOT / "libs" / library / "include")


def bad_includes(library, text, public=True):
    bad = []
    for bracket, name in INCLUDE.findall(text):
        if bracket == "<":
            # Standard C++ headers have neither a directory nor an extension.
            ok = re.fullmatch(r"[a-z_]+", name) is not None
            ok = ok or (library == "core" and name == LIGHT_CHRONO)
            ok = ok or (not public and name in C_HEADERS)
            ok = ok or (library in USES_SML and name == SML)
        else:
            ok = any(
                name.startswith(LIBRARIES[each]) and (ROOT / "libs" / each / "include" / name).is_file()
                for each in (library, *USES.get(library, []))
            )
            ok = ok or (not public and re.fullmatch(UPSTREAM.get(library, r"(?!)"), name) is not None)
            ok = ok or (library == "core" and name == PORT)
        if not ok:
            bad.append(name)
    return bad


def compile_header(header, *include_dirs, system_dirs=()):
    with tempfile.TemporaryDirectory() as out:
        source = pathlib.Path(out) / "header.cpp"
        source.write_text(f'#include "{header}"\n', encoding="utf-8")
        flags = [f"-I{path}" for path in include_dirs] + [f"-isystem{path}" for path in system_dirs]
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
                    text = path.read_text(encoding="utf-8")
                    self.assertEqual(bad_includes(library, text, is_public(library, path)), [])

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

    def test_nothing_that_works_with_any_radio_names_one(self):
        found = [
            f"{path.relative_to(ROOT)}:{number}: {match.group()!r}"
            for library in RADIO_FREE
            for path in files(library)
            for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1)
            for match in RADIO.finditer(line)
        ]
        self.assertEqual(found, [], "these belong in the library of the radio")

    def test_headers_compile_with_only_their_own_library(self):
        def compile_alone(library, path):
            own = ROOT / "libs" / library / "include"
            dirs = [own, *(ROOT / "libs" / each / "include" for each in USES.get(library, []))]
            dirs += [HOST_PORT] if library == "core" else []
            sml = any(each in USES_SML for each in (library, *USES.get(library, [])))
            return compile_header(path.relative_to(own), *dirs, system_dirs=[SML_INCLUDE_DIR] if sml else [])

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
            "#ifdef PICO_ON_DEVICE", "hw_write_masked", "STM32F4", "esp32", "esp_wifi_connect()", "ESP-IDF", "nRF52840", "SysTick", "HardFault", "VTOR",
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
        self.assertTrue(RADIO.search("the CYW43439"))
        self.assertEqual(bad_includes("ble", "#include <boost/sml.hpp>\n"), [])
        self.assertEqual(bad_includes("ble", "#include <boost/asio.hpp>\n"), ["boost/asio.hpp"])
        self.assertEqual(bad_includes("core", "#include <boost/sml.hpp>\n"), ["boost/sml.hpp"])
        self.assertEqual(bad_includes("wifi", '#include "cyw43/Cyw43.hpp"\n'), ["cyw43/Cyw43.hpp"])
        self.assertEqual(bad_includes("net", '#include "wifi/Station.hpp"\n'), ["wifi/Station.hpp"])
        self.assertEqual(bad_includes("net", '#include "lwip/tcp.h"\n'), ["lwip/tcp.h"])
        self.assertEqual(bad_includes("net", '#include "lwip/tcp.h"\n', public=False), [])
        self.assertEqual(bad_includes("ble", '#include "l2cap.h"\n#include "ble/att_db.h"\n', public=False), [])
        self.assertEqual(bad_includes("ble", '#include "esp_bt.h"\n', public=False), ["esp_bt.h"])
        self.assertEqual(bad_includes("cyw43", '#include "rp2040/hal/Gspi.hpp"\n', public=False), ["rp2040/hal/Gspi.hpp"])


if __name__ == "__main__":
    unittest.main()
