#!/usr/bin/env python3
"""Generate consulate::mmio C++23 register map headers from a CMSIS-SVD file (e.g. RP2040.svd).

Features:
  - Emits standard-layout `template <typename AtomicOps = mmio::Rp2040AtomicOps>` register structs
    with exact gap padding, `sizeof`, and `offsetof` `static_assert` verification.
  - Infers `mmio::access::{RO, WO, RW, Fifo, W1C, RW1C}` from SVD field access,
    `modifiedWriteValues="oneToClear"`, `readAction="modify"`, and non-APB bus addresses
    (SIO 0xd0000000, PPB 0xe0000000, SSI 0x18000000, USB_DEVICE_DPRAM 0x50100000).
  - Emits typed `mmio::FlagField`, `mmio::Field`, and `mmio::EnumField` descriptors.
  - Groups `derivedFrom` peripheral instances (e.g. SPI0/SPI1, I2C0/I2C1, PIO0/PIO1, UART0/UART1)
    into a single header with `template <unsigned N>` accessors.
"""

import argparse
import re
import sys
import xml.etree.ElementTree as ET
from dataclasses import dataclass, field
from pathlib import Path

CPP_KEYWORDS = {
    "alignas", "alignof", "and", "asm", "auto", "bool", "break", "case", "catch", "char",
    "class", "compl", "concept", "const", "consteval", "constexpr", "constinit", "continue",
    "co_await", "co_return", "co_yield", "decltype", "default", "delete", "do", "double",
    "else", "enum", "explicit", "export", "extern", "false", "float", "for", "friend", "goto",
    "if", "inline", "int", "long", "mutable", "namespace", "new", "noexcept", "not", "nullptr",
    "operator", "or", "private", "protected", "public", "register", "requires", "return",
    "short", "signed", "sizeof", "static", "struct", "switch", "template", "this", "throw",
    "true", "try", "typedef", "typeid", "typename", "union", "unsigned", "using", "virtual",
    "void", "volatile", "while", "xor",
}

# Buses that do NOT support RP2040's +0x1000/+0x2000/+0x3000 APB atomic aliases.
NON_APB_BASES = {0x18000000, 0x50100000, 0xD0000000, 0xE0000000}

# Register name fragments that have FIFO/read-pop/write-push side effects (forbid RMW).
FIFO_NAME_PATTERNS = (
    "DR", "FIFO", "TXF", "RXF", "DATA_CMD", "SSPDR", "UARTDR", "SPINLOCK",
)


@dataclass
class SvdEnumVal:
    name: str
    value: int


@dataclass
class SvdField:
    name: str
    lsb: int
    width: int
    access: str
    w1c: bool
    read_modifies: bool
    enums: list[SvdEnumVal] = field(default_factory=list)


@dataclass
class SvdRegister:
    name: str
    offset: int
    size_bits: int
    access_policy: str
    fields: list[SvdField] = field(default_factory=list)


@dataclass
class SvdPeripheral:
    name: str
    base_address: int
    derived_from: str | None
    description: str
    registers: list[SvdRegister] = field(default_factory=list)


def to_pascal(raw: str) -> str:
    parts = [p for p in re.split(r"[^0-9A-Za-z]+", raw) if p]
    if not parts:
        return "Unnamed"
    out = "".join(p[0].upper() + p[1:].lower() for p in parts)
    if out[0].isdigit():
        out = "V" + out
    if out.lower() in CPP_KEYWORDS:
        out += "_"
    return out


def to_snake(raw: str) -> str:
    s = re.sub(r"[^0-9A-Za-z]+", "_", raw).strip("_").lower()
    if not s:
        s = "reg"
    if s[0].isdigit():
        s = "r_" + s
    if s in CPP_KEYWORDS:
        s += "_"
    return s


def sanitize_enum_ident(raw: str) -> str:
    ident = to_pascal(raw)
    if ident[0].isdigit():
        ident = "Val" + ident
    return ident


def parse_bit_range(f_elem: ET.Element) -> tuple[int, int]:
    lsb_t = f_elem.findtext("bitOffset")
    width_t = f_elem.findtext("bitWidth")
    if lsb_t is not None and width_t is not None:
        return int(lsb_t, 0), int(width_t, 0)
    lsb_t = f_elem.findtext("lsb")
    msb_t = f_elem.findtext("msb")
    if lsb_t is not None and msb_t is not None:
        lsb = int(lsb_t, 0)
        msb = int(msb_t, 0)
        return lsb, msb - lsb + 1
    br = f_elem.findtext("bitRange")
    if br is not None:
        m = re.match(r"\[(\d+):(\d+)\]", br.strip())
        if m:
            msb, lsb = int(m.group(1)), int(m.group(2))
            return lsb, msb - lsb + 1
    return 0, 32


