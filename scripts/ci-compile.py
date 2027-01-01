"""Populate a cold ccache with one share of the PR build's object commands.

Requesting one app_tests object through Ninja also builds entire libraries
through order-only dependencies. Run Ninja's actual compiler commands
after generating Qt headers and restoring the common PCHs instead. The final
job builds the complete graph, including generated sources and all links.
"""

import argparse
import concurrent.futures
import json
import os
import shlex
import subprocess
from pathlib import Path


def select_commands(database, inputs, part, total):
    objects = sorted(
        entry["output"]
        for entry in database
        if entry["output"].endswith(".o") and entry["output"] in inputs
    )
    selected = set(objects[part - 1 :: total])
    for entry in database:
        if entry["output"] not in selected:
            continue
        if not (Path(entry["directory"]) / entry["file"]).is_file():
            # The final build generates and compiles e.g. Qt's QML cache.
            continue
        yield entry


def compile_one(entry):
    cwd = Path(entry["directory"])
    (cwd / entry["output"]).parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(shlex.split(entry["command"]), cwd=cwd, check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("part", type=int)
    parser.add_argument("total", type=int)
    parser.add_argument("targets", nargs="+")
    args = parser.parse_args()
    if not 1 <= args.part <= args.total:
        parser.error("expected 1 <= part <= total")

    def ninja(*options):
        return subprocess.check_output(
            ["ninja", "-C", "build", "-t", *options], text=True
        )

    inputs = set(shlex.split(ninja("inputs", *args.targets)))
    headers = sorted(path for path in inputs if path.endswith(".gch"))
    subprocess.run(["ninja", "-C", "build", "autogen", *headers], check=True)
    database = json.loads(ninja("compdb"))
    commands = list(select_commands(database, inputs, args.part, args.total))
    if not commands:
        parser.error("no object commands selected")
    print(
        f"Compiling {len(commands)} objects in part {args.part}/{args.total}",
        flush=True,
    )
    with concurrent.futures.ThreadPoolExecutor(os.cpu_count() or 4) as pool:
        for index, _ in enumerate(pool.map(compile_one, commands), 1):
            if index % 100 == 0:
                print(f"{index}/{len(commands)} objects compiled", flush=True)


if __name__ == "__main__":
    main()
