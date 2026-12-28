"""Writes the same register accesses twice, for scripts/compile-bench: once through the typed registers, once through
literal addresses, shifts and masks with no include and no type of its own.

Both come from the register headers in libs/rp2040/include/rp2040/regs, in the same order, so they always match them.
"""

import re
import shutil
from dataclasses import dataclass, field
from pathlib import Path

from ui import ToolError

ALIAS = {"toggle": 0x1000, "set": 0x2000, "clear": 0x3000}
MAX_READS = 4  # fields read back per register
HINT = "scripts/internal/regbench.py reads what scripts/internal/svd2mmio writes; did its output change?"

STRUCT = re.compile(r"^\s*struct (\w+)(?: : ([^{]*?))? \{(\};)?$")
FIELD = re.compile(r"^\s*using (\w+) = mmio::(Field|FlagField|EnumField)<\w+, (\d+)(?:, (\d+))?(?:, ([\w:]+))?>;$")
MEMBER = re.compile(r"^\s*(\w+) (\w+)(?:\[(\d+)\])?;  // 0x([0-9a-f]+)$")
ACCESSOR = re.compile(
    r"(template <unsigned Index>\n)?inline (\w+)<rp2040::HwAtomicOps>& (\w+)\(\) noexcept \{(.*?)\n\}", re.S
)
BASE = re.compile(r"constexpr std::uintptr_t (k\w+Base) = (0x[0-9a-f]+)u;")
ENUM = re.compile(r"enum class (\w+) : [\w:]+ \{(.*?)\};", re.S)


@dataclass
class Field:
    name: str
    kind: str
    offset: int
    width: int
    enum: str | None

    @property
    def mask(self):
        return (1 << self.width) - 1


@dataclass
class Struct:
    name: str
    access: str | None = None  # None: a block of registers, not a register
    fields: list = field(default_factory=list)
    members: list = field(default_factory=list)  # (type, name, count, offset)
    nested: dict = field(default_factory=dict)

    @property
    def size(self):
        if self.access:
            return 4
        kind, _, count, offset = self.members[-1]
        return offset + self.nested[kind].size * (count or 1)


def parse_enums(text):
    enums = {}
    for name, body in ENUM.findall(text):
        enums[name] = [(n, int(v, 0)) for n, v in re.findall(r"(\w+) = (0x[0-9a-fA-F]+|0b[01]+|\d+)u?", body)]
    return enums


def parse_struct(text, name):
    """The peripheral's struct, from the first `struct <name>` line to its closing brace."""
    lines = text.splitlines()
    start = next(i for i, line in enumerate(lines) if re.match(rf"struct {name}\b", line))
    root = Struct(name)
    stack = [root]
    for line in lines[start + 1 :]:
        if m := STRUCT.match(line):
            access = re.search(r"mmio::access::(\w+)", m[2] or "")
            child = Struct(m[1], access and access[1])
            stack[-1].nested[m[1]] = child
            if not m[3]:
                stack.append(child)
        elif line.strip() == "};":
            stack.pop()
            if not stack:
                return root
        elif m := FIELD.match(line):
            stack[-1].fields.append(Field(m[1], m[2], int(m[3]), int(m[4] or 1), m[5]))
        elif m := MEMBER.match(line):
            stack[-1].members.append((m[1], m[2], int(m[3]) if m[3] else None, int(m[4], 16)))
        elif "mmio::" in line:
            raise ToolError(f"{name}.hpp: cannot parse: {line.strip()}", HINT)
    raise ToolError(f"{name}.hpp: no end of struct {name}", HINT)


def registers(block, path="", kinds=(), offset=0):
    """Every register instance: (member path, type path, register, byte offset)."""
    for kind, name, count, member_offset in block.members:
        child = block.nested[kind]
        for i in range(count or 1):
            where = f"{path}.{name}" + (f"[{i}]" if count else "")
            at = offset + member_offset + i * child.size
            if child.access:
                yield where, (*kinds, kind), child, at
            else:
                yield from registers(child, where, (*kinds, kind), at)


def disjoint(fields):
    seen, out = 0, []
    for f in fields:
        if not seen & (f.mask << f.offset):
            seen |= f.mask << f.offset
            out.append(f)
    return out


