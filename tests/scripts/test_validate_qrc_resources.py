"""Tests for the resource validator's duplicate-path diagnostics."""

import runpy
import tempfile
import unittest
from pathlib import Path

VALIDATOR = (
    Path(__file__).resolve().parents[2] / "scripts" / "validate_qrc_resources.py"
)
check_qrc = runpy.run_path(str(VALIDATOR))["check_qrc"]


class QrcResourceTests(unittest.TestCase):
    def check(self, xml):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for name in ("a.txt", "b.txt", "c.txt"):
                (root / name).touch()
            qrc = root / "sample.qrc"
            qrc.write_text(xml, encoding="utf-8")
            return check_qrc(qrc, root)

    def test_duplicate_alias_names_both_sources(self):
        problems, entries = self.check(
            '<RCC><qresource prefix="/ui">'
            '<file alias="title">a.txt</file>'
            '<file alias="title">b.txt</file>'
            "</qresource></RCC>"
        )
        self.assertEqual(entries, 2)
        self.assertEqual(len(problems), 1)
        for text in (":/ui/title", "<file>a.txt</file>", "<file>b.txt</file>"):
            self.assertIn(text, problems[0])

    def test_distinct_aliases_pass(self):
        problems, entries = self.check(
            '<RCC><qresource prefix="/ui">'
            '<file alias="title">a.txt</file>'
            '<file alias="subtitle">b.txt</file>'
            "</qresource></RCC>"
        )
        self.assertEqual(entries, 2)
        self.assertEqual(problems, [])

    def test_same_alias_with_distinct_prefixes_passes(self):
        problems, entries = self.check(
            '<RCC><qresource prefix="/ui"><file alias="title">a.txt</file>'
            '</qresource><qresource prefix="/other">'
            '<file alias="title">b.txt</file>'
            "</qresource></RCC>"
        )
        self.assertEqual(entries, 2)
        self.assertEqual(problems, [])

    def test_third_duplicate_still_names_first_source(self):
        problems, entries = self.check(
            '<RCC><qresource prefix="/ui">'
            '<file alias="title">a.txt</file>'
            '<file alias="title">b.txt</file>'
            '</qresource><qresource prefix="/ui">'
            '<file alias="title">c.txt</file>'
            "</qresource></RCC>"
        )
        self.assertEqual(entries, 3)
        self.assertEqual(len(problems), 2)
        for problem, conflict in zip(problems, ("b.txt", "c.txt"), strict=True):
            self.assertIn(":/ui/title", problem)
            self.assertIn("<file>a.txt</file>", problem)
            self.assertIn(f"<file>{conflict}</file>", problem)

    def test_missing_file_still_reported(self):
        problems, entries = self.check(
            '<RCC><qresource prefix="/ui">'
            "<file>missing.txt</file>"
            "</qresource></RCC>"
        )
        self.assertEqual(entries, 1)
        self.assertEqual(len(problems), 1)
        self.assertIn("<file>missing.txt</file> does not exist on disk", problems[0])

    def test_empty_file_entry_still_reported(self):
        problems, entries = self.check(
            '<RCC><qresource prefix="/ui">' "<file> </file>" "</qresource></RCC>"
        )
        self.assertEqual(entries, 1)
        self.assertEqual(problems, ["sample.qrc: empty <file> entry"])


if __name__ == "__main__":
    unittest.main()
