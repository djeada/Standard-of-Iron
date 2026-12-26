#!/usr/bin/env python3
"""Check Qt catalogues for missing text, plural forms and substitution errors."""

import re
import sys
import xml.etree.ElementTree as ET
from collections import Counter
from pathlib import Path

# Qt Linguist's plural rules for the locales we ship. In particular, Turkish
# has one form and Arabic distinguishes zero, one, two, few, many and other.
PLURAL_FORMS = {
    "ar": 6,
    "de_DE": 2,
    "en_US": 2,
    "es_ES": 2,
    "fr_FR": 2,
    "it_IT": 2,
    "pl_PL": 3,
    "pt_BR": 2,
    "ru_RU": 3,
    "tr_TR": 1,
}
# QString::arg, Qt numerus and the named tokens expanded by the game.
TOKEN = re.compile(r"%L?(?:[0-9]+|n)|\{[a-zA-Z_]\w*\}")


def problems(message, locale):
    form_count = PLURAL_FORMS[locale]
    source = message.findtext("source", "")
    translation = message.find("translation")
    if translation is None or translation.get("type"):
        yield "missing or unfinished translation"
        return

    plural = message.get("numerus") == "yes"
    forms = translation.findall("numerusform")
    expected = form_count if plural else 0
    if len(forms) != expected:
        yield f"expected {expected} plural forms, found {len(forms)}"
        return

    tokens = Counter(TOKEN.findall(source))
    for index, form in enumerate(forms or [translation], 1):
        text = form.text or ""
        if not text.strip():
            yield f"empty translation in form {index}"
            continue

        actual = Counter(TOKEN.findall(text))
        missing = tokens - actual
        # A specific quantity can be expressed in words, as in "One attacking"
        # or an Arabic dual. The general form still needs the actual count.
        fixed_count = (locale == "ar" and index <= 3) or (
            locale in {"en_US", "es_ES", "de_DE", "it_IT"} and index == 1
        )
        if plural and fixed_count:
            missing.pop("%n", None)
            missing.pop("%Ln", None)
        extra = actual - tokens
        if missing or extra:
            yield (
                f"form {index} missing {list(missing.elements())}, "
                f"unexpected {list(extra.elements())}"
            )


def main(paths):
    errors = 0
    for path in paths:
        root = ET.parse(path).getroot()
        locale = root.get("language")
        if locale not in PLURAL_FORMS:
            print(f"{path}: unknown plural rules for {locale!r}", file=sys.stderr)
            errors += 1
            continue
        for context in root.findall("context"):
            name = context.findtext("name")
            for message in context.findall("message"):
                for problem in problems(message, locale):
                    source = message.findtext("source", "")
                    print(f"{path}: {name}: {source!r}: {problem}", file=sys.stderr)
                    errors += 1
    return int(errors != 0)


if __name__ == "__main__":
    catalogues = sys.argv[1:] or sorted(
        (Path(__file__).resolve().parents[1] / "translations").glob("app_*.ts")
    )
    sys.exit(main(catalogues))
