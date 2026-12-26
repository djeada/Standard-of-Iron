"""Verify a restored creature bake before reusing it on a clean CI runner."""

import argparse
import hashlib
import json
import subprocess
from pathlib import Path


def fingerprint(paths: list[Path], context: bytes) -> bytes:
    digest = hashlib.sha256(context)
    for path in paths:
        digest.update(bytes(path) + b"\0")
        with path.open("rb") as stream:
            digest.update(hashlib.file_digest(stream, "sha256").digest())
    return digest.hexdigest().encode()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--record", type=Path, required=True)
    parser.add_argument("--qt-version", required=True)
    parser.add_argument("--inputs", type=Path, nargs="+", required=True)
    parser.add_argument("--outputs", type=Path, nargs="+", required=True)
    parser.add_argument("command", nargs="+")
    args = parser.parse_args()

    # CMake supplies all paths, including the executable and profile. Never
    # take a filename or command from the restored cache.
    inputs = fingerprint(
        [Path(__file__), Path(args.command[0]), *args.inputs],
        json.dumps([args.qt_version, args.command]).encode(),
    )

    try:
        if args.record.read_bytes() == fingerprint(args.outputs, inputs):
            print("Reusing verified creature and mesh assets")
            return 0
    except FileNotFoundError:
        pass

    # The baker still validates individual frames and can reuse compressed
    # bytes on a partial hit. A failed or incomplete bake must leave no record.
    args.record.unlink(missing_ok=True)
    result = subprocess.run(args.command, check=False)
    if result.returncode:
        return result.returncode
    args.record.write_bytes(fingerprint(args.outputs, inputs))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