def infer_access_policy(reg_name: str, base_addr: int, fields: list[SvdField], reg_access: str | None) -> str:
    non_apb = (base_addr & 0xFFFF0000) in NON_APB_BASES or base_addr in NON_APB_BASES
    if not fields:
        if reg_access == "read-only":
            return "RO"
        if reg_access == "write-only":
            return "WO"
        return "Fifo" if non_apb else "RW"

    accesses = {f.access for f in fields}
    can_read = any(a in ("read-only", "read-write") for a in accesses)
    can_write = any(a in ("write-only", "read-write") for a in accesses)
    writable_fields = [f for f in fields if f.access in ("write-only", "read-write")]
    all_w1c = bool(writable_fields) and all(f.w1c for f in writable_fields)
    any_read_modifies = any(f.read_modifies for f in fields)

    upper = reg_name.upper()
    is_fifo_name = any(upper == pat or upper.endswith("_" + pat) or upper.startswith(pat) for pat in FIFO_NAME_PATTERNS)

    if not can_write:
        return "RO"
    if not can_read:
        if all_w1c and not non_apb:
            return "W1C"
        return "WO"
    # Both readable and writable:
    if non_apb:
        return "Fifo"
    if all_w1c:
        return "RW1C"
    if any_read_modifies or is_fifo_name:
        return "Fifo"
    return "RW"


def parse_svd(svd_path: Path) -> list[SvdPeripheral]:
    root = ET.parse(svd_path).getroot()
    out: list[SvdPeripheral] = []
    for p_elem in root.findall("./peripherals/peripheral"):
        name = (p_elem.findtext("name") or "").strip()
        if not name or name.upper() == "VIRTUAL":
            continue
        base_addr = int(p_elem.findtext("baseAddress") or "0", 0)
        derived_from = p_elem.attrib.get("derivedFrom")
        desc = " ".join((p_elem.findtext("description") or "").split())

        regs: list[SvdRegister] = []
        for r_elem in p_elem.findall("./registers/register"):
            r_name = (r_elem.findtext("name") or "").strip()
            offset = int(r_elem.findtext("addressOffset") or "0", 0)
            size_bits = int(r_elem.findtext("size") or "32", 0)
            r_access = r_elem.findtext("access")

            fields: list[SvdField] = []
            seen_field_names: set[str] = set()
            for f_elem in r_elem.findall("./fields/field"):
                f_name = (f_elem.findtext("name") or "").strip()
                if not f_name or f_name in seen_field_names:
                    continue
                seen_field_names.add(f_name)
                lsb, width = parse_bit_range(f_elem)
                if width <= 0 or lsb + width > 32:
                    continue
                f_access = f_elem.findtext("access") or r_access or "read-write"
                w1c = (f_elem.findtext("modifiedWriteValues") == "oneToClear")
                read_mod = (f_elem.findtext("readAction") == "modify")

                enums: list[SvdEnumVal] = []
                seen_enum_names: set[str] = set()
                for ev in f_elem.findall("./enumeratedValues/enumeratedValue"):
                    ev_name = (ev.findtext("name") or "").strip()
                    ev_val_t = ev.findtext("value")
                    if not ev_name or ev_val_t is None or "x" in ev_val_t.lower().replace("0x", ""):
                        continue
                    ident = sanitize_enum_ident(ev_name)
                    if ident in seen_enum_names:
                        continue
                    seen_enum_names.add(ident)
                    try:
                        val = int(ev_val_t, 0)
                    except ValueError:
                        continue
                    enums.append(SvdEnumVal(name=ident, value=val))

                fields.append(
                    SvdField(
                        name=f_name,
                        lsb=lsb,
                        width=width,
                        access=f_access,
                        w1c=w1c,
                        read_modifies=read_mod,
                        enums=enums,
                    )
                )

            fields.sort(key=lambda f: f.lsb)
            policy = infer_access_policy(r_name, base_addr, fields, r_access)
            regs.append(SvdRegister(name=r_name, offset=offset, size_bits=size_bits, access_policy=policy, fields=fields))

        regs.sort(key=lambda r: r.offset)
        out.append(SvdPeripheral(name=name, base_address=base_addr, derived_from=derived_from, description=desc, registers=regs))
    return out


