"""Shared code for the relocatable application image format (.rpimg): mkimage, rpimg-inspect and flash-uart.

An .rpimg holds one application linked for a nominal slot address plus the list of words that contain absolute flash
addresses, so the same file can be installed in either slot: the loader adds (slot base - link base) to every
listed word. The list comes from linking the program for two slots and comparing (see build_image).

File layout (little-endian):
    header, 160 bytes
        0   4   magic "RPIM"
        4   2   header version (1)
        6   1   hash id        (1 = SHA-256)
        7   1   signature id   (0 = none, 1 = Ed25519)
        8   4   key id         (0 when unsigned)
        12  4   image size
        16  4   link base      (flash address the image was linked for)
        20  4   relocation count
        24  4   application version
        28  4   build id
        32  4   flags         (0)
        36  28  reserved       (0)
        64  32  digest         SHA-256(header[0:64] || SHA-256(image) || SHA-256(relocation list))
        96  64  signature      over the digest (zeros when unsigned)
    image            image-size bytes, exactly what `objcopy -O binary` makes of the ELF
    relocation list  count x u32, ascending: byte offsets inside the image of the words to relocate

Pure standard library: no third-party packages.
"""

from __future__ import annotations

import hashlib
import struct
import sys
import zlib
from dataclasses import dataclass, field
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ed25519  # noqa: E402

MAGIC = b"RPIM"
HEADER_VERSION = 1
HEADER_SIZE = 160
SIGNED_PREFIX = 64  # header bytes covered by the digest
HASH_SHA256 = 1
SIG_NONE = 0
SIG_ED25519 = 1

XIP_BASE = 0x10000000
SRAM_BASE = 0x20000000
SRAM_END = 0x20042000

HEADER_FMT = "<4sHBBIIIIIII28x32s64s"
assert struct.calcsize(HEADER_FMT) == HEADER_SIZE

# ELF constants
PT_LOAD = 1


def key_id_of(public_key: bytes) -> int:
    """The key id stored in a signed image: the first four bytes of SHA-256(public key), little-endian."""
    return struct.unpack_from("<I", hashlib.sha256(public_key).digest())[0]


def read_key_file(path) -> bytes:
    """A key file is text: `#` comment lines and one line of 64 hex digits (a 32-byte seed or public key)."""
    words = []
    for line in Path(path).read_text(encoding="utf-8").splitlines():
        line = line.split("#", 1)[0].strip()
        if line:
            words.append(line)
    if len(words) != 1:
        raise ImageError(f"{path}: expected exactly one line of hex")
    try:
        key = bytes.fromhex(words[0])
    except ValueError as exc:
        raise ImageError(f"{path}: not hex ({exc})") from exc
    if len(key) != 32:
        raise ImageError(f"{path}: a key is 32 bytes (64 hex digits), this one is {len(key)}")
    return key


class ImageError(Exception):
    """A problem with an ELF or an .rpimg that the user should be told about."""


def crc32(data: bytes) -> int:
    return zlib.crc32(data) & 0xFFFFFFFF


# ---- relocation ---------------------------------------------------------------------------------------------------


def relocate(image: bytes, relocs: list[int], delta: int) -> bytes:
    """Returns `image` with `delta` added to every word at the offsets in `relocs` (32-bit wrap-around)."""
    out = bytearray(image)
    for offset in relocs:
        if offset % 4 or offset + 4 > len(out):
            raise ImageError(f"relocation offset 0x{offset:x} is not a word inside the image")
        (word,) = struct.unpack_from("<I", out, offset)
        struct.pack_into("<I", out, offset, (word + delta) & 0xFFFFFFFF)
    return bytes(out)


# ---- ELF ----------------------------------------------------------------------------------------------------------


@dataclass
class Image:
    link_base: int
    data: bytes
    relocs: list[int] = field(default_factory=list)


SHT_PROGBITS = 1
SHT_NOBITS = 8
SHF_ALLOC = 2


