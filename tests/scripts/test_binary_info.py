#!/usr/bin/env python3
"""Binary info (rp2040/BinaryInfo.hpp) in whole images: links a small program with the real start-up code and linker
scripts, and reads it back with scripts/internal/binary_info.py. Also what that reader does with broken images."""

import json
import pathlib
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts" / "internal"))

import binary_info  # noqa: E402

COMPILER = shutil.which("arm-none-eabi-g++")
BOOT = ROOT / "libs" / "rp2040" / "boot"
PROGRAM = """
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Pwm.hpp"

#ifdef WITH_BOOT2
[[gnu::used, gnu::section(".boot2")]] constexpr char boot2[256]{};
#endif

namespace info = rp2040::binary_info;
namespace pico = rp2040::board::pico;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo = info::entries<
    info::Description<"A test">, info::Feature<"one">, info::Feature<"two">, info::Url<"https://example.com">,
    info::Port<pico::Uart0>, info::Port<pico::Uart1>, info::Port<pico::I2c1>, info::Port<pico::Spi0Slave>,
    info::Port<rp2040::hal::PwmOutput<25>>, info::Pins<"BCLK|LRCLK|DOUT|DIN", pico::I2s0>,
    info::Pins<"button", rp2040::hal::GpioPin<14>>,
    info::Pins<"first|rest", rp2040::hal::GpioPin<26>, rp2040::hal::GpioPin<27>, rp2040::hal::GpioPin<28>>>;

int initialised[8] = {1, 2, 3};  // something in .data, which the end of the image has to count

int main() { asm volatile("" : : "r"(initialised)); }
"""
PINS = {
    0: ["UART0 TX"], 1: ["UART0 RX"], 2: ["BCLK"], 3: ["LRCLK"], 6: ["I2C1 SDA"], 7: ["I2C1 SCL"], 8: ["UART1 TX"],
    9: ["UART1 RX"], 14: ["button"], 16: ["SPI0 RX"], 17: ["SPI0 CSn"], 18: ["SPI0 SCK"], 19: ["SPI0 TX"], 20: ["DOUT"],
    21: ["DIN"], 25: ["PWM4 B"], 26: ["first"], 27: ["rest"], 28: ["rest"],
}  # fmt: skip


def run(*command, **options) -> str:
    result = subprocess.run([str(part) for part in command], capture_output=True, text=True, check=False, **options)
    if result.returncode != 0:
        raise AssertionError(result.stdout + result.stderr)
    return result.stdout


