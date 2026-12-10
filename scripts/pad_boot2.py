#!/usr/bin/env python3
"""Pad a raw RP2040 boot2 binary to 252 bytes and append the bootrom CRC32 checksum."""

import argparse
import binascii
import struct
import sys
from pathlib import Path


def bitrev(value: int, width: int) -> int:
    return int(f"{value:0{width}b}"[::-1], 2)


def rp2040_crc32(data: bytes, seed: int = 0xFFFFFFFF) -> int:
    # RP2040 bootrom computes bit-reversed-input/output CRC32 (poly 0x04c11db7, init 0xffffffff).
    reversed_bytes = bytes(bitrev(b, 8) for b in data)
    crc = (binascii.crc32(reversed_bytes, seed ^ 0xFFFFFFFF) ^ 0xFFFFFFFF) & 0xFFFFFFFF
    return bitrev(crc, 32)


def main() -> None:
    parser = argparse.ArgumentParser(description="Pad RP2040 boot2 binary to 256 bytes with CRC32.")
    parser.add_argument("input", type=Path, help="Raw boot2 binary (<= 252 bytes).")
    parser.add_argument("output", type=Path, help="Output assembly file containing .section .boot2.")
    args = parser.parse_args()

    raw = args.input.read_bytes()
    if len(raw) > 252:
        sys.exit(f"Error: boot2 binary is {len(raw)} bytes (max 252 bytes).")

    padded = raw + bytes(252 - len(raw))
    checksum = rp2040_crc32(padded)
    image = padded + struct.pack("<I", checksum)

    lines = [
        f"// Auto-generated padded + CRC32-checksummed RP2040 boot2 from {args.input.name}",
        "// CRC32 = 0x{:08x} ({} raw bytes + {} pad bytes + 4 checksum bytes = 256 bytes)".format(
            checksum, len(raw), 252 - len(raw)
        ),
        ".cpu cortex-m0plus",
        ".thumb",
        '.section .boot2, "ax"',
        "",
    ]
    for offset in range(0, len(image), 16):
        chunk = image[offset : offset + 16]
        lines.append(".byte " + ", ".join(f"0x{b:02x}" for b in chunk))

    args.output.write_text("\n".join(lines) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
