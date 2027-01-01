"""A PIO assembler for the RP2040, standard library only.

Reads a subset of the .pio syntax of pico-sdk's pioasm (RP2040 only) and writes a C++23 header of constexpr instruction arrays and
rp2040::hal::PioProgram descriptions. Supported: .pio_version 0, .program, .define [public], .origin, .side_set N [opt] [pindirs],
.wrap_target, .wrap, .word, labels, every RP2040 instruction, `side` and `[delay]`. Code blocks for other outputs
(`% c-sdk { ... %}`) and comments are skipped.
What it accepts it encodes as pioasm does; some pioasm syntax is not supported (`<<`, an omitted `wait` polarity, `.fifo`,
`.clock_div` and the other PIO version 1 directives, among others).
"""

import re
from dataclasses import dataclass, field


class PioError(Exception):
    def __init__(self, line: int, message: str) -> None:
        super().__init__(message)
        self.line = line
        self.message = message


@dataclass
class Program:
    name: str
    line: int
    sideset_bits: int = 0
    sideset_optional: bool = False
    sideset_pindirs: bool = False
    origin: int = -1
    wrap_target: int = 0
    wrap: int = -1
    instructions: list = field(default_factory=list)
    public: dict = field(default_factory=dict)  # public defines and labels, in source order


@dataclass
class _Source:
    program: Program
    defines: dict
    labels: dict = field(default_factory=dict)
    lines: list = field(default_factory=list)  # (line number, text) of each instruction
    seen: set = field(default_factory=set)  # directives allowed once


_TOKEN = re.compile(r"\s*(::|!=|--|0x[0-9a-fA-F]+|0b[01]+|\d+|\.?[A-Za-z_]\w*|.)")


def _tokens(text: str) -> list:
    out = []
    pos = 0
    text = text.rstrip()
    while pos < len(text):
        match = _TOKEN.match(text, pos)
        out.append(match[1])
        pos = match.end()
    return out


def _reverse_bits(value: int) -> int:
    return int(f"{value & 0xFFFFFFFF:032b}"[::-1], 2)


class _Cursor:
    def __init__(self, tokens: list, line: int, symbols: dict) -> None:
        self.tokens = tokens
        self.line = line
        self.symbols = symbols
        self.pos = 0

    def peek(self) -> str:
        return self.tokens[self.pos].lower() if self.pos < len(self.tokens) else ""

    def done(self) -> bool:
        return self.pos >= len(self.tokens)

    def take(self) -> str:
        if self.done():
            raise PioError(self.line, "the line ends too early")
        self.pos += 1
        return self.tokens[self.pos - 1]

    def accept(self, *words: str) -> str:
        if self.peek() in words:
            return self.take().lower()
        return ""

    def expect(self, word: str) -> None:
        if not self.accept(word):
            raise PioError(self.line, f"expected '{word}', found '{self.peek() or 'end of line'}'")

    def comma(self) -> None:
        self.accept(",")

    def choose(self, table: dict, what: str) -> int:
        word = self.peek()
        if word not in table:
            raise PioError(self.line, f"'{word or 'end of line'}' is not a {what} (one of: {', '.join(table)})")
        self.take()
        return table[word]

    # Expressions: + - over * / over unary - and ::, with parentheses.
    def value(self) -> int:
        result = self._term()
        while self.peek() in ("+", "-"):
            sign = self.take()
            result = result + self._term() if sign == "+" else result - self._term()
        return result

    def _term(self) -> int:
        result = self._atom()
        while self.peek() in ("*", "/"):
            if self.take() == "*":
                result *= self._atom()
            else:
                divisor = self._atom()
                if divisor == 0:
                    raise PioError(self.line, "division by zero")
                result = int(result / divisor)
        return result

    def _atom(self) -> int:
        token = self.take()
        if token == "(":
            result = self.value()
            self.expect(")")
            return result
        if token == "-":
            return -self._atom()
        if token == "::":
            return _reverse_bits(self._atom())
        if token[0].isdigit():
            return int(token, 0) if token[:2].lower() in ("0x", "0b") else int(token, 10)
        if token in self.symbols:
            return self.symbols[token]
        raise PioError(self.line, f"unknown name '{token}'")

    def bounded(self, low: int, high: int, what: str) -> int:
        result = self.value()
        if not low <= result <= high:
            raise PioError(self.line, f"{what} {result} is out of range ({low}..{high})")
        return result


