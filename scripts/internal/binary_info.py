"""Reads the binary info of an RP2040 image: its name, version, description and pins (rp2040/BinaryInfo.hpp).

`picotool info` reads the same data, but only from an image that starts at the beginning of flash, which an application
for a bootloader slot does not. The file may come from anywhere, so nothing in it is trusted: what cannot be read is
left out.
"""

import re
import struct

MARKER_START, MARKER_END = 0x7188EBF2, 0xE71AA390
FLASH_BASE, BOOT2_SIZE = 0x10000000, 0x100
MAX_ENTRIES, MAX_TEXT = 256, 512
TAG = 0x5052  # "RP"
ID_AND_INT, ID_AND_STRING, PINS_WITH_FUNC, PINS_WITH_NAME = 5, 6, 8, 9
STRINGS = {0x02031C86: "name", 0x11A9BC3A: "version", 0xB6A07C19: "description", 0x1856239A: "url"}
FEATURE, BINARY_END = 0xA1F4B453, 0x68F465DE


def pin_function(function: int, pin: int) -> str:
    """What a pin does when it is given to a block (RP2040 datasheet, 1.4.3)."""
    if function == 1:
        return f"SPI{pin >> 3 & 1} {('RX', 'CSn', 'SCK', 'TX')[pin % 4]}"
    if function == 2:
        return f"UART{pin + 4 >> 3 & 1} {('TX', 'RX', 'CTS', 'RTS')[pin % 4]}"
    if function == 3:
        return f"I2C{pin >> 1 & 1} {('SDA', 'SCL')[pin % 2]}"
    if function == 4:
        return f"PWM{pin >> 1 & 7} {'AB'[pin % 2]}"
    if function == 8 and 20 <= pin <= 25:
        return f"CLOCK {('GPIN0', 'GPOUT0', 'GPIN1', 'GPOUT1', 'GPOUT2', 'GPOUT3')[pin - 20]}"
    if function == 9:
        return f"USB {('OVCUR DET', 'VBUS DET', 'VBUS EN')[pin % 3]}"
    return {5: "SIO", 6: "PIO0", 7: "PIO1"}.get(function, f"function {function}")


def pin_list(encoding: int) -> list[int]:
    """Up to five pins; a shorter list ends where a pin is repeated."""
    pins: list[int] = []
    for shift in range(7, 32, 5):
        pin = encoding >> shift & 31
        if pins and pin == pins[-1]:
            break
        pins.append(pin)
    return pins


class _Image:
    def __init__(self, data: bytes, base: int):
        self.data, self.base = data, base

    def words(self, address: int, count: int) -> tuple[int, ...]:
        """Raises struct.error outside the image."""
        if address < self.base:
            raise struct.error("before the image")
        return struct.unpack_from(f"<{count}I", self.data, address - self.base)

    def text(self, address: int) -> str:
        offset = address - self.base
        if not 0 <= offset < len(self.data):
            raise struct.error("outside the image")
        text = self.data[offset : offset + MAX_TEXT].split(b"\0")[0].decode("ascii", "replace")
        return re.sub(r"[^ -~]", "?", text)


def _entry_addresses(image: _Image) -> list[int]:
    start = image.base + (BOOT2_SIZE if image.base == FLASH_BASE else 0)
    for address in range(start, start + 60 * 4, 4):
        try:
            marker, first, end, _, last = image.words(address, 5)
            if (marker, last) == (MARKER_START, MARKER_END) and 0 <= end - first <= 4 * MAX_ENTRIES:
                return list(image.words(first, (end - first) // 4))
        except struct.error:
            break
    return []


def read(data: bytes, base: int) -> dict:
    """`data` is the image as it is in flash from address `base` on. The result has the keys that were found: name,
    version, description, url, features (a list), binary_end and pins ({number: [what for, ...]})."""
    image, info, pins = _Image(data, base), {}, {}
    for address in _entry_addresses(image):
        try:
            head, value = image.words(address, 2)
            kind, tag = head & 0xFFFF, head >> 16
            if tag != TAG:
                continue
            if kind == ID_AND_STRING:
                text = image.text(*image.words(address + 8, 1))
                if value == FEATURE:
                    info.setdefault("features", []).append(text)
                elif value in STRINGS:
                    info[STRINGS[value]] = text
            elif kind == ID_AND_INT and value == BINARY_END:
                info["binary_end"] = image.words(address + 8, 1)[0]
            elif kind == PINS_WITH_FUNC and value & 7 == 2:
                for pin in pin_list(value):
                    pins.setdefault(pin, []).append(pin_function(value >> 3 & 15, pin))
            elif kind == PINS_WITH_NAME:
                names = image.text(*image.words(address + 8, 1)).split("|")
                for index, pin in enumerate(pin for pin in range(32) if value >> pin & 1):
                    name = names[min(index, len(names) - 1)]
                    if not name:
                        break  # picotool names no pin after an empty name either
                    pins.setdefault(pin, []).append(name)
        except struct.error:
            continue
    if pins:
        info["pins"] = dict(sorted(pins.items()))
    return info
