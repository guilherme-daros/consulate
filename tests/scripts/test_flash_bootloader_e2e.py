"""scripts/flash and scripts/slot against the real bootloader engine (tests/tools/bootloader_sim.cpp) over a pseudo-terminal."""

import os
import re
import signal
import struct
import subprocess
import sys
import tempfile
import time
import unittest
import zlib
from pathlib import Path

os.environ.pop("FORCE_COLOR", None)  # the scripts are run in a pipe: plain lines, whatever the machine sets
os.environ["NO_COLOR"] = "1"

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts" / "internal"))
import rpimg  # noqa: E402

FLASH = ROOT / "scripts" / "flash"
SLOT = ROOT / "scripts" / "slot"
SIM = Path(os.environ.get("BOOTLOADER_SIM", ""))
BASE_A, BASE_B = 0x10010000, 0x10108000


def program(base: int, size: int = 1500) -> bytes:
    """A program-shaped blob linked at `base`: vectors, Thumb pointers into itself, a RAM pointer, filler."""
    words = [0x2003FFC0, base + 0x41] + [0] * (size // 4 - 2)
    for slot, offset in enumerate(range(0x40, size - 4, 0x100)):  # a pointer every 256 bytes, in every page
        words[offset // 4] = base + 0x80 + slot * 4 + 1
    words[5] = 0x20000100  # RAM pointer: stays
    words[6] = 0xC0FFEE  # constant: stays
    return struct.pack(f"<{len(words)}I", *words)


class BootloaderEndToEnd(unittest.TestCase):
    def sim_env(self):
        return {}

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.sim = subprocess.Popen(
            [str(SIM)], stdout=subprocess.PIPE, text=True, bufsize=1, env={**os.environ, **self.sim_env()}
        )
        self.addCleanup(self.stop_sim)
        self.port = self.sim.stdout.readline().strip()
        self.assertTrue(self.port.startswith("/dev/"), self.port)
        a, b = (BASE_A, program(BASE_A)), (BASE_B, program(BASE_B))
        self.rpimg = Path(self.tmp.name) / "app.rpimg"
        self.rpimg.write_bytes(rpimg.pack_rpimg(rpimg.build_image(a, b), build_id=0xABCD))
        self.bin_a = Path(self.tmp.name) / "a.bin"
        self.bin_a.write_bytes(a[1])
        self.bin_b = Path(self.tmp.name) / "b.bin"
        self.bin_b.write_bytes(b[1])
        self.crc_a, self.crc_b = (zlib.crc32(a[1]) & 0xFFFFFFFF, zlib.crc32(b[1]) & 0xFFFFFFFF)

    def stop_sim(self):
        self.sim.kill()
        self.sim.wait()
        self.sim.stdout.close()

    def power_cycle(self):
        os.kill(self.sim.pid, signal.SIGUSR1)
        time.sleep(0.3)

    def run_tool(self, tool, *args, ok=True):
        result = subprocess.run(
            [sys.executable, str(tool), self.port, *map(str, args)], capture_output=True, text=True, timeout=60
        )
        if ok:
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return result

    def flash(self, file, *args, ok=True):
        return self.run_tool(FLASH, file, *args, ok=ok)

    def slot(self, *args, ok=True):
        return self.run_tool(SLOT, *args, ok=ok)

    def table(self):
        out = self.slot("status").stdout
        rows = {}
        for line in out.splitlines():
            m = re.match(
                r"\s*(?:>\s*)?([AB])\s+0x([0-9a-f]+)\s+\d+ KB\s+(\w+)(?: \((\d+) left\))?"
                r"\s*(?:(\d+) B\s+crc 0x([0-9a-f]+))?(.*)",
                line,
            )
            if m:
                rows[m[1]] = dict(state=m[3], boots=m[4], crc=int(m[6], 16) if m[6] else None, marks=m[7])
        return rows

    def test_first_install_goes_to_the_active_empty_slot_unrelocated(self):
        self.flash(self.rpimg)
        t = self.table()
        self.assertEqual(t["A"]["state"], "confirmed")
        self.assertEqual(t["A"]["crc"], self.crc_a)  # delta 0: exactly the image as linked
        self.assertEqual(t["B"]["state"], "empty")

    def test_second_install_lands_relocated_in_the_other_slot(self):
        self.flash(self.rpimg)
        self.flash(self.rpimg, "--trial")
        t = self.table()
        self.assertEqual(t["B"]["state"], "trial")
        self.assertEqual(t["B"]["crc"], self.crc_b)  # the device's relocated bytes are the slot-B build, byte for byte
        self.assertIn("active", t["B"]["marks"])
        self.assertIn("fallback", t["A"]["marks"])

    def test_alternates_slots_and_old_images_stay_until_replaced(self):
        self.flash(self.rpimg)
        self.flash(self.rpimg)  # A is Confirmed and running -> B
        self.flash(self.rpimg)  # B is Confirmed and running -> A again (A is free: B is confirmed)
        t = self.table()
        self.assertEqual((t["A"]["crc"], t["B"]["crc"]), (self.crc_a, self.crc_b))
        self.assertIn("active", t["A"]["marks"])

    def test_explicit_slot_and_bin_images(self):
        self.flash(self.rpimg, "--slot", "b")
        self.assertEqual(self.table()["B"]["crc"], self.crc_b)
        self.flash(self.bin_a, "--force")  # a plain per-slot build still works
        self.assertEqual(self.table()["A"]["crc"], self.crc_a)
        wrong = self.flash(self.bin_b, "--slot", "a", ok=False)
        self.assertNotEqual(wrong.returncode, 0)

    def test_trial_that_never_confirms_rolls_back_to_the_old_slot(self):
        self.flash(self.rpimg)
        self.flash(self.rpimg, "--trial")
        for _ in range(2):  # flash's own Boot was the first of the three trial boots
            self.power_cycle()
        self.assertEqual(self.table()["B"]["state"], "trial")
        self.power_cycle()
        t = self.table()
        self.assertEqual(t["B"]["state"], "bad")
        self.assertIn("active", t["A"]["marks"])

    def test_confirm_and_rollback_commands(self):
        self.flash(self.rpimg)
        self.flash(self.rpimg, "--trial")
        self.slot("confirm")
        self.assertEqual(self.table()["B"]["state"], "confirmed")
        self.slot("rollback")
        self.assertIn("active", self.table()["A"]["marks"])
        self.assertNotEqual(self.slot("activate", "a", "--trial", ok=False).returncode, 0)  # the only good image

    def test_a_damaged_image_is_refused_before_anything_is_erased(self):
        blob = bytearray(self.rpimg.read_bytes())
        blob[rpimg.HEADER_SIZE + 0x50] ^= 1
        self.rpimg.write_bytes(bytes(blob))
        result = self.flash(self.rpimg, ok=False)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("not a valid image", result.stderr)
        self.assertEqual(self.table()["A"]["state"], "empty")

    def test_a_signed_file_installs_unsigned_on_a_bootloader_without_a_key(self):
        if self.sim_env():
            self.skipTest("this bootloader has a key")
        image = rpimg.build_image((BASE_A, program(BASE_A)), (BASE_B, program(BASE_B)))
        path = Path(self.tmp.name) / "signed.rpimg"
        path.write_bytes(signed(image))
        result = self.flash(path)
        self.assertIn("does not check signatures", result.stdout)
        self.assertEqual(self.table()["A"]["crc"], self.crc_a)

    def test_the_probe_finds_the_bootloader_for_a_signed_file_and_ota_only_mode_does_not(self):
        path = Path(self.tmp.name) / "signed.rpimg"
        path.write_bytes(signed(rpimg.build_image((BASE_A, program(BASE_A)), (BASE_B, program(BASE_B)))))
        refused = self.flash(path, "--via", "ota", ok=False)
        self.assertIn("no answer from the board", refused.stderr)
        result = self.flash(path)
        self.assertIn("bootloader v", result.stdout)

    def test_a_slot_command_names_what_it_does_and_unknown_ones_are_refused(self):
        self.flash(self.rpimg)
        self.assertIn("slot  status", self.slot("status").stdout)
        refused = self.slot("explode", ok=False)
        self.assertEqual(refused.returncode, 2)
        self.assertIn("unknown command", refused.stderr)
        self.assertEqual(self.slot("activate", ok=False).returncode, 2)  # which slot?

    def test_slot_erase_refuses_without_force_and_empties_the_slot_with_it(self):
        self.flash(self.rpimg)
        self.flash(self.rpimg)  # slot A, then slot B: both hold an image
        before = self.table()
        refused = self.slot("erase", "a", ok=False)
        self.assertEqual(refused.returncode, 1)
        self.assertIn("slot erase deletes the image in slot A", refused.stderr)
        self.assertIn("--force", refused.stderr)
        self.assertEqual(self.table(), before)  # nothing touched
        result = self.slot("erase", "a", "--force")
        self.assertIn("[ ok ] Erase", result.stdout)
        self.assertIn("248 sectors", result.stdout)  # every sector of the slot, not just the first
        t = self.table()
        self.assertEqual(t["A"]["state"], "empty")
        self.assertIsNone(t["A"]["crc"])
        self.assertEqual(t["B"]["state"], before["B"]["state"])  # the other slot is as it was
        self.assertEqual(t["B"]["crc"], before["B"]["crc"])

    def test_erasing_the_active_slot_warns_that_nothing_will_boot(self):
        self.flash(self.rpimg)
        result = self.slot("erase", "a", "--force")
        self.assertIn("is the active slot", result.stdout + result.stderr)
        self.assertEqual(self.table()["A"]["state"], "empty")

    def test_erasing_a_trial_slot_says_the_confirmed_one_takes_over(self):
        self.flash(self.rpimg)
        self.flash(self.rpimg, "--trial")  # B is the trial, A the confirmed fallback
        result = self.slot("erase", "b", "--force")
        self.assertIn("falls back to slot A", result.stdout + result.stderr)
        self.assertNotIn("stay in the bootloader", result.stdout + result.stderr)

    def test_erasing_the_rollback_target_of_a_trial_warns(self):
        self.flash(self.rpimg)
        self.flash(self.rpimg, "--trial")
        result = self.slot("erase", "a", "--force")
        self.assertIn("rollback target of the trial in slot B", result.stdout + result.stderr)

    def test_slot_erase_and_force_are_used_together_only(self):
        self.assertEqual(self.slot("erase", ok=False).returncode, 2)  # which slot?
        self.assertEqual(self.slot("status", "--force", ok=False).returncode, 2)

    def test_running_slot_needs_force(self):
        self.flash(self.bin_a)
        refused = self.flash(self.bin_a, ok=False)
        self.assertIn("--force", refused.stderr)
        self.flash(self.bin_a, "--force")


SEED = bytes(range(32))
OTHER_SEED = bytes(range(100, 132))
PUBLIC = rpimg.ed25519.public_key(SEED)


def signed(image, seed=SEED, sign_digest=None, version=0):
    """The .rpimg bytes of `image`, signed by `seed` (or with a signature over `sign_digest`, to forge one)."""
    key_id = rpimg.key_id_of(rpimg.ed25519.public_key(seed))
    return rpimg.pack_rpimg(
        image, app_version=version, build_id=0xABCD, key_id=key_id, sign=lambda digest: rpimg.ed25519.sign(seed, sign_digest or digest)
    )


class SignedInstalls(BootloaderEndToEnd):
    """The same bootloader, built with a public key (and optionally refusing everything unsigned)."""

    require = False

    def sim_env(self):
        return {"BOOTLOADER_SIM_KEY": PUBLIC.hex(), "BOOTLOADER_SIM_REQUIRE_SIGNED": "1" if self.require else "0"}

    def write(self, name, blob):
        path = Path(self.tmp.name) / name
        path.write_bytes(blob)
        return path

    def image(self):
        return rpimg.build_image((BASE_A, program(BASE_A)), (BASE_B, program(BASE_B)))

    def test_a_signed_image_installs_into_either_slot_and_matches_the_unsigned_one(self):
        good = self.write("signed.rpimg", signed(self.image()))
        self.flash(good)
        self.flash(good)
        t = self.table()
        self.assertEqual((t["A"]["crc"], t["B"]["crc"]), (self.crc_a, self.crc_b))

    def test_a_signature_that_does_not_verify_leaves_the_slot_empty(self):
        forged = self.write("forged.rpimg", signed(self.image(), sign_digest=bytes(32)))
        result = self.flash(forged, ok=False)
        self.assertIn("BadSignature", result.stderr + result.stdout)
        self.assertEqual(self.table()["A"]["state"], "empty")

    def test_an_image_signed_by_another_key_is_refused(self):
        other = self.write("other.rpimg", signed(self.image(), seed=OTHER_SEED))
        self.assertIn("BadSignature", self.flash(other, ok=False).stderr)
        self.assertEqual(self.table()["A"]["state"], "empty")

    def test_a_refused_header_does_not_cost_the_image_that_is_in_the_slot(self):
        good = self.write("signed.rpimg", signed(self.image()))
        self.flash(good)
        self.flash(good)
        before = self.table()
        self.assertEqual({row["state"] for row in before.values()}, {"confirmed"})
        self.assertNotEqual(
            self.flash(self.write("other.rpimg", signed(self.image(), seed=OTHER_SEED)), ok=False).returncode, 0
        )
        self.assertEqual(self.table(), before)

    def test_an_older_version_is_refused_where_signatures_are_required(self):
        self.flash(self.write("v5.rpimg", signed(self.image(), version=5)))
        status = self.slot("status").stdout
        self.assertIn("version 5", status)
        self.assertIn("Highest confirmed version: 5", status)
        old = self.write("v4.rpimg", signed(self.image(), version=4))
        if not self.require:  # whoever can install unsigned images needs no old one
            self.flash(old)
            return
        before = self.table()
        refused = self.flash(old, ok=False)
        self.assertIn("TooOld", refused.stderr)
        self.assertIn("--app-version", refused.stderr)
        self.assertEqual(self.table(), before)
        self.flash(self.write("again.rpimg", signed(self.image(), version=5)))
        self.assertEqual(self.table()["B"]["state"], "confirmed")

    def test_a_flipped_signature_bit_is_refused(self):
        blob = bytearray(signed(self.image()))
        blob[96 + 40] ^= 0x04  # inside the signature field of the header
        self.assertIn("BadSignature", self.flash(self.write("flip.rpimg", bytes(blob)), ok=False).stderr)
        self.assertEqual(self.table()["A"]["state"], "empty")


class RequireSigned(SignedInstalls):
    require = True

    def test_unsigned_images_are_refused_and_signed_ones_install(self):
        for refused in (self.rpimg, self.bin_a):
            result = self.flash(refused, ok=False)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("NotSigned", result.stderr + result.stdout)
        self.assertEqual(self.table()["A"]["state"], "empty")
        self.flash(self.write("signed.rpimg", signed(self.image())))
        self.assertEqual(self.table()["A"]["state"], "confirmed")

    # The unsigned flows of the base class cannot run against this bootloader.
    test_first_install_goes_to_the_active_empty_slot_unrelocated = None
    test_second_install_lands_relocated_in_the_other_slot = None
    test_alternates_slots_and_old_images_stay_until_replaced = None
    test_explicit_slot_and_bin_images = None
    test_trial_that_never_confirms_rolls_back_to_the_old_slot = None
    test_confirm_and_rollback_commands = None
    test_running_slot_needs_force = None
    test_a_signed_file_installs_unsigned_on_a_bootloader_without_a_key = None
    test_a_slot_command_names_what_it_does_and_unknown_ones_are_refused = None
    test_slot_erase_refuses_without_force_and_empties_the_slot_with_it = None
    test_erasing_the_active_slot_warns_that_nothing_will_boot = None
    test_erasing_a_trial_slot_says_the_confirmed_one_takes_over = None
    test_erasing_the_rollback_target_of_a_trial_warns = None


if __name__ == "__main__":
    if not SIM.is_file():
        sys.exit("set BOOTLOADER_SIM to the bootloader_sim executable")
    unittest.main()