class Emitter:
    def __init__(self, enums):
        self.enums = enums
        self.typed, self.bare, self.accesses = [], [], 0

    def pick(self, f, seed):
        """A value for the field, as (number, typed argument)."""
        if f.kind == "EnumField":
            values = self.enums[f.enum.split("::")[-1]]
            name, number = values[seed % len(values)]
            scope = f.enum if "::" in f.enum else f"rp2040::regs::svd::{f.enum}"
            return number, f"value({scope}::{name})"
        if f.kind == "FlagField":
            return (0, "disable()") if seed % 3 == 2 else (1, "enable()")
        number = (0xA5C3_96E1 >> (seed % 7)) & f.mask
        return number, f"value({number:#x}u)"

    def add(self, typed, bare):
        self.typed.append(typed)
        self.bare.append(bare)
        self.accesses += 1

    def register(self, access_path, type_path, reg, addr, seed):
        def ptr(at):
            return f"*(volatile unsigned long*){at:#010x}"

        def names(fields):
            return ", ".join(f"{type_path}::{f.name}" for f in fields)

        def masks(fields):
            return " | ".join(f"{f.mask:#x}ul << {f.offset}" for f in fields)

        def assign(fields, salt):
            picked = [(f, *self.pick(f, seed + i + salt)) for i, f in enumerate(fields)]
            typed = ", ".join(f"{type_path}::{f.name}::{arg}" for f, _, arg in picked)
            return typed, " | ".join(f"{number:#x}ul << {f.offset}" for f, number, _ in picked)

        fields = disjoint(reg.fields)
        flags = [f for f in fields if f.width == 1]
        can_write = reg.access in ("RW", "WO", "Fifo")

        if can_write and fields:
            typed, bare = assign(fields, 0)
            self.add(f"{access_path}.write({typed});", f"{ptr(addr)} = {bare};")
        elif can_write:
            self.add(f"{access_path}.write_raw({seed + 1:#x}u);", f"{ptr(addr)} = {seed + 1:#x}ul;")

        if reg.access == "RW" and fields:
            some = fields[::2][:3]
            typed, bare = assign(some, 1)
            self.add(
                f"{access_path}.modify({typed});",
                f"{ptr(addr + ALIAS['toggle'])} = ({ptr(addr)} ^ ({bare})) & ({masks(some)});",
            )
            if flags:
                self.add(f"{access_path}.set<{names(flags[:3])}>();",
                         f"{ptr(addr + ALIAS['set'])} = {masks(flags[:3])};")
                self.add(f"{access_path}.toggle<{names(flags[-1:])}>();",
                         f"{ptr(addr + ALIAS['toggle'])} = {masks(flags[-1:])};")
            self.add(f"{access_path}.clear<{names(fields[-2:])}>();",
                     f"{ptr(addr + ALIAS['clear'])} = {masks(fields[-2:])};")
        elif reg.access == "RW":
            self.add(f"{access_path}.set_mask({seed + 1:#x}u);", f"{ptr(addr + ALIAS['set'])} = {seed + 1:#x}ul;")

        if reg.access in ("W1C", "RW1C"):
            if flags:
                self.add(f"{access_path}.clear_flags<{names(flags)}>();", f"{ptr(addr)} = {masks(flags)};")
            else:
                self.add(f"{access_path}.clear_flags_mask(0xfu);", f"{ptr(addr)} = 0xful;")

        if reg.access in ("RO", "RW", "Fifo", "RW1C"):
            for f in reg.fields[:MAX_READS]:
                read = f"{access_path}.read<{type_path}::{f.name}>()"
                if f.kind == "EnumField":
                    read = f"static_cast<std::uint32_t>({read})"
                bits = f"{ptr(addr)} >> {f.offset} & {f.mask:#x}ul"
                self.add(f"sink = {read};", f"sink = ({bits}) != 0;" if f.kind == "FlagField" else f"sink = {bits};")
            if not reg.fields:
                self.add(f"sink = {access_path}.read();", f"sink = {ptr(addr)};")


@dataclass
class Generated:
    registers: int = 0
    accesses: int = 0  # on each side
    functions: int = 0  # one for each instance of a peripheral


def generate(regs: Path, out: Path) -> Generated:
    """Fills out/consulate and out/bare with one file per peripheral and a Big.cpp that has them all. `regs` is the
    directory with the register headers."""
    shared_enums = {}
    for path in sorted((regs / "types").glob("*.hpp")):
        shared_enums |= parse_enums(path.read_text())
    for side in ("consulate", "bare"):
        shutil.rmtree(out / side, ignore_errors=True)
        (out / side).mkdir(parents=True)

    def write(name, header, typed, bare):
        note = "// Generated by scripts/internal/regbench.py; do not edit.\n"
        (out / "consulate" / f"{name}.cpp").write_text(
            f'{note}#include <cstdint>\n\n#include "rp2040/regs/svd/{header}"\n\n'
            "extern volatile std::uint32_t sink;\n\n"
            + "\n".join(typed)
        )
        (out / "bare" / f"{name}.cpp").write_text(f"{note}\nextern volatile unsigned long sink;\n\n" + "\n".join(bare))

    total = Generated()
    big_typed, big_bare = [], []
    for path in sorted((regs / "svd").glob("*.hpp")):
        if path.stem == "All":
            continue
        text = path.read_text()
        block = parse_struct(text, path.stem)
        bases = {name: int(value, 16) for name, value in BASE.findall(text)}
        enums = shared_enums | parse_enums(text)

        instances = []  # (function suffix, accessor call, base address)
        for template, _, accessor, body in ACCESSOR.findall(text):
            for i, base in enumerate(re.findall(r"k\w+Base", body)):
                call = f"{accessor}<{i}>()" if template else f"{accessor}()"
                instances.append((f"{accessor}{i}" if template else accessor, call, bases[base]))
        if not instances:
            raise ToolError(f"{path.name}: no accessor function found", HINT)

        typed, bare = [], []
        for suffix, call, base in instances:
            code = Emitter(enums)
            for seed, (where, kinds, reg, offset) in enumerate(registers(block)):
                code.register(f"regs{where}", "::".join(("Regs", *kinds)), reg, base + offset, seed)
                total.registers += 1
            total.accesses += code.accesses
            total.functions += 1
            opening = f"void exercise_{suffix}() noexcept {{"
            typed += [
                opening,
                f"  using Regs = rp2040::regs::svd::Hw{path.stem};",
                f"  auto& regs = rp2040::regs::svd::{call};",
                *(f"  {line}" for line in code.typed),
                "}\n",
            ]
            bare += [opening, *(f"  {line}" for line in code.bare), "}\n"]

        write(path.stem, path.name, typed, bare)
        big_typed += typed
        big_bare += bare
    write("Big", "All.hpp", big_typed, big_bare)
    return total
