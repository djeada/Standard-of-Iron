import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))

import canonical_json  # noqa: E402


class CanonicalJsonTest(unittest.TestCase):
    def test_a_record_is_one_line_and_a_list_of_records_is_one_per_line(self):
        text = canonical_json.dumps(
            {"grid": {"width": 8}, "props": [{"x": 1, "at": [2, 3]}, {"x": 4}]}
        )
        self.assertEqual(
            text,
            "{\n"
            '  "grid": {"width": 8},\n'
            '  "props": [\n'
            '    {"x": 1, "at": [2, 3]},\n'
            '    {"x": 4}\n'
            "  ]\n"
            "}\n",
        )

    def test_reformatting_keeps_key_order_and_number_text(self):
        text = canonical_json.reformat('{"z": 1.50, "a": 1e3, "e": []}')
        self.assertEqual(text, '{\n  "z": 1.50,\n  "a": 1e3,\n  "e": []\n}\n')

    def test_a_record_too_long_for_a_line_is_opened_up(self):
        record = {f"key_{index}": "value" * 8 for index in range(8)}
        text = canonical_json.dumps({"list": [record]})
        self.assertEqual(len(text.splitlines()), 14)
        self.assertEqual(json.loads(text), {"list": [record]})

    def test_duplicate_keys_are_refused_rather_than_dropped(self):
        with self.assertRaises(ValueError):
            canonical_json.reformat('{"a": 1, "a": 2}')

    def test_bare_nan_and_infinity_are_rejected(self):
        for token in ("NaN", "Infinity", "-Infinity"):
            with self.assertRaises(ValueError) as raised:
                canonical_json.reformat(f'{{"x": {token}}}')
            self.assertIn(token, str(raised.exception), token)

    def test_quoted_nan_string_still_works(self):
        text = canonical_json.reformat('{"x": "NaN", "y": "Infinity"}')
        self.assertEqual(text, '{\n  "x": "NaN",\n  "y": "Infinity"\n}\n')

    def test_shipped_map_data_is_already_canonical(self):
        for folder in ("maps", "campaign_map"):
            for path in sorted((ROOT / "assets" / folder).glob("*.json")):
                if path.name == "manifest.json":  # ignored by git, rebuilt locally
                    continue
                text = path.read_text(encoding="utf-8")
                self.assertEqual(canonical_json.reformat(text), text, path.name)


if __name__ == "__main__":
    unittest.main()
