"""Regression cases for the checks run by make translations-check."""

import runpy
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

CHECKER = Path(__file__).resolve().parents[2] / "scripts" / "check-translations.py"
problems = runpy.run_path(str(CHECKER))["problems"]


def check(source, *translations, locale="en_US", plural=False):
    message = ET.Element("message", numerus="yes" if plural else "no")
    ET.SubElement(message, "source").text = source
    target = ET.SubElement(message, "translation")
    for text in translations:
        form = ET.SubElement(target, "numerusform") if plural else target
        form.text = text
    return list(problems(message, locale))


class TranslationChecks(unittest.TestCase):
    def test_allows_reordering_but_preserves_substitutions(self):
        source = "%1 sent {amount} {resource} to %2"
        self.assertFalse(check(source, "%2 received {amount} {resource} from %1"))
        self.assertTrue(check(source, "%2 received {amount} from %1"))
        self.assertTrue(check(source, "%1 sent {amount} {resource} to %1"))
        self.assertTrue(check(source, "%1 sent {amount} {resource} {resource} to %2"))

    def test_missing_and_empty_plural_forms(self):
        self.assertTrue(check("%n saves", "%n save", plural=True))
        self.assertTrue(check("%n saves", "%n save", " ", plural=True))
        self.assertTrue(check("%n saves", "One save", "Several saves", plural=True))
        self.assertFalse(check("%n saves", "One save", "%n saves", plural=True))

    def test_dual_can_spell_out_count_but_must_keep_group_number(self):
        forms = ["%1 فارغة", "%1 وحدة", "%1 وحدتان", "%1 %n وحدات", "%1 %n وحدة"]
        source = "Group %1 holds %n units"
        self.assertFalse(check(source, *forms, "%1 %n وحدة", locale="ar", plural=True))
        forms[2] = "وحدتان"
        self.assertTrue(check(source, *forms, "%1 %n وحدة", locale="ar", plural=True))
