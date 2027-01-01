#!/usr/bin/env python3
"""Proves that targets sharing a precompiled header can really use it.

GCC ignores a .gch whose macros, -fPIC or floating point flags differ from the
translation unit's, and it does so silently unless -Winvalid-pch is on. The
build sets PCH_WARN_INVALID off for shared PCHs, so a flag drifting apart would
only show up as a slower build. Probe one real compiler command per target.
The forced include precedes the source, so an empty input checks the same
flags without parsing the source again. GCC -H marks an accepted PCH with '!'.

Usage: scripts/check-shared-pch.py [--build-dir build] [--jobs 4]
The owners must be built first: cmake --build <dir> --target soi_pch_plain
soi_pch_qt soi_pch_qt_test
"""

import argparse
import concurrent.futures
import json
import re
import shlex
import subprocess
import sys
from pathlib import Path

DROPPED = {"-MD", "-MMD", "-c"}
DROPPED_WITH_VALUE = {"-MT", "-MF", "-o"}


def target_of(entry):
    match = re.search(
        r"CMakeFiles/([^/]+)\.dir/", entry.get("output", entry["command"])
    )
    return match.group(1) if match else None


def check_command(entry, header):
    args = shlex.split(entry["command"])
    kept = []
    skip = False
    for arg in args:
        if skip:
            skip = False
        elif arg in DROPPED_WITH_VALUE:
            skip = True
        elif arg not in DROPPED and arg != entry["file"]:
            kept.append(arg)
    kept += ["-x", "c++", "-", "-fsyntax-only", "-Werror=invalid-pch", "-H"]
    result = subprocess.run(
        kept,
        cwd=entry["directory"],
        input="",
        capture_output=True,
        text=True,
        check=False,
    )
    lines = result.stderr.splitlines()
    if result.returncode:
        error = next((line for line in lines if "error:" in line), result.stderr)
        return error.strip() or f"compiler exited {result.returncode}"
    if f"! {header}.gch" not in lines:
        return f"GCC did not load {header}.gch"
    return None


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--build-dir", default="build")
    parser.add_argument("--jobs", type=int, default=4)
    args = parser.parse_args()
    build = Path(args.build_dir).resolve()
    commands = json.loads((build / "compile_commands.json").read_text())
    source_root = build.parent
    chosen = {}
    for entry in commands:
        command = entry["command"]
        match = re.search(r"-include (\S*soi_pch_\w+\.dir/cmake_pch\.hxx)", command)
        if not match or not entry["file"].startswith(str(source_root)):
            continue
        if str(build) in entry["file"]:
            continue
        chosen.setdefault(target_of(entry), (entry, match.group(1)))
    if not chosen:
        print("no target reuses a shared PCH; was the build configured with GCC?")
        return 1
    failures = 0
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        futures = {pool.submit(check_command, *args): t for t, args in chosen.items()}
        for future in concurrent.futures.as_completed(futures):
            target = futures[future]
            problem = future.result()
            if problem:
                failures += 1
                print(f"FAIL {target}: {problem}")
            else:
                print(f"ok   {target}")
    print(f"{len(chosen) - failures}/{len(chosen)} targets use their shared PCH")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