def elf_flat_image(elf: bytes) -> tuple[int, bytes]:
    """The flash image exactly as `objcopy -O binary` makes it: the allocated, initialised sections at their load
    addresses (a section's load address comes from the segment that holds it), gaps filled with zeros."""
    if len(elf) < 52 or elf[:4] != b"\x7fELF" or elf[4] != 1 or elf[5] != 1:
        raise ImageError("not a 32-bit little-endian ELF file")
    phoff, shoff = struct.unpack_from("<II", elf, 0x1C)
    phentsize, phnum = struct.unpack_from("<HH", elf, 0x2A)
    shentsize, shnum = struct.unpack_from("<HH", elf, 0x2E)
    segments = []  # (file offset, file size, load address)
    for i in range(phnum):
        typ, offset, _vaddr, paddr, filesz, _memsz, _flags, _align = struct.unpack_from(
            "<IIIIIIII", elf, phoff + i * phentsize
        )
        if typ == PT_LOAD and filesz:
            segments.append((offset, filesz, paddr))
    placed = []  # (load address, bytes)
    for i in range(shnum):
        _name, typ, flags, _addr, offset, size, *_ = struct.unpack_from("<IIIIIIIIII", elf, shoff + i * shentsize)
        if typ == SHT_NOBITS or not flags & SHF_ALLOC or not size:
            continue
        holder = next((seg for seg in segments if seg[0] <= offset and offset + size <= seg[0] + seg[1]), None)
        if holder is None:
            raise ImageError(f"section at file offset 0x{offset:x} is not inside a loadable segment")
        placed.append((holder[2] + offset - holder[0], elf[offset : offset + size]))
    if not placed:
        raise ImageError("the ELF has no initialised loadable sections")
    base = min(addr for addr, _ in placed)
    end = max(addr + len(data) for addr, data in placed)
    out = bytearray(end - base)
    for addr, data in placed:
        out[addr - base : addr - base + len(data)] = data
    return base, bytes(out)


def build_image(image_a: tuple[int, bytes], image_b: tuple[int, bytes]) -> Image:
    """Finds the words that move with the image by comparing the same program linked for two slots.

    Reading relocation records (--emit-relocs) is not enough: the linker also writes absolute addresses it makes up
    itself, for example the long-call veneers that RAM-resident code uses to reach flash, and those have no record. The
    two builds differ in exactly the address words, so those are the relocations, and anything that differs by anything
    other than the slot distance means the builds are not the same program and is an error.

    `image_a` / `image_b` are (link base, flat image) pairs; the result is relative to `image_a` (the lower base).
    """
    (base_a, data_a), (base_b, data_b) = image_a, image_b
    if base_a == base_b:
        raise ImageError("both builds are linked at the same address; link one for each slot")
    if len(data_a) != len(data_b):
        raise ImageError(f"the builds differ in size ({len(data_a)} B vs {len(data_b)} B): not the same program")
    if base_a % 4096 or base_b % 4096:
        raise ImageError("slot bases must be sector aligned")
    delta = (base_b - base_a) & 0xFFFFFFFF
    relocs = []
    for offset in range(0, len(data_a) - len(data_a) % 4, 4):
        word_a = data_a[offset : offset + 4]
        word_b = data_b[offset : offset + 4]
        if word_a == word_b:
            continue
        a_val = struct.unpack("<I", word_a)[0]
        b_val = struct.unpack("<I", word_b)[0]
        if (a_val + delta) & 0xFFFFFFFF != b_val:
            raise ImageError(
                f"word at image offset 0x{offset:x} is 0x{a_val:08x} / 0x{b_val:08x}: the builds differ by more than "
                f"the slot distance 0x{delta:x}"
            )
        relocs.append(offset)
    if data_a[len(data_a) - len(data_a) % 4 :] != data_b[len(data_b) - len(data_b) % 4 :]:
        raise ImageError("the tail of the image (past the last whole word) differs between the builds")
    if not relocs:
        raise ImageError("the two builds are identical: nothing moves with the slot, so they were not linked apart")
    return Image(base_a, data_a, relocs)


# ---- .rpimg -------------------------------------------------------------------------------------------------------


@dataclass
class Header:
    version: int = HEADER_VERSION
    hash_id: int = HASH_SHA256
    sig_id: int = SIG_NONE
    key_id: int = 0
    image_size: int = 0
    link_base: int = 0
    reloc_count: int = 0
    app_version: int = 0
    build_id: int = 0
    flags: int = 0
    digest: bytes = bytes(32)
    signature: bytes = bytes(64)

    def pack(self) -> bytes:
        return struct.pack(
            HEADER_FMT,
            MAGIC,
            self.version,
            self.hash_id,
            self.sig_id,
            self.key_id,
            self.image_size,
            self.link_base,
            self.reloc_count,
            self.app_version,
            self.build_id,
            self.flags,
            self.digest,
            self.signature,
        )


def compute_digest(header_prefix: bytes, image: bytes, relocs: list[int]) -> bytes:
    """SHA-256(header[0:64] || SHA-256(image) || SHA-256(relocation offsets as u32)). The image and the offsets are
    hashed separately so a device can check them as they arrive, one flash page at a time, with the relocation offsets
    of each page interleaved with its data."""
    return hashlib.sha256(
        header_prefix[:SIGNED_PREFIX]
        + hashlib.sha256(image).digest()
        + hashlib.sha256(b"".join(struct.pack("<I", r) for r in relocs)).digest()
    ).digest()


