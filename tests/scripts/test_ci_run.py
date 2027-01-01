"""Integration tests for the CI log filter and its interaction with the task runner."""

import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

SCRIPTS = Path(__file__).resolve().parents[2] / "scripts"


class CiRunTest(unittest.TestCase):
    def setUp(self):
        workspace = tempfile.TemporaryDirectory()
        self.addCleanup(workspace.cleanup)
        self.root = Path(workspace.name)
        self.log = self.root / "ci-logs/check.log"

    def run_ci(self, *args, debug=False):
        return subprocess.run(
            [sys.executable, SCRIPTS / "ci-run.py", "check", *args],
            cwd=self.root,
            capture_output=True,
            text=True,
            check=False,
            env={
                **os.environ,
                "PATH": str(self.root) + os.pathsep + os.environ["PATH"],
                "GITHUB_ACTIONS": "true",
                "RUNNER_DEBUG": "1" if debug else "0",
                "GITHUB_STEP_SUMMARY": str(self.root / "summary"),
            },
        )

    def test_parallel_success_keeps_counts_and_timings(self):
        result = self.run_ci(
            "bash",
            SCRIPTS / "run-parallel.sh",
            "--jobs",
            "2",
            "render::echo noise >&2; echo '[  PASSED  ] 9 tests.'",
            "app::echo '[  SKIPPED ] 2 tests.'; echo '::warning::review this'",
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("render (ok,", result.stdout)
        self.assertIn("9 tests.", result.stdout)
        self.assertIn("2 tests.", result.stdout)
        self.assertIn("::warning::review this", result.stdout)
        self.assertNotIn("noise", result.stdout)
        self.assertIn("noise", self.log.read_text())
        self.assertIn("| app | ok |", (self.root / "summary").read_text())

    def test_build_keeps_multiline_diagnostics(self):
        cmake = self.root / "cmake"
        cmake.write_text(
            "#!/bin/sh\n"
            "echo '[1/2000] Building CXX object foo.cpp.o'\n"
            "echo 'foo.cpp:12: warning: unused variable' >&2\n"
            "echo '    int unused;' >&2\n"
            "exit 1\n"
        )
        cmake.chmod(0o755)
        result = self.run_ci("cmake", "--build", "build")
        self.assertEqual(result.returncode, 1)
        self.assertNotIn("Building CXX", result.stdout)
        self.assertIn("Building CXX", self.log.read_text())
        self.assertIn("warning: unused variable\n    int unused;", result.stdout)

    def test_failure_retains_complete_log_and_exit_code(self):
        result = self.run_ci(
            sys.executable,
            "-c",
            "import sys; print('early detail'); print('noise\\n' * 200); "
            "print('[  FAILED  ] Unit.Case'); print('last detail'); sys.exit(12)",
        )
        self.assertEqual(result.returncode, 12)
        self.assertIn("::error::", result.stdout)
        self.assertIn("Unit.Case", result.stdout)
        self.assertIn("last detail", result.stdout)
        self.assertNotIn("early detail", result.stdout)
        self.assertIn("early detail", self.log.read_text())

    def test_release_markers_survive_stderr_and_debug_mode(self):
        command = (
            sys.executable,
            "-c",
            "import sys; print('verbose'); print('SOI_AUDIO_SELF_TEST: PASS', file=sys.stderr)",
        )
        result = self.run_ci(*command)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("SOI_AUDIO_SELF_TEST: PASS", result.stdout)
        self.assertNotIn("verbose", result.stdout)
        self.assertIn("verbose", self.run_ci(*command, debug=True).stdout)

    def test_pipeline_failure_is_reported_without_cancelling_siblings(self):
        result = self.run_ci(
            "bash",
            SCRIPTS / "run-parallel.sh",
            "verify::false | cat",
            "sibling::echo completed",
        )
        self.assertEqual(result.returncode, 1)
        self.assertIn("completed", self.log.read_text())
        summary = (self.root / "summary").read_text()
        self.assertIn("| verify | FAILED |", summary)
        self.assertIn("| sibling | ok |", summary)

    def test_empty_tasks_are_configuration_errors(self):
        for task in ("verify::  ", "::true"):
            with self.subTest(task=task):
                result = self.run_ci("bash", SCRIPTS / "run-parallel.sh", task)
                self.assertEqual(result.returncode, 2)
