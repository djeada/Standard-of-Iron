#!/usr/bin/env python3
"""Stream concise Actions output and keep complete diagnostics for failed jobs.

Usage: python scripts/ci-run.py NAME COMMAND [ARG ...]
Only wrap non-secret build and test commands. The workflows upload ci-logs/
on failure. Re-run with Actions debug logging to see the entire stream live.
"""

import os
import re
import subprocess
import sys
import time
from collections import deque
from pathlib import Path

# Keep GoogleTest counts, Qt Test totals, release checks and Actions diagnostics.
RESULT = re.compile(
    r"^\[\s*(PASSED|SKIPPED|FAILED)\s*\]|DISABLED TESTS?\b|^Totals:|"
    r"SOI_[A-Z0-9_]+: (PASS|FAIL)|^::(error|warning|notice)\b|"
    r"ERROR: .*Sanitizer:|runtime error:|^.*: Failure$|"
    r"^(?:error:|failed:|failing suites:)|^.*: \d+ task\(s\),"
)
PROGRESS = re.compile(r"^\[\d+/\d+\] |^\[bpat_baker\] ready ")


def main(name: str, command: list[str]) -> int:
    path = Path("ci-logs") / f"{name}.log"
    path.parent.mkdir(exist_ok=True)
    verbose = os.environ.get("RUNNER_DEBUG") == "1"
    build = command[:2] == ["cmake", "--build"]
    tail = deque(maxlen=80)
    started = last_update = time.monotonic()
    grouped = False
    with (
        path.open("wb") as log,
        subprocess.Popen(
            command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT
        ) as process,
    ):
        for raw in process.stdout:
            log.write(raw)
            line = raw.decode(errors="replace").rstrip("\r\n")
            tail.append(line)
            if verbose:
                print(line, flush=True)
            elif build:
                # Preserve all compiler diagnostics, including surrounding lines.
                # Older Ninja on Ubuntu 22.04 lacks --quiet.
                now = time.monotonic()
                if not PROGRESS.match(line) or now - last_update >= 60:
                    print(line, flush=True)
                    last_update = now
            elif line.startswith("::group::"):
                # run-parallel.sh already includes the result and duration.
                grouped = True
                print(line.removeprefix("::group::"), flush=True)
            elif line == "::endgroup::":
                grouped = False
            elif RESULT.search(line) or (not grouped and line.startswith("--- ")):
                print(line, flush=True)
        status = process.wait()

    elapsed = round(time.monotonic() - started)
    if status:
        print(f"::error::{name} exited with {status} after {elapsed}s. See {path}.")
        if not verbose and not build:
            print("::group::Last lines of " + str(path))
            print("\n".join(tail))
            print("::endgroup::")
    else:
        print(f"{name} passed in {elapsed}s")
    return status if status >= 0 else 128 - status


if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit("usage: ci-run.py NAME COMMAND [ARG ...]")
    sys.exit(main(sys.argv[1], sys.argv[2:]))