def pack_rpimg(img: Image, app_version: int = 0, build_id: int = 0, sign=None, key_id: int = 0) -> bytes:
    """Builds the file. `sign(digest) -> 64 bytes` signs it (and sets the signature id); without it the file is
    unsigned (the digest is still filled in)."""
    header = Header(
        sig_id=SIG_ED25519 if sign else SIG_NONE,
        key_id=key_id if sign else 0,
        image_size=len(img.data),
        link_base=img.link_base,
        reloc_count=len(img.relocs),
        app_version=app_version,
        build_id=build_id,
    )
    header.digest = compute_digest(header.pack(), img.data, img.relocs)
    if sign:
        header.signature = sign(header.digest)
    return header.pack() + img.data + b"".join(struct.pack("<I", r) for r in img.relocs)


@dataclass
class Parsed:
    header: Header
    image: bytes
    relocs: list[int]
    raw_header: bytes = b""  # the 160 bytes as they were in the file (the digest covers them, not a re-pack)


def parse_rpimg(blob: bytes) -> Parsed:
    if len(blob) < HEADER_SIZE:
        raise ImageError("file is shorter than the 160-byte header")
    fields = struct.unpack_from(HEADER_FMT, blob, 0)
    magic, version, hash_id, sig_id, key_id, size, base, count, app_version, build_id, flags, digest, sig = fields
    if magic != MAGIC:
        raise ImageError(f"bad magic {magic!r} (not an .rpimg)")
    expected = HEADER_SIZE + size + 4 * count
    if len(blob) != expected:
        raise ImageError(f"file is {len(blob)} bytes but the header describes {expected} (truncated or padded)")
    header = Header(version, hash_id, sig_id, key_id, size, base, count, app_version, build_id, flags, digest, sig)
    image = blob[HEADER_SIZE : HEADER_SIZE + size]
    relocs = list(struct.unpack_from(f"<{count}I", blob, HEADER_SIZE + size))
    return Parsed(header, image, relocs, blob[:HEADER_SIZE])


def check_image(parsed: Parsed, public_key: bytes | None = None) -> list[str]:
    """Problems of a parsed file (empty list: fine). With `public_key`, an unsigned file or a signature that does not
    verify under it is a problem too."""
    h, problems = parsed.header, []
    if h.version != HEADER_VERSION:
        problems.append(f"unknown header version {h.version}")
    if h.hash_id != HASH_SHA256:
        problems.append(f"unknown hash id {h.hash_id}")
    if h.sig_id not in (SIG_NONE, SIG_ED25519):
        problems.append(f"unknown signature id {h.sig_id}")
    if h.flags or parsed.raw_header[36:64] != bytes(28):
        problems.append("reserved header fields are not zero")
    if compute_digest(parsed.raw_header, parsed.image, parsed.relocs) != h.digest:
        problems.append("digest does not match the header, image and relocation list")
    if h.link_base < XIP_BASE or h.link_base % 4096:
        problems.append(f"link base 0x{h.link_base:08x} is not a sector-aligned flash address")
    if len(parsed.image) < 8:
        problems.append("image is too small to hold a vector table")
    else:
        sp, reset = struct.unpack_from("<II", parsed.image, 0)
        if not SRAM_BASE <= sp <= SRAM_END or sp % 8:
            problems.append(f"initial stack pointer 0x{sp:08x} is not an aligned SRAM address")
        if not reset & 1:
            problems.append(f"reset vector 0x{reset:08x} has no Thumb bit")
        if not h.link_base <= (reset & ~1) < h.link_base + len(parsed.image):
            problems.append(f"reset vector 0x{reset:08x} is outside the image")
    if public_key is not None:
        if h.sig_id != SIG_ED25519:
            problems.append("the file is not signed")
        elif h.key_id != key_id_of(public_key):
            problems.append(f"signed with key id 0x{h.key_id:08x}, not the given key (0x{key_id_of(public_key):08x})")
        elif not ed25519.verify(public_key, h.digest, h.signature):
            problems.append("the signature does not verify")
    previous = -1
    for r in parsed.relocs:
        if r % 4 or r + 4 > len(parsed.image):
            problems.append(f"relocation offset 0x{r:x} is not a word inside the image")
            break
        if r <= previous:
            problems.append("relocation offsets are not strictly ascending")
            break
        previous = r
        (word,) = struct.unpack_from("<I", parsed.image, r)
        if not h.link_base <= (word & ~1) <= h.link_base + len(parsed.image):
            problems.append(f"relocated word at 0x{r:x} (0x{word:08x}) does not point into the image")
            break
    return problems
