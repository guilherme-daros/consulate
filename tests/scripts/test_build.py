"""scripts/build with a fake cmake and ctest: a summary by default, the failing excerpt, and the raw stream."""

import importlib.util
import os
import stat
import subprocess
import sys
import tempfile
import unittest
from importlib.machinery import SourceFileLoader
from pathlib import Path
from unittest import mock

os.environ.pop("FORCE_COLOR", None)  # the scripts are run in a pipe: plain lines, whatever the machine sets
os.environ["NO_COLOR"] = "1"

BUILD = Path(__file__).resolve().parents[2] / "scripts" / "build"

sys.dont_write_bytecode = True
_loader = SourceFileLoader("consulate_build", str(BUILD))
build = importlib.util.module_from_spec(importlib.util.spec_from_loader("consulate_build", _loader))
_loader.exec_module(build)

FAKE_CMAKE = """#!/usr/bin/env python3
import os, sys
if "--build" in sys.argv:
    print("args:", *sys.argv[1:])
    print("level:", os.environ.get("CMAKE_BUILD_PARALLEL_LEVEL"))
    print("[1/3] Building CXX object a.o")
    print("[2/3] Building CXX object b.o")
    print("b.cpp:7:3: warning: unused variable 'x' [-Wunused-variable]")
    if os.environ.get("FAKE_FAIL") == "compile":
        print("FAILED: [code=1] c.o")
        print("/usr/bin/c++ " + "-I/some/long/include/path " * 12 + "-o c.o -c c.cpp")
        print("c.cpp:3:1: error: expected ';' at end of declaration")
        sys.exit(1)
    print("[3/3] Linking CXX executable app")
else:
    print("-- Configuring done")
    print("args:", *sys.argv[1:])
"""

FAKE_CTEST = """#!/usr/bin/env python3
import os, sys
print("Test project /somewhere")
print("args:", *sys.argv[1:])
if os.environ.get("FAKE_FAIL") == "test":
    print("[ RUN      ] Widget.Breaks")
    print("widget_test.cpp:42: Failure")
    print("Expected equality of these values: 3 and 4")
    print("[  FAILED  ] Widget.Breaks (0 ms)")
    print("The following tests FAILED:")
    print("\\t  3 - Widget.Breaks (Failed)")
    print("0% tests passed, 1 tests failed out of 12")
    sys.exit(8)
print("100% tests passed, 0 tests failed out of 12")
"""