def group_peripherals(periphs: list[SvdPeripheral]) -> list[tuple[str, SvdPeripheral, list[SvdPeripheral]]]:
    """Group base peripherals with their derivedFrom siblings (e.g. SPI0 + SPI1 -> Spi)."""
    by_name = {p.name: p for p in periphs}
    children: dict[str, list[SvdPeripheral]] = {p.name: [] for p in periphs}
    for p in periphs:
        if p.derived_from and p.derived_from in children:
            children[p.derived_from].append(p)

    groups: list[tuple[str, SvdPeripheral, list[SvdPeripheral]]] = []
    for p in periphs:
        if p.derived_from:
            continue
        instances = [p] + children[p.name]
        if len(instances) > 1 and p.name[-1].isdigit():
            group_stem = p.name[:-1]
        else:
            group_stem = p.name
        groups.append((to_pascal(group_stem), p, instances))
    return groups


def emit_header(struct_name: str, base_periph: SvdPeripheral, instances: list[SvdPeripheral]) -> str:
    guard = f"CONSULATE_RP2040_REGS_SVD_{struct_name.upper()}_HPP"
    lines: list[str] = [
        f"#ifndef {guard}",
        f"#define {guard}",
        "",
        "#include <cstddef>",
        "#include <cstdint>",
        "#include <type_traits>",
        "",
        '#include "mmio/Access.hpp"',
        '#include "mmio/AtomicOps.hpp"',
        '#include "mmio/Field.hpp"',
        '#include "mmio/Register.hpp"',
        '#include "rp2040/AddressMap.hpp"',
        "",
        f"// Auto-generated from RP2040.svd by scripts/svd2mmio.py — DO NOT EDIT BY HAND.",
        f"// Peripheral: {base_periph.name}" + (f" ({base_periph.description})" if base_periph.description else ""),
        "",
        "namespace rp2040::regs::svd {",
        "",
    ]

    # Collect enum declarations outside the template struct so they don't depend on AtomicOps.
    enum_decls: list[str] = []
    reg_type_names: dict[int, str] = {}
    reg_member_names: dict[int, str] = {}
    used_type_names: set[str] = set()
    used_member_names: set[str] = set()

    for reg in base_periph.registers:
        tname = to_pascal(reg.name)
        if tname == struct_name:
            tname += "Reg"
        while tname in used_type_names:
            tname += "_"
        used_type_names.add(tname)
        reg_type_names[reg.offset] = tname

        mname = to_snake(reg.name)
        while mname in used_member_names:
            mname += "_"
        used_member_names.add(mname)
        reg_member_names[reg.offset] = mname

        for f in reg.fields:
            if f.enums and f.width > 1:
                enum_name = f"{struct_name}{tname}{to_pascal(f.name)}"
                enum_decls.append(f"enum class {enum_name} : std::uint32_t {{")
                for ev in f.enums:
                    enum_decls.append(f"  {ev.name} = 0x{ev.value:x}u,")
                enum_decls.append("};")
                enum_decls.append("")

    lines.extend(enum_decls)

    lines.append("template <typename AtomicOps = mmio::Rp2040AtomicOps>")
    lines.append(f"struct {struct_name} {{")

    # Emit register nested types
    for reg in base_periph.registers:
        tname = reg_type_names[reg.offset]
        if not reg.fields:
            lines.append(f"  struct {tname} : mmio::Register<{tname}, mmio::access::{reg.access_policy}, AtomicOps> {{}};")
            continue

        lines.append(f"  struct {tname} : mmio::Register<{tname}, mmio::access::{reg.access_policy}, AtomicOps> {{")
        used_fnames: set[str] = set()
        for f in reg.fields:
            fname = to_pascal(f.name)
            if fname == tname:
                fname += "Field"
            while fname in used_fnames:
                fname += "_"
            used_fnames.add(fname)

            if f.width == 1:
                lines.append(f"    using {fname} = mmio::FlagField<{tname}, {f.lsb}>;")
            elif f.enums:
                enum_name = f"{struct_name}{tname}{to_pascal(f.name)}"
                lines.append(f"    using {fname} = mmio::EnumField<{tname}, {f.lsb}, {f.width}, {enum_name}>;")
            else:
                lines.append(f"    using {fname} = mmio::Field<{tname}, {f.lsb}, {f.width}>;")
        lines.append("  };")
    lines.append("")

    # Emit layout fields with exact padding
    cursor = 0
    pad_idx = 0
    for reg in base_periph.registers:
        if reg.offset < cursor:
            raise ValueError(f"Overlapping register {reg.name} at 0x{reg.offset:x} in {base_periph.name}")
        gap = reg.offset - cursor
        if gap > 0:
            if gap % 4 != 0:
                raise ValueError(f"Unaligned gap {gap} before {reg.name} in {base_periph.name}")
            words = gap // 4
            if words == 1:
                lines.append(f"  std::uint32_t _pad{pad_idx};")
            else:
                lines.append(f"  std::uint32_t _pad{pad_idx}[{words}];")
            pad_idx += 1
        tname = reg_type_names[reg.offset]
        mname = reg_member_names[reg.offset]
        lines.append(f"  {tname} {mname};  // 0x{reg.offset:04x}")
        cursor = reg.offset + 4

    total_size = cursor
    lines.append("};")
    lines.append("")

    # Emit MMIO base addresses & accessors
    if len(instances) == 1:
        inst = instances[0]
        fn_name = to_snake(struct_name)
        lines.append(f"inline constexpr std::uintptr_t k{struct_name}Base = 0x{inst.base_address:08x}u;")
        lines.append(f"inline {struct_name}<mmio::Rp2040AtomicOps>& {fn_name}() noexcept {{")
        lines.append(f"  return addr::mmio_at<{struct_name}<mmio::Rp2040AtomicOps>, k{struct_name}Base>();")
        lines.append("}")
    else:
        for idx, inst in enumerate(instances):
            lines.append(f"inline constexpr std::uintptr_t k{struct_name}{idx}Base = 0x{inst.base_address:08x}u;")
        fn_name = to_snake(struct_name)
        lines.append("")
        lines.append("template <unsigned Index>")
        lines.append(f"inline {struct_name}<mmio::Rp2040AtomicOps>& {fn_name}() noexcept {{")
        lines.append(f"  static_assert(Index < {len(instances)}u, \"Invalid {struct_name} instance index\");")
        for idx in range(len(instances)):
            prefix = "if constexpr" if idx == 0 else "} else if constexpr"
            lines.append(f"  {prefix} (Index == {idx}u) {{")
            lines.append(f"    return addr::mmio_at<{struct_name}<mmio::Rp2040AtomicOps>, k{struct_name}{idx}Base>();")
        lines.append("  }")
        lines.append("}")

    lines.append("")
    lines.append(f"using Hw{struct_name} = {struct_name}<mmio::Rp2040AtomicOps>;")
    lines.append(f"static_assert(std::is_standard_layout_v<Hw{struct_name}>);")
    lines.append(f"static_assert(sizeof(Hw{struct_name}) == 0x{total_size:04x});")
    for reg in base_periph.registers:
        mname = reg_member_names[reg.offset]
        lines.append(f"static_assert(offsetof(Hw{struct_name}, {mname}) == 0x{reg.offset:04x});")

    lines.append("")
    lines.append("}  // namespace rp2040::regs::svd")
    lines.append("")
    lines.append("#endif")
    lines.append("")
    return "\n".join(lines)


