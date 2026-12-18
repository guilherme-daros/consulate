"""Ed25519 and image signing: scripts/internal/{ed25519.py,mkkey,mkimage} and scripts/rpimg-inspect --pubkey."""

import os
import json
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

os.environ.pop("FORCE_COLOR", None)  # the scripts are run in a pipe: plain lines, whatever the machine sets
os.environ["NO_COLOR"] = "1"

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts" / "internal"))
import ed25519  # noqa: E402
import rpimg  # noqa: E402

INSPECT = ROOT / "scripts" / "rpimg-inspect"
MKKEY = ROOT / "scripts" / "internal" / "mkkey"
DEV_KEY = ROOT / "scripts" / "keys" / "dev.key"
DEV_PUB = ROOT / "libs" / "rp2040" / "boot" / "keys" / "dev.pub"

# RFC 8032 section 7.1: (seed, public key, message, signature)
RFC8032 = [
    (
        "9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60",
        "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a",
        "",
        "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bac"
        "c61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b",
    ),
    (
        "4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb",
        "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c",
        "72",
        "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e"
        "458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00",
    ),
]


def tiny_image():
    base = 0x10010000
    data = bytearray(512)
    struct.pack_into("<II", data, 0, 0x20040000, base + 0x41)
    struct.pack_into("<I", data, 8, base + 0x80)
    return rpimg.Image(base, bytes(data), [8])


class Ed25519Reference(unittest.TestCase):
    def test_rfc8032_vectors(self):
        for seed, pub, msg, sig in RFC8032:
            seed, pub, msg, sig = map(bytes.fromhex, (seed, pub, msg, sig))
            self.assertEqual(ed25519.public_key(seed), pub)
            self.assertEqual(ed25519.sign(seed, msg), sig)
            self.assertTrue(ed25519.verify(pub, msg, sig))

    def test_any_change_breaks_the_signature(self):
        seed = bytes(range(32))
        pub, msg = ed25519.public_key(seed), b"firmware digest"
        sig = ed25519.sign(seed, msg)
        self.assertTrue(ed25519.verify(pub, msg, sig))
        self.assertFalse(ed25519.verify(pub, msg + b"!", sig))
        for index in (0, 31, 32, 63):
            bad = bytearray(sig)
            bad[index] ^= 1
            self.assertFalse(ed25519.verify(pub, msg, bytes(bad)))
        self.assertFalse(ed25519.verify(pub, msg, sig[:63]))
        self.assertFalse(ed25519.verify(bytes(32), msg, sig))

    def test_s_must_be_below_the_group_order(self):
        seed = bytes(range(32))
        pub, msg = ed25519.public_key(seed), b"x"
        sig = ed25519.sign(seed, msg)
        s = int.from_bytes(sig[32:], "little") + ed25519.L
        if s < 2**256:
            self.assertFalse(ed25519.verify(pub, msg, sig[:32] + s.to_bytes(32, "little")))

    def test_agrees_with_the_cryptography_package_when_it_is_installed(self):
        try:
            from cryptography.hazmat.primitives import serialization
            from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
        except ImportError:
            self.skipTest("the cryptography package is not installed")
        for n in range(5):
            seed = bytes((n * 37 + i) & 0xFF for i in range(32))
            msg = bytes((n + i * 5) & 0xFF for i in range(n * 20))
            key = Ed25519PrivateKey.from_private_bytes(seed)
            raw = key.public_key().public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw)
            self.assertEqual(ed25519.public_key(seed), raw)
            self.assertEqual(ed25519.sign(seed, msg), key.sign(msg))