class Build(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        tools = Path(self.tmp.name) / "bin"
        tools.mkdir()
        for name, body in (("cmake", FAKE_CMAKE), ("ctest", FAKE_CTEST)):
            tool = tools / name
            tool.write_text(body)
            tool.chmod(tool.stat().st_mode | stat.S_IXUSR)
        self.work = Path(self.tmp.name) / "work"
        self.work.mkdir()
        self.tools = str(tools)

    def run_build(self, *args, **env):
        environment = {**os.environ, "PATH": self.tools + os.pathsep + os.environ["PATH"], **env}
        environment.pop("CI", None)
        environment.update({k: v for k, v in env.items()})
        return subprocess.run(
            [sys.executable, str(BUILD), *args], cwd=self.work, capture_output=True, text=True, env=environment, timeout=60
        )

    def test_the_default_is_one_line_per_step_with_the_counts(self):
        result = self.run_build("--tests")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        lines = result.stdout.splitlines()
        self.assertEqual(lines[0], "build  host tests")
        self.assertTrue(any("[ ok ] Configure  done" in line for line in lines), result.stdout)
        self.assertTrue(any("[ ok ] Compile    3 steps, 1 warning" in line for line in lines), result.stdout)
        self.assertTrue(any("[ ok ] Test       12 tests passed" in line for line in lines), result.stdout)
        self.assertNotIn("Building CXX", result.stdout)

    def test_the_full_output_is_kept_in_a_log(self):
        self.run_build("--tests")
        log = (self.work / "build" / "compile-host.log").read_text()
        self.assertIn("Building CXX object a.o", log)
        self.assertIn("unused variable", log)

    def test_board_and_driver_checkouts_reach_the_bare_metal_configuration(self):
        (self.work / "demo").mkdir()  # gets a link to the compile commands

        def configured(*args):
            result = self.run_build("--baremetal", *args)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            return (self.work / "build" / "configure-baremetal.log").read_text()

        self.assertRegex(configured(), r"-DCONSULATE_BOARD=pico\s")
        log = configured("--board", "pico_w", "--cyw43-dir", "cyw43", "--lwip-dir", "lwip",
                         "--mbedtls-dir", "mbedtls")
        self.assertIn("-DCONSULATE_BOARD=pico_w", log)
        self.assertIn(f"-DCYW43_DIR={self.work.resolve() / 'cyw43'}", log)
        self.assertIn(f"-DLWIP_DIR={self.work.resolve() / 'lwip'}", log)
        self.assertIn(f"-DMBEDTLS_DIR={self.work.resolve() / 'mbedtls'}", log)
        # The build folder remembers it, so going back must say so.
        self.assertNotIn("pico_w", configured())

        self.assertIn("-DCONSULATE_APP_VERSION=7", configured("--app-version", "7"))
        self.assertRegex(configured(), r"-DCONSULATE_APP_VERSION=0\s")
        for wrong in ("-1", "1.2", str(2**32)):
            self.assertEqual(self.run_build("--baremetal", f"--app-version={wrong}").returncode, 2, wrong)

    def jobs(self, *args, mode="--tests", **env):
        """The jobs that cmake is given, which the builds inside it must get too."""
        (self.work / "demo").mkdir(exist_ok=True)
        result = self.run_build(mode, *args, **{"CMAKE_BUILD_PARALLEL_LEVEL": "", **env})
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        folder = {"--tests": "host", "--baremetal": "baremetal", "--picosdk": "pico"}[mode]
        log = (self.work / "build" / f"compile-{folder}.log").read_text()
        jobs = log.split("--parallel ")[1].split()[0]
        self.assertIn(f"level: {jobs}\n", log)
        return int(jobs)

    def test_the_jobs_leave_two_cpus_and_fit_in_the_memory(self):
        self.assertEqual(build.default_jobs(16, 64_000), 14)
        self.assertEqual(build.default_jobs(16, 6300), 9)
        self.assertEqual(build.default_jobs(16, 300), 1)
        self.assertEqual(build.default_jobs(2, 64_000), 1)
        self.assertEqual(build.default_jobs(16, None), 14)

    def test_only_the_cpus_that_it_may_use_count(self):
        with mock.patch.object(os, "sched_getaffinity", return_value={0, 1}, create=True):
            self.assertEqual(build.usable_cpus(), 2)

    def test_the_default_comes_from_the_machine_and_ci_uses_it_all(self):
        def chosen(memory_mb, **env):
            meminfo = f"MemTotal: 99999999 kB\nMemAvailable:   {memory_mb * 1024} kB\n"
            with (
                mock.patch.object(build, "usable_cpus", return_value=16),
                mock.patch("builtins.open", mock.mock_open(read_data=meminfo)),
                mock.patch.dict(os.environ, {"CI": "", "CMAKE_BUILD_PARALLEL_LEVEL": "", **env}),
            ):
                return build.choose_jobs(None)

        self.assertEqual(chosen(64_000), 14)
        self.assertEqual(chosen(64_000, CI="true"), 16)
        self.assertEqual(chosen(6300), 9)
        self.assertEqual(chosen(6300, CI="true"), 9)

    def test_the_jobs_can_be_chosen(self):
        for mode in ("--tests", "--baremetal", "--picosdk"):
            self.assertEqual(self.jobs("--jobs", "3", mode=mode), 3)
        self.assertEqual(self.jobs(CMAKE_BUILD_PARALLEL_LEVEL="5"), 5)
        self.assertEqual(self.jobs("-j", "3", CMAKE_BUILD_PARALLEL_LEVEL="5"), 3)
        self.assertGreaterEqual(self.jobs(CMAKE_BUILD_PARALLEL_LEVEL="\u00b2"), 1)  # a digit, but no number
        self.assertEqual(self.run_build("--tests", "--jobs", "0").returncode, 2)

    def test_as_many_tests_run_at_once(self):
        self.assertEqual(self.jobs("--jobs", "3"), 3)
        self.assertIn("--parallel 3\n", (self.work / "build" / "test.log").read_text())

    def test_a_compile_failure_shows_the_cause_and_where_the_log_is(self):
        result = self.run_build("--tests", FAKE_FAIL="compile")
        self.assertEqual(result.returncode, 1)
        self.assertIn("[fail] Compile", result.stdout)
        self.assertIn("FAILED: [code=1] c.o", result.stderr)
        self.assertIn("error: expected ';'", result.stderr)
        self.assertNotIn("Building CXX object a.o", result.stderr)  # only from the first sign of the cause
        self.assertNotIn("-I/some/long/include/path", result.stderr)  # not the echoed command line
        self.assertIn("error: compile failed (exit 1)", result.stderr)
        self.assertIn("build/compile-host.log", result.stderr)
        self.assertNotIn("[ ok ] Test", result.stdout)

    def test_a_failing_test_stops_with_its_exit_status_and_the_names_of_the_failures(self):
        result = self.run_build("--tests", FAKE_FAIL="test")
        self.assertEqual(result.returncode, 8)
        self.assertIn("[fail] Test", result.stdout)
        self.assertIn("Widget.Breaks", result.stderr)
        self.assertIn("widget_test.cpp:42: Failure", result.stderr)
        self.assertIn("Expected equality of these values", result.stderr)

    def test_raw_streams_everything_and_prints_no_steps(self):
        result = self.run_build("--tests", "--raw")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("[1/3] Building CXX object a.o", result.stdout)
        self.assertIn("100% tests passed", result.stdout)
        self.assertNotIn("[ ok ]", result.stdout)

    def test_ci_means_raw(self):
        result = self.run_build("--tests", CI="true")
        self.assertIn("Building CXX object", result.stdout)
        self.assertNotIn("[ ok ]", result.stdout)

    def test_verbose_shows_the_tools_output_between_the_steps(self):
        result = self.run_build("--tests", "-v")
        self.assertIn("Building CXX object a.o", result.stdout)
        self.assertIn("[ ok ] Compile", result.stdout)

    def test_raw_clean_prints_what_it_always_did(self):
        (self.work / "build").mkdir()
        result = self.run_build("--clean", CI="true")
        self.assertEqual(result.stdout, "Deleting build folders\n")

    def test_ci_set_to_false_or_zero_is_not_ci(self):
        for value in ("false", "0"):
            result = self.run_build("--tests", CI=value)
            self.assertIn("[ ok ] Test", result.stdout, value)

    def test_clean_deletes_the_folders(self):
        (self.work / "build").mkdir()
        (self.work / "output").mkdir()
        result = self.run_build("--clean")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertFalse((self.work / "build").exists() or (self.work / "output").exists())
        self.assertIn("[ ok ] Clean", result.stdout)


if __name__ == "__main__":
    unittest.main()