_WAIT_SOURCES = {"gpio": 0, "pin": 1, "irq": 2}
_IN_SOURCES = {"pins": 0, "x": 1, "y": 2, "null": 3, "isr": 6, "osr": 7}
_OUT_TARGETS = {"pins": 0, "x": 1, "y": 2, "null": 3, "pindirs": 4, "pc": 5, "isr": 6, "exec": 7}
_MOV_TARGETS = {"pins": 0, "x": 1, "y": 2, "exec": 4, "pc": 5, "isr": 6, "osr": 7}
_MOV_SOURCES = {"pins": 0, "x": 1, "y": 2, "null": 3, "status": 5, "isr": 6, "osr": 7}
_SET_TARGETS = {"pins": 0, "x": 1, "y": 2, "pindirs": 4}


def _jmp(cur: _Cursor) -> int:
    condition = 0
    if cur.accept("!"):
        condition = cur.choose({"x": 1, "y": 3, "osre": 7}, "condition")
        cur.comma()
    elif cur.peek() in ("x", "y") and cur.pos + 1 < len(cur.tokens) and cur.tokens[cur.pos + 1] in ("--", "!="):
        register = cur.take().lower()
        if cur.take() == "--":
            condition = 2 if register == "x" else 4
        else:
            if register != "x" or not cur.accept("y"):
                raise PioError(cur.line, "the only comparison is x != y")
            condition = 5
        cur.comma()
    elif cur.accept("pin"):
        condition = 6
        cur.comma()
    return (condition << 5) | cur.bounded(0, 31, "jump target")


def _irq_index(cur: _Cursor) -> int:
    index = cur.bounded(0, 7, "irq number")
    if cur.accept("rel"):
        index |= 0x10
    return index


def _wait(cur: _Cursor) -> int:
    polarity = cur.bounded(0, 1, "polarity")
    source = cur.choose(_WAIT_SOURCES, "wait source")
    cur.comma()
    index = _irq_index(cur) if source == 2 else cur.bounded(0, 31, "pin number")
    return 0x2000 | (polarity << 7) | (source << 5) | index


def _shift(cur: _Cursor, base: int, table: dict) -> int:
    register = cur.choose(table, "register")
    cur.comma()
    count = cur.bounded(1, 32, "bit count")
    return base | (register << 5) | (count & 0x1F)


def _fifo(cur: _Cursor, base: int, condition_word: str) -> int:
    condition = 0x40 if cur.accept(condition_word) else 0
    block = 0 if cur.accept("noblock") else 0x20
    cur.accept("block")
    return base | condition | block


def _mov(cur: _Cursor) -> int:
    target = cur.choose(_MOV_TARGETS, "mov destination")
    cur.comma()
    operation = 0
    if cur.accept("!", "~"):
        operation = 1
    elif cur.accept("::"):
        operation = 2
    source = cur.choose(_MOV_SOURCES, "mov source")
    return 0xA000 | (target << 5) | (operation << 3) | source


def _irq(cur: _Cursor) -> int:
    mode = cur.accept("set", "nowait", "wait", "clear")
    bits = {"wait": 0x20, "clear": 0x40}.get(mode, 0)
    index = cur.bounded(0, 7, "irq number")
    if cur.accept("rel"):
        index |= 0x10
    return 0xC000 | bits | index


def _set(cur: _Cursor) -> int:
    target = cur.choose(_SET_TARGETS, "set destination")
    cur.comma()
    return 0xE000 | (target << 5) | cur.bounded(0, 31, "set value")


_INSTRUCTIONS = {
    "jmp": _jmp,
    "wait": _wait,
    "in": lambda cur: _shift(cur, 0x4000, _IN_SOURCES),
    "out": lambda cur: _shift(cur, 0x6000, _OUT_TARGETS),
    "push": lambda cur: _fifo(cur, 0x8000, "iffull"),
    "pull": lambda cur: _fifo(cur, 0x8080, "ifempty"),
    "mov": _mov,
    "irq": _irq,
    "set": _set,
    "nop": lambda cur: 0xA042,  # mov y, y
}


