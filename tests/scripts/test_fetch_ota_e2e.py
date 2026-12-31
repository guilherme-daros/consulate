"""The fetching of updates (boot::OtaFetcher with net::HttpGet, in tests/tools/ota_sim.cpp) from web servers."""

import functools
import http.server
import os
import subprocess
import sys
import tempfile
import threading
import unittest
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_flash_ota_e2e import BASE_A, BASE_B, PUBLIC, SIM, Simulated, program, rpimg, signed  # noqa: E402


class Ranges(http.server.SimpleHTTPRequestHandler):
    """A server that gives parts of files, and hangs up in the middle as often as `cuts` says."""

    cuts: list[int] = []
    asked: list[str] = []

    def do_GET(self):
        blob = (Path(self.directory) / self.path.lstrip("/")).read_bytes()
        first, last = map(int, self.headers["Range"].removeprefix("bytes=").split("-"))
        self.asked.append(f"{first}-{last}")
        part = blob[first : last + 1]
        self.send_response(206)
        self.send_header("Content-Range", f"bytes {first}-{first + len(part) - 1}/{len(blob)}")
        self.send_header("Content-Length", str(len(part)))
        self.end_headers()
        self.wfile.write(part[: self.cuts.pop(0)] if self.cuts else part)

    def log_message(self, *args):
        pass


class WholeFiles(http.server.SimpleHTTPRequestHandler):
    """`python3 -m http.server`, which knows nothing about parts."""

    def log_message(self, *args):
        pass


class Fetching:
    HANDLER: type

    def setUp(self):
        self.web = tempfile.TemporaryDirectory()
        self.addCleanup(self.web.cleanup)
        Ranges.cuts, Ranges.asked = [], []
        self.server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(self.HANDLER, directory=self.web.name))
        thread = threading.Thread(target=self.server.serve_forever)
        thread.start()
        self.addCleanup(self.server.server_close)
        self.addCleanup(thread.join)
        self.addCleanup(self.server.shutdown)
        self.image = rpimg.build_image((BASE_A, program(BASE_A, 40000)), (BASE_B, program(BASE_B, 40000)))
        self.crc_b = zlib.crc32(program(BASE_B, 40000)) & 0xFFFFFFFF

    def start(self, blob: bytes | None):
        if blob is not None:
            (Path(self.web.name) / "app.rpimg").write_bytes(blob)
        url = f"http://pc:{self.server.server_port}/app.rpimg"
        self.sim = subprocess.Popen(
            [str(SIM)], stdout=subprocess.PIPE, text=True, bufsize=1, env={**os.environ, "OTA_SIM_KEY": PUBLIC.hex(), "OTA_SIM_FETCH": url}
        )
        self.addCleanup(self.stop_sim)
        self.assertEqual(self.sim.stdout.readline().strip(), url)

    def event(self) -> str:
        return self.sim.stdout.readline().strip().removeprefix("EVENT ")

    def installed(self):
        self.assertEqual(self.table()["B"], ("trial", self.crc_b, 40000, True))

    def test_what_the_server_has_is_installed_as_a_trial(self):
        self.start(signed(self.image))
        self.assertEqual(self.event(), "installed")
        self.installed()

    def test_a_forged_image_is_refused(self):
        blob = bytearray(signed(self.image))
        blob[20000] ^= 1
        self.start(bytes(blob))
        self.assertEqual(self.event(), "refused wrong signature")
        self.assertEqual(self.table()["B"][0], "empty")


class FetchFromARangeServer(Fetching, Simulated):
    HANDLER = Ranges

    def test_goes_on_after_the_server_hung_up(self):
        Ranges.cuts = [50, 160, 100, 1000, 10000, 10000]  # a try each; two bring all that was asked for
        self.start(signed(self.image))
        for _ in range(4):
            self.assertEqual(self.event(), "retrying the connection ended too early")
        self.assertEqual(self.event(), "installed")
        self.installed()
        self.assertEqual(Ranges.asked[-3:], ["160-40159", "10160-40159", "20160-40159"])


class FetchFromAPlainServer(Fetching, Simulated):
    HANDLER = WholeFiles

    def test_a_server_without_the_file_is_asked_again_and_then_given_up(self):
        self.start(None)
        events = [self.event() for _ in range(8)]
        self.assertEqual(events, ["retrying the server does not give the file"] * 7 + ["gave-up the server does not give the file"])


if __name__ == "__main__":
    if not SIM.is_file():
        sys.exit("set OTA_SIM to the ota-sim executable")
    unittest.main()
