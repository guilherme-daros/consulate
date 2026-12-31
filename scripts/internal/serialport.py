"""A raw 8N1 serial port with only the standard library (termios), for the host tools that talk to the board."""

import os
import select
import termios
import time

BAUD_MAP = {
    9600: termios.B9600,
    19200: termios.B19200,
    38400: termios.B38400,
    57600: termios.B57600,
    115200: termios.B115200,
    230400: termios.B230400,
    460800: termios.B460800,
    921600: termios.B921600,
}



class PosixSerial:
    """Minimal raw 8N1 POSIX serial port wrapper using only Python stdlib termios."""

    NO_REPLY_HINT = "it may have reset or the cable come loose: reconnect and try again"

    def __init__(self, device: str, baud: int) -> None:
        if baud not in BAUD_MAP:
            raise ValueError(f"Unsupported baud rate {baud}. Supported: {sorted(BAUD_MAP)}")
        self.fd = os.open(device, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        attrs = termios.tcgetattr(self.fd)
        # Raw 8N1, no flow control, no echo, no CR/LF translation.
        attrs[0] = 0
        attrs[1] = 0
        attrs[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
        attrs[3] = 0
        attrs[4] = BAUD_MAP[baud]
        attrs[5] = BAUD_MAP[baud]
        attrs[6][termios.VMIN] = 0
        attrs[6][termios.VTIME] = 0
        termios.tcsetattr(self.fd, termios.TCSANOW, attrs)
        termios.tcflush(self.fd, termios.TCIOFLUSH)

    def close(self) -> None:
        if self.fd >= 0:
            os.close(self.fd)
            self.fd = -1

    def __enter__(self) -> "PosixSerial":
        return self

    def __exit__(self, *_: object) -> None:
        self.close()

    def write_all(self, data: bytes) -> None:
        view = memoryview(data)
        sent = 0
        while sent < len(data):
            _, writable, _ = select.select([], [self.fd], [], 2.0)
            if not writable:
                raise TimeoutError("Timed out writing to serial port")
            n = os.write(self.fd, view[sent:])
            sent += n
        termios.tcdrain(self.fd)

    def read_exact(self, count: int, timeout: float) -> bytes:
        buf = bytearray()
        deadline = time.monotonic() + timeout
        while len(buf) < count:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise TimeoutError(f"Timed out waiting for {count} bytes (got {len(buf)})")
            readable, _, _ = select.select([self.fd], [], [], remaining)
            if not readable:
                continue
            chunk = os.read(self.fd, count - len(buf))
            if not chunk:
                continue
            buf.extend(chunk)
        return bytes(buf)

    def flush_input(self) -> None:
        termios.tcflush(self.fd, termios.TCIFLUSH)