def _encode(source: _Source, line: int, text: str, symbols: dict) -> int:
    program = source.program
    cur = _Cursor(_tokens(text), line, symbols)
    name = cur.take().lower()
    if name == ".word":
        value = cur.bounded(0, 0xFFFF, "instruction word")
        if not cur.done():
            raise PioError(line, f"unexpected '{cur.peek()}'")
        return value
    if name not in _INSTRUCTIONS:
        raise PioError(line, f"'{name}' is not an instruction")
    word = _INSTRUCTIONS[name](cur)
    if name == "jmp" and (word & 0x1F) >= len(source.lines):
        raise PioError(line, f"jump target {word & 0x1F} is past the end of the program")

    side = None
    delay = 0
    delay_bits = 5 - program.sideset_bits - (1 if program.sideset_optional else 0)
    while not cur.done():
        if cur.accept("side"):
            if program.sideset_bits == 0:
                raise PioError(line, "`side` needs a .side_set line in this program")
            side = cur.bounded(0, (1 << program.sideset_bits) - 1, "side-set value")
        elif cur.accept("["):
            delay = cur.bounded(0, (1 << delay_bits) - 1, "delay")
            cur.expect("]")
        else:
            raise PioError(line, f"unexpected '{cur.peek()}'")

    if program.sideset_bits and side is None and not program.sideset_optional:
        raise PioError(line, "every instruction needs `side` here (or declare .side_set N opt)")
    field_value = delay
    if side is not None:
        field_value |= side << delay_bits
        if program.sideset_optional:
            field_value |= 0x10
    return word | (field_value << 8)


def _strip_comments(text: str) -> list:
    """The source's lines without comments and code blocks, keeping the line numbering."""
    blank = lambda match: "\n" * match[0].count("\n")  # noqa: E731
    text = re.sub(r"/\*.*?\*/", blank, text, flags=re.S)
    text = re.sub(r"^\s*%.*?^\s*%\}", blank, text, flags=re.S | re.M)
    return [re.split(r";|//", line, maxsplit=1)[0].strip() for line in text.split("\n")]


