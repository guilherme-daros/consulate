#!/usr/bin/env python3
"""Convert an ARM ELF32 firmware image to a Raspberry Pi RP2040 UF2 file (zero dependencies)."""

import argparse
import struct
import sys
from pathlib import Path

UF2_MAGIC_START0 = 0x0A324655
UF2_MAGIC_START1 = 0x9E5D5157
UF2_MAGIC_END = 0x0AB16F30
UF2_FLAG_FAMILY_ID_PRESENT = 0x00002000
RP2040_FAMILY_ID = 0xE48BFF56

PT_LOAD = 1
PAGE_SIZE = 256


def parse_elf32_load_pages(elf_bytes: bytes) -> dict[int, bytearray]:
    if len(elf_bytes) < 52 or elf_bytes[:4] != b"\x7fELF":
        sys.exit("Error: Input is not a valid ELF file.")
    ei_class, ei_data = elf_bytes[4], elf_bytes[5]
    if ei_class != 1 or ei_data != 1:
        sys.exit("Error: Expected 32-bit little-endian ELF.")

    # ELF32 header: e_phoff (offset 28), e_phentsize (offset 42), e_phnum (offset 44)
    e_phoff = struct.unpack_from("<I", elf_bytes, 28)[0]
    e_phentsize, e_phnum = struct.unpack_from("<HH", elf_bytes, 42)

    pages: dict[int, bytearray] = {}
    for i in range(e_phnum):
        off = e_phoff + i * e_phentsize
        p_type, p_offset, _p_vaddr, p_paddr, p_filesz, _p_memsz, _p_flags, _p_align = struct.unpack_from(
            "<IIIIIIII", elf_bytes, off
        )
        if p_type != PT_LOAD or p_filesz == 0:
            continue

        segment = elf_bytes[p_offset : p_offset + p_filesz]
        cursor = 0
        while cursor < len(segment):
            addr = p_paddr + cursor
            page_base = addr & ~(PAGE_SIZE - 1)
            page_offset = addr - page_base
            chunk_len = min(PAGE_SIZE - page_offset, len(segment) - cursor)

            if page_base not in pages:
                pages[page_base] = bytearray(PAGE_SIZE)
            pages[page_base][page_offset : page_offset + chunk_len] = segment[cursor : cursor + chunk_len]
            cursor += chunk_len

    if not pages:
        sys.exit("Error: No PT_LOAD segments with file data found in ELF.")
    return pages


def build_uf2(pages: dict[int, bytearray], family_id: int) -> bytes:
    sorted_addrs = sorted(pages.keys())
    num_blocks = len(sorted_addrs)
    out = bytearray(num_blocks * 512)

    for block_no, addr in enumerate(sorted_addrs):
        header = struct.pack(
            "<IIIIIIII",
            UF2_MAGIC_START0,
            UF2_MAGIC_START1,
            UF2_FLAG_FAMILY_ID_PRESENT,
            addr,
            PAGE_SIZE,
            block_no,
            num_blocks,
            family_id,
        )
        base = block_no * 512
        out[base : base + 32] = header
        out[base + 32 : base + 32 + PAGE_SIZE] = pages[addr]
        # Remaining 220 bytes of data field stay 0x00.
        struct.pack_into("<I", out, base + 508, UF2_MAGIC_END)

    return bytes(out)


def main() -> None:
    parser = argparse.ArgumentParser(description="Convert an RP2040 ELF32 image to UF2.")
    parser.add_argument("input", type=Path, help="Input .elf file.")
    parser.add_argument("output", type=Path, help="Output .uf2 file.")
    parser.add_argument(
        "--family",
        type=lambda s: int(s, 0),
        default=RP2040_FAMILY_ID,
        help="UF2 family ID (default: 0xE48BFF56 for RP2040).",
    )
    args = parser.parse_args()

    pages = parse_elf32_load_pages(args.input.read_bytes())
    uf2 = build_uf2(pages, args.family)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(uf2)


if __name__ == "__main__":
    main()
