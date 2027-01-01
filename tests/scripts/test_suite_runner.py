"""Exercise the shell runners with small, deterministic stand-in executables."""

import os
import subprocess
import tempfile
import unittest
from pathlib import Path

SCRIPTS = Path(__file__).resolve().parents[2] / "scripts"


class SuiteRunnerTest(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.bin = self.root / "bin"
        self.bin.mkdir()
        for suite in ("ai_tests", "render_tests"):
            self.executable(suite, 'echo "$0" >> ran')

    def executable(self, name, body):
        path = self.bin / name
        path.write_text("#!/usr/bin/env bash\n" + body + "\n", encoding="utf-8")
        path.chmod(0o755)
        return path

    def invoke(self, script, *args, **settings):
        env = {k: v for k, v in os.environ.items() if not k.startswith("SOI_")}
        env.pop("GITHUB_STEP_SUMMARY", None)
        return subprocess.run(
            ["bash", SCRIPTS / script, *args],
            cwd=self.root,
            env={**env, **settings},
            capture_output=True,
            text=True,
            check=False,
        )

    def test_invalid_selection_fails_before_starting_any_suite(self):
        for selection in (" \t\n", "ai_tests\nunknown", "ai_tests ai_tests"):
            with self.subTest(selection=selection):
                result = self.invoke(
                    "run-tests.sh",
                    self.root,
                    SOI_TEST_SUITES=selection,
                    SOI_TEST_JOBS="2",
                )
                self.assertEqual(result.returncode, 2, result.stderr)
                self.assertFalse((self.root / "ran").exists())

    def test_multiline_selection_runs_every_requested_suite(self):
        result = self.invoke(
            "run-tests.sh", self.root, SOI_TEST_SUITES="ai_tests\r\nrender_tests"
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        ran = (self.root / "ran").read_text().splitlines()
        self.assertEqual([Path(p).name for p in ran], ["ai_tests", "render_tests"])

    def test_pr_filter_reaches_the_binary_before_a_manual_override(self):
        self.executable("ai_tests", 'printf "%s\\n" "$@" > arguments')
        override = "--gtest_filter=Orders.*"
        result = self.invoke(
            "run-tests.sh",
            self.root,
            override,
            SOI_TEST_SUITES="ai_tests",
            SOI_TEST_PROFILE="pr",
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        manifest = SCRIPTS.parent / "tests" / "extended_tests.txt"
        patterns = [
            pattern
            for line in manifest.read_text(encoding="utf-8").splitlines()
            if (pattern := line.partition("#")[0].strip())
        ]
        self.assertEqual(
            (self.root / "arguments").read_text().splitlines(),
            ["--gtest_filter=-" + ":".join(patterns), override],
        )

    def test_broken_report_directory_stops_before_execution(self):
        result = self.invoke(
            "run-tests.sh",
            self.root,
            SOI_TEST_SUITES="ai_tests",
            SOI_TEST_REPORT_DIR=str(self.bin / "ai_tests"),
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse((self.root / "ran").exists())

    def test_only_a_fresh_report_can_satisfy_the_runner(self):
        report = self.root / "ai_tests.json"
        report.write_text("stale", encoding="utf-8")
        env = {"SOI_TEST_SUITES": "ai_tests", "SOI_TEST_REPORT_DIR": str(self.root)}
        result = self.invoke("run-tests.sh", self.root, **env)
        self.assertEqual(result.returncode, 1)
        self.assertIn("new JSON report", result.stderr)
        self.assertEqual(report.read_text(), "stale")

        self.executable("ai_tests", 'echo fresh > "${1#--gtest_output=json:}"')
        result = self.invoke("run-tests.sh", self.root, **env)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(report.read_text().strip(), "fresh")

    def test_replay_only_and_suite_filter_cannot_cancel_each_other(self):
        result = self.invoke(
            "run-tests.sh", self.root, SOI_TEST_SUITES="ai_tests", SOI_REPLAY_ONLY="1"
        )
        self.assertEqual(result.returncode, 2)

    def replay(self, **settings):
        binary = self.executable(
            "headless",
            """
ticks=$LIVE_TICKS
if [[ $1 == --replay ]]; then
  ticks=${REPLAY_TICKS:-$ticks}
  if [[ $3 == --seek ]]; then
    echo "soi_headless: sought to tick $4 from checkpoint $(( $4 - 1 ))"
    echo "$4" >> seeks
  fi
  if [[ -z $SKIP_VERIFY ]]; then
    echo "SOI_HEADLESS_REPLAY: PASS - 1 commands fed, 1 digests matched"
  fi
fi
echo "soi_headless: test ran $ticks ticks (1 s simulated); digest 42; 1 commands"
""",
        )
        return self.invoke(
            "check-headless-replay.sh", SOI_HEADLESS=str(binary), **settings
        )

    def test_replay_checks_first_middle_and_last_checkpoint(self):
        result = self.replay(LIVE_TICKS="1441")
        self.assertEqual(result.returncode, 0, result.stderr)
        seeks = (self.root / "seeks").read_text().splitlines()
        self.assertEqual(seeks, ["241", "721", "1441"])

    def test_digest_alone_cannot_validate_a_replay(self):
        for settings in (
            {"LIVE_TICKS": ""},
            {"LIVE_TICKS": "0"},
            {"LIVE_TICKS": "120", "REPLAY_TICKS": "119"},
            {"LIVE_TICKS": "120", "SKIP_VERIFY": "yes"},
        ):
            with self.subTest(settings=settings):
                self.assertEqual(self.replay(**settings).returncode, 12)