def main() -> None:
    parser = argparse.ArgumentParser(description="Generate consulate::mmio C++23 register maps from CMSIS-SVD.")
    parser.add_argument("svd", type=Path, help="Path to CMSIS-SVD file (e.g. RP2040.svd).")
    parser.add_argument("-o", "--output-dir", type=Path, required=True, help="Output directory for generated headers.")
    parser.add_argument(
        "-p",
        "--peripherals",
        nargs="*",
        default=None,
        help="Optional list of peripheral group names to generate (default: all).",
    )
    args = parser.parse_args()

    periphs = parse_svd(args.svd)
    groups = group_peripherals(periphs)

    selected_filter = {s.lower() for s in args.peripherals} if args.peripherals else None
    args.output_dir.mkdir(parents=True, exist_ok=True)

    generated: list[str] = []
    for struct_name, base_periph, instances in groups:
        if selected_filter and struct_name.lower() not in selected_filter and base_periph.name.lower() not in selected_filter:
            continue
        if not base_periph.registers:
            continue
        header_code = emit_header(struct_name, base_periph, instances)
        out_path = args.output_dir / f"{struct_name}.hpp"
        out_path.write_text(header_code, encoding="utf-8")
        generated.append(struct_name)

    # Emit umbrella header
    umbrella_lines = [
        "#ifndef CONSULATE_RP2040_REGS_SVD_ALL_HPP",
        "#define CONSULATE_RP2040_REGS_SVD_ALL_HPP",
        "",
        "// Auto-generated umbrella header including all RP2040 SVD register maps.",
        "",
    ] + [f'#include "rp2040/regs/svd/{name}.hpp"' for name in sorted(generated)] + [
        "",
        "#endif",
        "",
    ]
    (args.output_dir / "All.hpp").write_text("\n".join(umbrella_lines), encoding="utf-8")

    print(f"Generated {len(generated)} RP2040 SVD register headers in {args.output_dir}:")
    print("  " + ", ".join(sorted(generated)))


if __name__ == "__main__":
    main()