class SignedImages(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.dir = Path(self.tmp.name)
        self.seed = bytes(range(50, 82))
        self.pub = ed25519.public_key(self.seed)

    def signed(self, seed=None):
        seed = seed or self.seed
        return rpimg.pack_rpimg(
            tiny_image(),
            key_id=rpimg.key_id_of(ed25519.public_key(seed)),
            sign=lambda digest: ed25519.sign(seed, digest),
        )

    def test_a_signed_file_verifies_and_every_tamper_is_found(self):
        blob = self.signed()
        self.assertEqual(rpimg.check_image(rpimg.parse_rpimg(blob), self.pub), [])
        # Header fields the digest covers, the image, the relocation list, and the signature itself.
        for index in (8, 12, 20, 28, rpimg.HEADER_SIZE + 3, len(blob) - 1, 100, 150):
            bad = bytearray(blob)
            bad[index] ^= 0x01
            try:
                problems = rpimg.check_image(rpimg.parse_rpimg(bytes(bad)), self.pub)
            except rpimg.ImageError:
                continue
            self.assertTrue(problems, f"byte {index} went unnoticed")

    def test_an_unsigned_file_or_another_key_fails_a_key_check(self):
        unsigned = rpimg.check_image(rpimg.parse_rpimg(rpimg.pack_rpimg(tiny_image())), self.pub)
        self.assertIn("the file is not signed", unsigned)
        other = ed25519.public_key(bytes(32))
        wrong = rpimg.check_image(rpimg.parse_rpimg(self.signed()), other)
        self.assertTrue(any("key id" in p for p in wrong))

    def test_the_digest_is_checkable_in_pieces(self):
        # What the bootloader computes: SHA-256(header prefix || SHA-256(image) || SHA-256(offsets))
        import hashlib

        blob = self.signed()
        parsed = rpimg.parse_rpimg(blob)
        expect = hashlib.sha256(
            blob[:64]
            + hashlib.sha256(parsed.image).digest()
            + hashlib.sha256(b"".join(struct.pack("<I", r) for r in parsed.relocs)).digest()
        ).digest()
        self.assertEqual(parsed.header.digest, expect)

    def test_mkkey_and_the_committed_development_key(self):
        result = subprocess.run([sys.executable, str(MKKEY), str(self.dir / "k")], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        seed, pub = rpimg.read_key_file(self.dir / "k.key"), rpimg.read_key_file(self.dir / "k.pub")
        self.assertEqual(ed25519.public_key(seed), pub)
        mode = (self.dir / "k.key").stat().st_mode
        self.assertEqual(mode & 0o077, 0, "the private key must not be group/world readable")
        again = subprocess.run([sys.executable, str(MKKEY), str(self.dir / "k")], capture_output=True, text=True)
        self.assertNotEqual(again.returncode, 0)  # does not overwrite
        # The development key pair in the repository belongs together, and says it is insecure.
        self.assertEqual(ed25519.public_key(rpimg.read_key_file(DEV_KEY)), rpimg.read_key_file(DEV_PUB))
        self.assertIn("INSECURE", DEV_KEY.read_text())
        self.assertIn("INSECURE", DEV_PUB.read_text())

    def test_inspect_with_pubkey(self):
        signed = self.dir / "s.rpimg"
        signed.write_bytes(self.signed())
        pub = self.dir / "k.pub"
        pub.write_text(self.pub.hex() + "\n")
        other = self.dir / "o.pub"
        other.write_text(ed25519.public_key(bytes(32)).hex() + "\n")
        unsigned = self.dir / "u.rpimg"
        unsigned.write_bytes(rpimg.pack_rpimg(tiny_image()))

        def run(*args):
            return subprocess.run([sys.executable, str(INSPECT), *map(str, args)], capture_output=True, text=True)

        self.assertEqual(run("--verify-only", signed).returncode, 0)
        self.assertEqual(run("--verify-only", "--pubkey", pub, signed).returncode, 0)
        self.assertEqual(run("--verify-only", "--pubkey", other, signed).returncode, 1)
        self.assertEqual(run("--verify-only", "--pubkey", pub, unsigned).returncode, 1)
        report = json.loads(run("--json", "--pubkey", pub, signed).stdout)[0]
        self.assertTrue(report["signature_verified"])
        self.assertEqual(report["signature_type"], "Ed25519")
        self.assertNotEqual(run("--pubkey", self.dir / "missing.pub", signed).returncode, 0)


if __name__ == "__main__":
    unittest.main()
