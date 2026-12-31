"""A TCP connection with the calls of serialport.PosixSerial, for the boards that take updates over the network."""

import select
import socket
import time

from ui import ToolError

DEFAULT_PORT = 4243  # demo/ota_wifi/OtaServer.hpp


def parse_address(text: str) -> tuple[str, int]:
    """`host` or `host:port`."""
    host, colon, port = text.partition(":")
    if not host or (colon and not (port.isascii() and port.isdigit() and 0 < int(port) < 65536)):
        raise ValueError(f"{text!r} is not an address like 192.168.0.57 or 192.168.0.57:{DEFAULT_PORT}")
    return host, int(port) if colon else DEFAULT_PORT


class ConnectionLost(ToolError):
    """The board, or the network, ended the connection."""


class NetPort:
    NO_REPLY_HINT = "it may have reset or left the network: look at its console and try again"

    def __init__(self, host: str, port: int, timeout: float) -> None:
        """Tries until `timeout` seconds have passed: a board that has just started is not on the network yet."""
        deadline = time.monotonic() + timeout
        while True:
            try:
                self.socket = socket.create_connection((host, port), timeout=max(0.5, min(5.0, deadline - time.monotonic())))
                break
            except OSError as exc:
                if time.monotonic() >= deadline:
                    raise ToolError(
                        f"cannot connect to {host}:{port}: {exc}",
                        "is it running WifiOtaApp, on the same network as this PC? its console says the address; "
                        "add --wait if it is still starting",
                    ) from None
            time.sleep(0.3)
        self.socket.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)

    def close(self) -> None:
        self.socket.close()

    def __enter__(self) -> "NetPort":
        return self

    def __exit__(self, *_: object) -> None:
        self.close()

    @staticmethod
    def lost(why: object) -> ConnectionLost:
        return ConnectionLost(f"the board ended the connection: {why}", "nothing was installed: check the board and try again")

    def write_all(self, data: bytes) -> None:
        self.socket.settimeout(10.0)
        try:
            self.socket.sendall(data)
        except TimeoutError:
            raise
        except OSError as exc:
            raise self.lost(exc) from None

    def read_exact(self, count: int, timeout: float) -> bytes:
        data = b""
        deadline = time.monotonic() + timeout
        while len(data) < count:
            self.socket.settimeout(max(0.001, deadline - time.monotonic()))
            try:
                piece = self.socket.recv(count - len(data))
            except TimeoutError:
                raise
            except OSError as exc:
                raise self.lost(exc) from None
            if not piece:
                raise self.lost("closed")
            data += piece
        return data

    def flush_input(self) -> None:
        while select.select([self.socket], [], [], 0)[0]:
            try:
                if not self.socket.recv(4096):
                    return  # the next read says so
            except OSError as exc:
                raise self.lost(exc) from None
