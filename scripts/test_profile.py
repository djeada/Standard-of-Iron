"""Suite selection and GoogleTest exclusions shared by the shell and speed gate."""

from __future__ import annotations

import argparse
import os
import re
from pathlib import Path

TESTS = Path(__file__).resolve().parents[1] / "tests"
DEFAULT_MANIFEST = TESTS / "extended_tests.txt"


def default_suites(path: Path = TESTS / "suites.txt") -> tuple[str, ...]:
    suites = tuple(path.read_text(encoding="utf-8").splitlines())
    if not suites or len(suites) != len(set(suites)):
        raise ValueError(f"{path}: expected a nonempty list of distinct suites")
    for suite in suites:
        if not re.fullmatch(r"[a-z][a-z0-9_]*_tests", suite):
            raise ValueError(f"{path}: invalid suite name {suite!r}")
    return suites


def selected_suites(selection: str, exclude: str | None = None) -> tuple[str, ...]:
    suites = default_suites()
    requested = tuple(selection.split()) if selection else suites
    if not requested:
        raise ValueError("SOI_TEST_SUITES contains no suite names")
    if len(set(requested)) != len(requested):
        raise ValueError("SOI_TEST_SUITES repeats a suite")
    for name in requested:
        if name not in suites:
            raise ValueError(
                f"unknown suite {name!r}, expected one of {', '.join(suites)}"
            )
    if exclude is None:
        return requested
    if exclude not in requested or len(requested) == 1:
        raise ValueError(f"cannot exclude {exclude!r} from {requested}")
    return tuple(name for name in requested if name != exclude)


def read_manifest(path: Path) -> list[str]:
    """Each line names one negative filter pattern, with an optional comment."""
    patterns = []
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        pattern = line.partition("#")[0].strip()
        if not pattern:
            continue
        if re.search(r"[\s:-]", pattern):
            raise ValueError(f"{path}:{number}: expected one GoogleTest pattern")
        patterns.append(pattern)
    if not patterns:
        raise ValueError(f"{path} lists no patterns")
    return patterns


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--pr-filter", action="store_true")
    mode.add_argument("--exclude", metavar="SUITE")
    args = parser.parse_args()
    try:
        if args.pr_filter:
            print("--gtest_filter=-" + ":".join(read_manifest(DEFAULT_MANIFEST)))
        else:
            selection = os.environ.get("SOI_TEST_SUITES", "")
            print(" ".join(selected_suites(selection, args.exclude)))
    except (OSError, ValueError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
