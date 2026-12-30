"""scripts/debug with a fake gdb and openocd: the program it picks and what it asks of both. No board is touched."""

import os
import stat
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

os.environ.pop("FORCE_COLOR", None)  # the scripts are run in a pipe: plain lines, whatever the machine sets
os.environ["NO_COLOR"] = "1"

ROOT = Path(__file__).resolve().parents[2]
DEBUG = ROOT / "scripts" / "debug"


class Debug(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.dir = Path(self.tmp.name)
        self.tool("gdb-multiarch", 'for a in "$@"; do echo "gdb: $a"; done')
        self.tool("openocd", "exit 0")
        for name in ("XApp.elf", "XAppB.elf"):
            (self.dir / name).write_bytes(b"")

    def tool(self, name, body):
        path = self.dir / name
        path.write_text(f"#!/bin/sh\n{body}\n")
        path.chmod(path.stat().st_mode | stat.S_IXUSR)

    def run_script(self, *args):
        env = {**os.environ, "PATH": str(self.dir) + os.pathsep + os.environ["PATH"]}
        return subprocess.run([sys.executable, str(DEBUG), *args], capture_output=True, text=True, env=env, timeout=60)

    def test_an_app_gets_both_slots_symbols_and_openocd_through_a_pipe(self):
        result = self.run_script(str(self.dir / "XApp.elf"), "--bt", "--", "-ex", "info registers")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn(f"add-symbol-file {self.dir / 'XAppB.elf'}", result.stdout)
        self.assertIn("target extended-remote | openocd", result.stdout)
        self.assertIn("gdb_port pipe", result.stdout)
        self.assertIn("gdb: --batch", result.stdout)
        self.assertNotIn("reset halt", result.stdout)
        self.assertLess(result.stdout.index("gdb: info registers"), result.stdout.index("gdb: detach"))
        self.assertIn("gdb-detach { resume }", result.stdout)

    def test_reset_halts_first_and_gdb_forgets_the_old_registers(self):
        out = self.run_script(str(self.dir / "XApp.elf"), "--reset").stdout
        self.assertLess(out.index("monitor reset halt"), out.index("maintenance flush register-cache"))

    def test_a_board_that_cannot_be_reached_is_explained_before_gdb_starts(self):
        self.tool("openocd", "echo 'Error: Failed to connect multidrop rp2040.dap0' >&2; exit 1")
        result = self.run_script(str(self.dir / "XApp.elf"))
        self.assertEqual(result.returncode, 1)
        self.assertIn("Failed to connect", result.stderr)
        self.assertIn("hint:", result.stderr)
        self.assertNotIn("gdb:", result.stdout)

    def test_an_unknown_program_says_to_build(self):
        result = self.run_script("NoSuchProgram")
        self.assertEqual(result.returncode, 1)
        self.assertIn("scripts/build", result.stderr)


if __name__ == "__main__":
    unittest.main()
