"""The split Clang pass must still check every first-party source once."""

import json
import runpy
import shlex
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
check_apple = runpy.run_path(str(ROOT / "scripts/check-portability.py"))["check_apple"]


class PortabilityTest(unittest.TestCase):
    def run_part(self, paths, part, total):
        entries = [
            {
                "file": str(ROOT / path),
                "directory": str(ROOT),
                "command": f"g++ -DTEST -o obj.o -c {shlex.quote(str(ROOT / path))}",
            }
            for path in paths
        ]
        with tempfile.TemporaryDirectory() as build:
            (Path(build) / "compile_commands.json").write_text(json.dumps(entries))
            with (
                patch("shutil.which", return_value="clang++"),
                patch.dict(
                    check_apple.__globals__,
                    find_libcxx=lambda _: Path("libcxx"),
                    clang_major=lambda _: 18,
                ),
                patch(
                    "subprocess.run", return_value=subprocess.CompletedProcess([], 0)
                ) as compiler,
            ):
                errors, _ = check_apple(build, True, (part, total))
        commands = [call.args[0] for call in compiler.call_args_list]
        return errors, commands

    def test_shards_cover_distinct_sources_once_even_if_database_order_differs(self):
        sources = [f"game/file {i}.cpp" for i in range(9)]
        paths = [*sources, sources[0], "third_party/lib.cpp", "build/generated.cpp"]
        compiled = []
        for part in range(1, 5):
            paths.reverse()
            errors, commands = self.run_part(paths, part, 4)
            self.assertFalse(errors)
            for command in commands:
                self.assertIn("-fsyntax-only", command)
                self.assertIn("-DTEST", command)
                self.assertNotIn("-o", command)
                self.assertNotIn("-c", command)
                compiled.extend(arg for arg in command if arg.endswith(".cpp"))
        self.assertCountEqual(compiled, [str(ROOT / path) for path in sources])

    def test_empty_pass_is_a_failure(self):
        errors, commands = self.run_part(["build/generated.cpp"], 1, 1)
        self.assertTrue(errors)
        self.assertFalse(commands)
