"""Regression tests for the unfinished-message filter in ts2csv.sh."""

import csv
import subprocess
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[2] / "scripts" / "ts2csv.sh"

MESSAGES = """
    <message><source>Ready</source><translation>Fertig</translation></message>
    <message><source>Pending</source><translation type="unfinished">Offen</translation></message>
    <message><source>Missing</source></message>
"""

REPEATED = """
    <message><source>Repeated</source><translation type="unfinished"/></message>
    <message><source>Other</source><translation>Andere</translation></message>
    <message><source>Repeated</source><translation>Wiederholt</translation></message>
    <message><source>Repeated</source><translation>Wiederholt</translation></message>
"""


class Ts2CsvTests(unittest.TestCase):
    def export(self, mode, *flags, messages=MESSAGES):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "app_de.ts"
            source.write_text(
                f'<TS language="de"><context>{messages}</context></TS>',
                encoding="utf-8",
            )
            out = root / "csv"
            subprocess.run(
                ["bash", str(SCRIPT), "-m", mode, "-o", str(out), *flags, str(source)],
                check=True,
                capture_output=True,
                text=True,
            )
            filename = "app_de_single.csv" if mode == "1col" else "app_de.csv"
            with (out / filename).open(encoding="utf-8", newline="") as result:
                return list(csv.reader(result))

    def test_single_column_excludes_unfinished_and_missing_translations(self):
        self.assertEqual(
            self.export("1col", "--exclude-unfinished"), [["source"], ["Ready"]]
        )

    def test_single_column_includes_unfinished_by_default(self):
        expected = [["source"], ["Ready"], ["Pending"], ["Missing"]]
        self.assertEqual(self.export("1col"), expected)
        self.assertEqual(self.export("1col", "--include-unfinished"), expected)

    def test_single_column_filters_before_deduplicating(self):
        self.assertEqual(
            self.export("1col", "--exclude-unfinished", messages=REPEATED),
            [["source"], ["Other"], ["Repeated"]],
        )

    def test_two_column_filter_is_unchanged(self):
        self.assertEqual(
            self.export("2col", "--exclude-unfinished"),
            [["source", "translation_de"], ["Ready", "Fertig"]],
        )
        self.assertEqual(
            self.export("2col"),
            [
                ["source", "translation_de"],
                ["Ready", "Fertig"],
                ["Pending", "Offen"],
                ["Missing", ""],
            ],
        )


if __name__ == "__main__":
    unittest.main()
