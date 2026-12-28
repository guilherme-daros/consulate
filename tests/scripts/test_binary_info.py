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
constexpr auto kInfo =
    info::entries<info::Description<"A test">, info::Feature<"one">, info::Feature<"two">, info::Port<pico::Uart0>,
                  info::Port<pico::I2c1>, info::Port<pico::Spi0Slave>, info::Port<rp2040::hal::PwmOutput<25>>,
                  info::Pins<"BCLK|LRCLK|DOUT|DIN", pico::I2s0>, info::Pins<"button", rp2040::hal::GpioPin<14>>>;

int main() {}
"""
PINS = {
    0: ["UART0 TX"], 1: ["UART0 RX"], 2: ["BCLK"], 3: ["LRCLK"], 6: ["I2C1 SDA"], 7: ["I2C1 SCL"], 14: ["button"],
    16: ["SPI0 RX"], 17: ["SPI0 CSn"], 18: ["SPI0 SCK"], 19: ["SPI0 TX"], 20: ["DOUT"], 21: ["DIN"], 25: ["PWM4 B"],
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
        self.assertEqual(info["pins"], PINS)
        self.assertEqual(info["binary_end"], base + size)

    def test_a_whole_flash_image(self):
        _, image = self.link("whole", "rp2040.ld", "main_boot2")
        self.check(binary_info.read(image, 0x10000000), 0x10000000, len(image))
        # Where picotool looks: the 64 words after boot2, which hold the whole header.
        self.assertIn(struct.pack("<I", binary_info.MARKER_END), image[0x100:0x200])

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
        run(*tool, "inspect", rpimg, "--rebase", "0x10108000", "-o", self.dir / "rebased.bin")
        self.check(binary_info.read((self.dir / "rebased.bin").read_bytes(), 0x10108000), 0x10108000, len(image))
        self.assertIn("GP14 button", run(*tool, "inspect", rpimg))


class BrokenImages(unittest.TestCase):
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

    def test_an_absurd_number_of_entries(self):
        self.assertEqual(binary_info.read(self.image(end=0x100000), self.BASE), {})
        self.assertEqual(binary_info.read(self.image(first=20, end=16), self.BASE), {})

    def test_control_characters_do_not_reach_the_terminal(self):
        string = binary_info.TAG << 16 | binary_info.ID_AND_STRING
        data = self.image(self.BASE + 24, string, 0x02031C86, self.BASE + 36, text=b"a\x1b[2J\xffb\0c")
        self.assertEqual(binary_info.read(data, self.BASE), {"name": "a?[2J?b"})


if __name__ == "__main__":
    unittest.main()