@unittest.skipUnless(COMPILER, "arm-none-eabi-g++ is not installed")
class InAnImage(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        directory = tempfile.TemporaryDirectory()
        cls.addClassCleanup(directory.cleanup)
        cls.dir = pathlib.Path(directory.name)
        (cls.dir / "main.cpp").write_text(PROGRAM)
        includes = [f"-I{ROOT}/libs/{lib}/include" for lib in ("mmio", "core", "drivers", "rp2040")]
        cls.flags = ["-mcpu=cortex-m0plus", "-mthumb", "-Os", "-ffunction-sections", "-fdata-sections"]
        sources = {"main": cls.dir / "main.cpp", "main_boot2": cls.dir / "main.cpp", "info": BOOT / "ProgramInfo.cpp",
                   "startup": BOOT / "Startup.cpp", "runtime": BOOT.parent / "runtime" / "Freestanding.cpp"}
        compilers = [
            subprocess.Popen(
                [COMPILER, "-std=c++23", *cls.flags, "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics",
                 "-fno-tree-loop-distribute-patterns", *includes, '-DCONSULATE_PROGRAM_NAME="Test"',
                 '-DCONSULATE_PROGRAM_VERSION="1.2.3"', *(["-DWITH_BOOT2"] if name == "main_boot2" else []),
                 "-c", source, "-o", cls.dir / f"{name}.o"], stderr=subprocess.PIPE, text=True)
            for name, source in sources.items()
        ]  # fmt: skip
        for compiler in compilers:
            _, errors = compiler.communicate()
            if compiler.returncode != 0:
                raise AssertionError(errors)

    def link(self, name: str, script: str, main: str, *options: str) -> tuple[pathlib.Path, bytes]:
        elf, image = self.dir / f"{name}.elf", self.dir / f"{name}.bin"
        objects = [self.dir / f"{part}.o" for part in (main, "info", "startup", "runtime")]
        run(COMPILER, *self.flags, "-nostdlib", "-Wl,--gc-sections", f"-T{BOOT / script}", *options, *objects, "-lgcc",
            "-o", elf)  # fmt: skip
        run("arm-none-eabi-objcopy", "-Obinary", elf, image)
        return elf, image.read_bytes()

    def check(self, info: dict, base: int, size: int, name: str = "Test"):
        self.assertEqual((info["name"], info["version"], info["description"]), (name, "1.2.3", "A test"))
        self.assertEqual(info["features"], ["one", "two"])
        self.assertEqual(info["url"], "https://example.com")
        self.assertEqual(info["pins"], PINS)
        self.assertEqual(info["binary_end"], base + size)

    def check_header(self, image: bytes, base: int):
        """What picotool needs beyond our reader: the header within 64 words, and in it the address of an empty list of
        what is copied to RAM."""
        words = struct.unpack_from("<64I", image)
        start = words.index(binary_info.MARKER_START)
        self.assertEqual(words[start + 4], binary_info.MARKER_END)
        offset = words[start + 3] - base
        self.assertTrue(0 <= offset <= len(image) - 12, hex(words[start + 3]))
        self.assertEqual(struct.unpack_from("<3I", image, offset), (0, 0, 0))

    def test_a_whole_flash_image(self):
        _, image = self.link("whole", "rp2040.ld", "main_boot2")
        self.check(binary_info.read(image, 0x10000000), 0x10000000, len(image))
        self.check_header(image[0x100:], 0x10000100)

    def test_a_relocatable_image_in_either_slot(self):
        slot_a, image = self.link("a", "rp2040_app.ld", "main")
        slot_b, _ = self.link(
            "b", "rp2040_app.ld", "main", "-Wl,--defsym=__slot_origin=0x10108000", "-Wl,--defsym=__slot_length=992K"
        )
        rpimg, tool = self.dir / "app.rpimg", [sys.executable, ROOT / "scripts" / "rpimg"]
        run(*tool, "build", slot_a, slot_b, "-o", rpimg)
        program = json.loads(run(*tool, "inspect", "--json", rpimg))[0]["program"]
        program["pins"] = {int(pin): uses for pin, uses in program["pins"].items()}
        self.check(program, 0x10010000, len(image))
        self.check_header(image, 0x10010000)
        run(*tool, "inspect", rpimg, "--rebase", "0x10108000", "-o", self.dir / "rebased.bin")
        rebased = (self.dir / "rebased.bin").read_bytes()
        self.check(binary_info.read(rebased, 0x10108000), 0x10108000, len(image))
        self.check_header(rebased, 0x10108000)
        report = run(*tool, "inspect", rpimg)
        for text in ("Test 1.2.3", "A test", "https://example.com", "one, two", "GP14 button"):
            self.assertIn(text, report)


class Reader(unittest.TestCase):
    BASE = 0x10010000

    def image(self, *words: int, first=20, end=None, text=b"") -> bytes:
        """A header, then `words` as the table of entries and the entries."""
        end = first + 4 if end is None else end
        header = (binary_info.MARKER_START, self.BASE + first, self.BASE + end, 0, binary_info.MARKER_END)
        return struct.pack(f"<{5 + len(words)}I", *header, *words) + text

    def test_an_image_without_binary_info(self):
        for data in (b"", bytes(10), bytes(1000)):
            self.assertEqual(binary_info.read(data, self.BASE), {})

    def test_addresses_outside_the_image(self):
        string = binary_info.TAG << 16 | binary_info.ID_AND_STRING
        self.assertEqual(binary_info.read(self.image(first=0x1000), self.BASE), {})
        for bad in (0, self.BASE - 4, self.BASE + 0x1000, 0xFFFFFFFC):
            self.assertEqual(binary_info.read(self.image(bad), self.BASE), {})
            self.assertEqual(binary_info.read(self.image(self.BASE + 24, string, 0x02031C86, bad), self.BASE), {})

    def test_the_function_of_every_pin(self):
        """Against the function table of the RP2040 datasheet (1.4.3)."""
        uart = [n for n in (0, 1, 1, 0, 0, 1, 1, 0) for _ in range(4)]
        for pin in range(30):
            expected = {
                1: f"SPI{(0, 1, 0, 1)[pin // 8]} {('RX', 'CSn', 'SCK', 'TX')[pin % 4]}",
                2: f"UART{uart[pin]} {('TX', 'RX', 'CTS', 'RTS')[pin % 4]}",
                3: f"I2C{pin // 2 % 2} {('SDA', 'SCL')[pin % 2]}",
                4: f"PWM{pin // 2 % 8} {'AB'[pin % 2]}",
                9: f"USB {('OVCUR DET', 'VBUS DET', 'VBUS EN')[pin % 3]}",
            }
            for function, name in expected.items():
                self.assertEqual(binary_info.pin_function(function, pin), name)
        clocks = [binary_info.pin_function(8, pin) for pin in range(20, 26)]
        names = ("GPIN0", "GPOUT0", "GPIN1", "GPOUT1", "GPOUT2", "GPOUT3")
        self.assertEqual(clocks, [f"CLOCK {name}" for name in names])

    def test_no_pin_is_named_after_an_empty_name(self):
        named = binary_info.TAG << 16 | binary_info.PINS_WITH_NAME
        data = self.image(self.BASE + 24, named, 0b1110, self.BASE + 36, text=b"a||c\0")
        self.assertEqual(binary_info.read(data, self.BASE), {"pins": {1: ["a"]}})

    def test_too_many_entries(self):
        string = binary_info.TAG << 16 | binary_info.ID_AND_STRING
        for count, info in ((binary_info.MAX_ENTRIES, {"name": "x"}), (binary_info.MAX_ENTRIES + 1, {})):
            entry = self.BASE + 20 + 4 * count
            words = [entry] * count + [string, 0x02031C86, entry + 12]
            self.assertEqual(binary_info.read(self.image(*words, end=20 + 4 * count, text=b"x\0"), self.BASE), info)

    def test_a_table_outside_the_image_or_backwards(self):
        self.assertEqual(binary_info.read(self.image(end=0x100000), self.BASE), {})
        self.assertEqual(binary_info.read(self.image(first=20, end=16), self.BASE), {})

    def test_control_characters_do_not_reach_the_terminal(self):
        string = binary_info.TAG << 16 | binary_info.ID_AND_STRING
        data = self.image(self.BASE + 24, string, 0x02031C86, self.BASE + 36, text=b"a\x1b[2J\xffb\0c")
        self.assertEqual(binary_info.read(data, self.BASE), {"name": "a?[2J?b"})


if __name__ == "__main__":
    unittest.main()
