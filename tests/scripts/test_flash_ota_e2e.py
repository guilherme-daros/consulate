"""scripts/flash against the real OTA receiver and updater (tests/tools/ota_sim.cpp) over a pseudo-terminal."""

import os
import re
import signal
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

os.environ.pop("FORCE_COLOR", None)  # the scripts are run in a pipe: plain lines, whatever the machine sets
os.environ["NO_COLOR"] = "1"

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts" / "internal"))
import rpimg  # noqa: E402

FLASH = ROOT / "scripts" / "flash"
SIM = Path(os.environ.get("OTA_SIM", ""))
BASE_A, BASE_B = 0x10010000, 0x10108000
SEED = bytes(range(32))
OTHER_SEED = bytes(range(100, 132))
PUBLIC = rpimg.ed25519.public_key(SEED)


def program(base: int, size: int = 6000) -> bytes:
    """A program-shaped blob linked at `base`: vectors, Thumb pointers into itself, a RAM pointer, filler."""
    words = [0x2003FFC0, base + 0x41] + [0] * (size // 4 - 2)
    for slot, offset in enumerate(range(0x40, size - 4, 0x100)):  # a pointer every 256 bytes, in every page
        words[offset // 4] = base + 0x80 + slot * 4 + 1
    words[5] = 0x20000100  # RAM pointer: stays
    words[6] = 0xC0FFEE  # constant: stays
    return struct.pack(f"<{len(words)}I", *words)


def signed(image, seed=SEED, sign_digest=None):
    key_id = rpimg.key_id_of(rpimg.ed25519.public_key(seed))
    return rpimg.pack_rpimg(
        image, build_id=0xABCD, key_id=key_id, sign=lambda digest: rpimg.ed25519.sign(seed, sign_digest or digest)
    )


class FlashOverOta(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.sim = subprocess.Popen(
            [str(SIM)], stdout=subprocess.PIPE, text=True, bufsize=1, env={**os.environ, "OTA_SIM_KEY": PUBLIC.hex()}
        )
        self.addCleanup(self.stop_sim)
        self.port = self.sim.stdout.readline().strip()
        self.assertTrue(self.port.startswith("/dev/"), self.port)
        self.image = rpimg.build_image((BASE_A, program(BASE_A)), (BASE_B, program(BASE_B)))
        self.crc_b = zlib.crc32(program(BASE_B)) & 0xFFFFFFFF

    def stop_sim(self):
        self.sim.kill()
        self.sim.wait()
        self.sim.stdout.close()

    def write(self, name, blob):
        path = Path(self.tmp.name) / name
        path.write_bytes(blob)
        return path

    def push(self, path, *args, ok=True):
        result = subprocess.run(
            [sys.executable, str(FLASH), self.port, str(path), *args], capture_output=True, text=True, timeout=120
        )
        if ok:
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        else:
            self.assertNotEqual(result.returncode, 0, result.stdout)
        return result

    def table(self):
        os.kill(self.sim.pid, signal.SIGUSR1)
        rows = {}
        while True:
            line = self.sim.stdout.readline().strip()
            if line == "END":
                return rows
            m = re.match(r"TABLE ([AB]) (\w+) 0x([0-9a-f]+) (\d+) (active|-)", line)
            if m:
                rows[m.group(1)] = (m.group(2), int(m.group(3), 16), int(m.group(4)), m.group(5) == "active")

    def test_a_signed_image_installs_into_the_other_slot_as_a_trial(self):
        result = self.push(self.write("app.rpimg", signed(self.image)))
        self.assertIn("installed as a trial", result.stdout)
        self.assertEqual(self.sim.stdout.readline().strip(), "INSTALLED")
        t = self.table()
        self.assertEqual(t["B"], ("trial", self.crc_b, len(program(BASE_B)), True))
        self.assertEqual(t["A"][0], "confirmed")  # the way back is untouched
        self.assertFalse(t["A"][3])

    def test_no_trial_confirms_at_once(self):
        self.push(self.write("app.rpimg", signed(self.image)), "--no-trial")
        self.assertEqual(self.table()["B"][0], "confirmed")

    def test_a_second_push_works_after_the_first_was_refused(self):
        forged = self.write("forged.rpimg", signed(self.image, sign_digest=bytes(32)))
        refused = self.push(forged, ok=False)
        self.assertIn("BadSignature", refused.stderr)
        t = self.table()
        self.assertEqual(t["B"][0], "empty")
        self.assertTrue(t["A"][3])  # still booting the old image
        self.push(self.write("good.rpimg", signed(self.image)))
        self.assertEqual(self.table()["B"][0], "trial")

    def test_an_image_signed_by_another_key_is_refused_before_anything_is_sent(self):
        other = self.write("other.rpimg", signed(self.image, seed=OTHER_SEED))
        refused = self.push(other, ok=False)
        self.assertIn("WrongKey", refused.stderr)
        self.assertEqual(self.table()["B"][0], "empty")

    def test_an_unsigned_image_is_not_sent(self):
        unsigned = self.write("plain.rpimg", rpimg.pack_rpimg(self.image))
        refused = self.push(unsigned, "--via", "ota", ok=False)
        self.assertIn("not signed", refused.stderr)
        self.assertEqual(self.table()["B"][0], "empty")

    def test_an_unsigned_image_aimed_at_a_board_without_a_bootloader_says_why_it_was_not_tried_over_ota(self):
        unsigned = self.write("plain.rpimg", rpimg.pack_rpimg(self.image))
        refused = self.push(unsigned, ok=False)
        self.assertIn("no answer from the RP2040 UART bootloader", refused.stderr)
        self.assertIn("OtaApp needs a signed one", refused.stderr)
        self.assertEqual(self.table()["B"][0], "empty")

    def test_options_only_the_bootloader_understands_are_not_silently_dropped(self):
        signed_file = self.write("app.rpimg", signed(self.image))
        for flag in ("--no-boot", "--no-activate", "--force"):
            refused = self.push(signed_file, "--via", "ota", flag, ok=False)
            self.assertEqual(refused.returncode, 2, flag)
            self.assertIn("only apply to the bootloader", refused.stderr)
            # without --via the probe still finds the OtaApp, and says the flag cannot apply instead of dropping it
            auto = self.push(signed_file, flag, ok=False)
            self.assertIn("OtaApp answered", auto.stdout)
            self.assertIn(f"{flag} only applies to the bootloader, but an OtaApp answered", auto.stderr)
            self.assertNotIn("no answer", auto.stderr)
            self.assertEqual(self.table()["B"][0], "empty")  # nothing was sent

    def test_the_probe_finds_the_ota_app_and_the_bootloader_only_mode_does_not(self):
        signed_file = self.write("app.rpimg", signed(self.image))
        refused = self.push(signed_file, "--via", "bootloader", ok=False)
        self.assertIn("no answer from the RP2040 UART bootloader", refused.stderr)
        result = self.push(signed_file)
        self.assertIn("OtaApp answered", result.stdout)

    def test_half_a_frame_left_on_the_line_is_dropped(self):
        fd = os.open(self.port, os.O_RDWR | os.O_NOCTTY)
        os.write(fd, b"W")  # the start of a write frame that never finishes
        os.close(fd)
        self.push(self.write("app.rpimg", signed(self.image)))
        self.assertEqual(self.table()["B"][0], "trial")


if __name__ == "__main__":
    if not SIM.is_file():
        sys.exit("set OTA_SIM to the ota-sim executable")
    unittest.main()
