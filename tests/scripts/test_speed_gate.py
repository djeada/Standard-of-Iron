"""Regression tests for the fast-profile discovery and timing gate."""

import json
import runpy
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

CHECKER = Path(__file__).resolve().parents[2] / "scripts" / "check-test-speed.py"
speed = runpy.run_path(str(CHECKER))


class SpeedGateTest(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.report = self.root / "ai_tests.json"

    def write_cases(self, *cases):
        suite = {"name": "Orders", "testsuite": list(cases)}
        self.report.write_text(json.dumps({"testsuites": [suite]}), encoding="utf-8")

    def budget(self):
        return speed["check_budget"](self.root, 1000, 1500, ("ai_tests",))

    def test_partial_run_cannot_pass_as_a_complete_profile(self):
        self.write_cases({"name": "Move", "time": "0s"})
        (self.root / "unrelated.json").write_text("{}", encoding="utf-8")
        with self.assertRaisesRegex(RuntimeError, "simulation_tests.json"):
            speed["check_budget"](self.root, 1000, 1500)
        over, _, totals, total_over = self.budget()
        self.assertFalse(over)
        self.assertIsNone(total_over)
        self.assertEqual(len(totals), 2)

    def test_invalid_or_empty_reports_are_not_zero_second_runs(self):
        for content in ("{", "{}", '{"testsuites": []}', '{"testsuites": [null]}'):
            with self.subTest(content=content):
                self.report.write_text(content, encoding="utf-8")
                with self.assertRaisesRegex(RuntimeError, "ai_tests.json"):
                    self.budget()
        self.write_cases({"name": "Move", "status": "NOTRUN"})
        with self.assertRaisesRegex(RuntimeError, "no executed"):
            self.budget()

    def test_missing_and_invalid_times_identify_the_case(self):
        for value in (None, True, "", "NaNs", "inf", "-0.5s", "1.5ss"):
            with self.subTest(value=value):
                self.write_cases({"name": "Move", "time": value})
                with self.assertRaisesRegex(RuntimeError, "ai_tests.json.*Orders.Move"):
                    self.budget()
        self.write_cases({"name": "Move"})
        with self.assertRaisesRegex(RuntimeError, "Orders.Move"):
            self.budget()

    def test_individual_and_aggregate_limits(self):
        self.write_cases(
            {"name": "Move", "time": 0.75},
            {"name": "Hold", "time": "1.25s"},
            {"name": "Idle", "status": "NOTRUN"},
        )
        over, slowest, _, total_over = self.budget()
        self.assertEqual(over, ["Orders.Hold (1250 ms in ai_tests)"])
        self.assertIn("Orders.Hold", slowest[0])
        self.assertIsNotNone(total_over)

    def test_discovery_ignores_parameter_comments_and_startup_output(self):
        output = (
            "Starting test process\n  detail\n"
            "Typed/0.  # TypeParam = int\n  Counts\n"
            "Cases/Orders.\n  Move/0  # GetParam() = 4\n"
        )
        listed = subprocess.CompletedProcess([], 0, stdout=output)
        with patch("subprocess.run", return_value=listed):
            self.assertEqual(
                speed["list_tests"](self.root / "ai_tests"),
                ["Typed/0.Counts", "Cases/Orders.Move/0"],
            )

    def test_discovery_requires_a_test_name(self):
        listed = subprocess.CompletedProcess([], 0, stdout="startup\n  log\n")
        with patch("subprocess.run", return_value=listed):
            with self.assertRaisesRegex(RuntimeError, "no test names"):
                speed["list_tests"](self.root / "ai_tests")