def assemble(text: str) -> list:
    """Assembles a .pio source into its programs."""
    sources: list = []
    global_defines: dict = {}
    global_public: dict = {}
    current = None

    # First pass: directives and labels, so that jumps can look ahead.
    for number, line in enumerate(_strip_comments(text), 1):
        if not line:
            continue
        words = line.split()
        directive = words[0].lower()

        def cursor(rest: str):
            symbols = dict(global_defines)
            if current is not None:
                symbols.update(current.defines)
            return _Cursor(_tokens(rest), number, symbols)

        if directive == ".program":
            if len(words) != 2 or not words[1].isidentifier():
                raise PioError(number, ".program takes one name")
            if any(source.program.name == words[1] for source in sources):
                raise PioError(number, f"program '{words[1]}' is defined twice")
            current = _Source(Program(words[1], number), {})
            sources.append(current)
            continue
        if directive == ".define":
            public = len(words) > 1 and words[1].lower() == "public"
            parts = line.split(None, 3 if public else 2)[2 if public else 1 :]
            if len(parts) != 2:
                raise PioError(number, ".define takes a name and a value")
            cur = cursor(parts[1])
            value = cur.value()
            if not cur.done():
                raise PioError(number, f"unexpected '{cur.peek()}'")
            if parts[0] in (global_defines if current is None else current.defines):
                raise PioError(number, f"'{parts[0]}' is defined twice")
            if current is None:
                global_defines[parts[0]] = value
                if public:
                    global_public[parts[0]] = value
            else:
                current.defines[parts[0]] = value
                if public:
                    current.program.public[parts[0]] = value
            continue
        if directive == ".lang_opt":
            continue
        if directive == ".pio_version":
            if words[1:] != ["0"]:
                raise PioError(number, "only PIO version 0 (RP2040) is supported")
            continue
        if current is None:
            raise PioError(number, "this needs to come after a .program line")

        program = current.program
        if directive == ".side_set":
            if current.lines:
                raise PioError(number, ".side_set comes before the first instruction")
            cur = cursor(line[len(words[0]) :])
            program.sideset_bits = cur.bounded(1, 5, "side-set bit count")
            program.sideset_optional = bool(cur.accept("opt"))
            program.sideset_pindirs = bool(cur.accept("pindirs"))
            if program.sideset_bits + program.sideset_optional > 5:
                raise PioError(number, "side-set and its enable bit take at most 5 bits")
        elif directive == ".origin":
            if current.lines:
                raise PioError(number, ".origin comes before the first instruction")
            program.origin = cursor(line[len(words[0]) :]).bounded(0, 31, "origin")
        elif directive == ".wrap_target":
            if "wrap_target" in current.seen:
                raise PioError(number, ".wrap_target appears twice")
            current.seen.add("wrap_target")
            program.wrap_target = len(current.lines)
        elif directive == ".wrap":
            if "wrap" in current.seen:
                raise PioError(number, ".wrap appears twice")
            current.seen.add("wrap")
            if not current.lines:
                raise PioError(number, ".wrap needs an instruction before it")
            program.wrap = len(current.lines) - 1
        elif directive.startswith(".") and directive != ".word":
            raise PioError(number, f"unknown directive '{words[0]}'")
        else:
            label = re.match(r"(?:(public)\s+)?([A-Za-z_]\w*)\s*:(?!:)", line, re.I)
            if label:
                name = label[2]
                if name in current.labels:
                    raise PioError(number, f"label '{name}' is defined twice")
                current.labels[name] = len(current.lines)
                if label[1]:
                    program.public[name] = len(current.lines)
                line = line[label.end() :].strip()
            if line:
                current.lines.append((number, line))

    if not sources:
        raise PioError(1, "no .program in this file")

    for source in sources:
        program = source.program
        if not 1 <= len(source.lines) <= 32:
            raise PioError(program.line, f"program '{program.name}' has {len(source.lines)} instructions (1..32 fit)")
        if program.wrap < 0:
            program.wrap = len(source.lines) - 1
        if program.wrap_target > program.wrap:
            raise PioError(program.line, ".wrap_target must come before .wrap")
        symbols = {**global_defines, **source.defines, **source.labels}
        program.instructions = [_encode(source, number, line, symbols) for number, line in source.lines]
        program.public = {**global_public, **program.public}
    return [source.program for source in sources]


def _camel(name: str) -> str:
    return "".join(part[:1].upper() + part[1:] for part in name.split("_"))


def to_header(programs: list, source_name: str, guard: str) -> str:
    """The C++ header for `programs`."""
    out = [
        f"// Generated by scripts/pioasm from {source_name}; do not edit.",
        f"#ifndef {guard}",
        f"#define {guard}",
        "",
        "#include <array>",
        "#include <cstdint>",
        "",
        '#include "rp2040/hal/PioProgram.hpp"',
        "",
        "namespace pio_programs {",
    ]
    for program in programs:
        camel = _camel(program.name)
        words = [f"0x{word:04x}u," for word in program.instructions]
        out += ["", f"inline constexpr auto k{camel}Instructions = std::array<std::uint16_t, {len(words)}>{{"]
        out += ["    " + " ".join(words[i : i + 8]) for i in range(0, len(words), 8)]
        out += [
            "};",
            "",
            f"inline constexpr auto k{camel} = rp2040::hal::PioProgram{{",
            f"    .instructions = k{camel}Instructions,",
            f"    .wrap_target = {program.wrap_target}u,",
            f"    .wrap = {program.wrap}u,",
            f"    .sideset_bits = {program.sideset_bits}u,",
            f"    .sideset_optional = {str(program.sideset_optional).lower()},",
            f"    .sideset_pindirs = {str(program.sideset_pindirs).lower()},",
            f"    .origin = {program.origin},",
            "};",
        ]
        if program.public:
            out += ["", f"namespace {program.name} {{"]
            for name, value in program.public.items():
                out.append(f"inline constexpr auto k{_camel(name)} = std::int32_t{{{value}}};")
            out.append(f"}}  // namespace {program.name}")
    out += ["", "}  // namespace pio_programs", "", "#endif", ""]
    return "\n".join(out)
