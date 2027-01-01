#!/usr/bin/env python3
"""Check literal backend lookups against the project's GLSL uniform names."""

from __future__ import annotations

import re
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[1]
COMMENTS = re.compile(r"//[^\n]*|/\*.*?\*/", re.DOTALL)
# Campaign map shaders also live in C++ raw string literals.
RAW_STRING = re.compile(r'R"(\w*)\((.*?)\)\1"', re.DOTALL)
DECLARATION = re.compile(r"\buniform\s+(?:(?:lowp|mediump|highp)\s+)?\w+\s+([^;{}]+);")
# Match the name argument, including optional Qt wrappers and array indices.
# Terrain's required() and CreaturePipeline's find_shared() wrap uniform_handle.
LOOKUP = re.compile(
    r"\b(?:(?P<call>set_uniform|uniform_handle|optional_uniform_handle|required|"
    r"setUniformValue(?:Array)?|uniformLocation|uniformHandle)\s*\(\s*"
    r"|(?:find_shared|glGetUniformLocation)\s*\(\s*[^,()]+,\s*)"
    r'(?:(?:QStringLiteral)?\(\s*)?"(?P<name>[A-Za-z_]\w*)(?:\[[^"]*\])?"'
)


def without_comments(source: str) -> str:
    """Keep source line numbers intact for diagnostics."""
    return COMMENTS.sub(lambda match: " " + "\n" * match[0].count("\n"), source)


def shader_uniforms(source: str) -> set[str]:
    names = set()
    for declaration in DECLARATION.findall(without_comments(source)):
        for variable in declaration.split(","):
            match = re.match(r"\s*([A-Za-z_]\w*)", variable)
            if match:
                names.add(match[1])
    return names


def spelling(name: str) -> str:
    return name.replace("_", "").lower()


def main(root: Path = REPO_ROOT) -> int:
    declared = set()
    for shader in (root / "assets" / "shaders").rglob("*"):
        if shader.suffix in {".vert", ".frag", ".glsl"}:
            declared.update(shader_uniforms(shader.read_text(encoding="utf-8")))

    lookups = []
    for path in sorted((root / "render" / "backend").rglob("*")):
        if path.suffix not in {".cpp", ".h"}:
            continue
        source = without_comments(path.read_text(encoding="utf-8"))
        for raw in RAW_STRING.finditer(source):
            declared.update(shader_uniforms(raw[2]))
        relative = path.relative_to(root).as_posix()
        for match in LOOKUP.finditer(source):
            line = source.count("\n", 0, match.start("name")) + 1
            optional = match["call"] == "optional_uniform_handle"
            lookups.append((relative, line, match["name"], optional))

    if not declared or not lookups:
        print("Validation needs both shader declarations and literal backend lookups.")
        return 1

    spellings = {spelling(name): name for name in sorted(declared)}
    errors = 0
    for path, line, name, optional in lookups:
        if name in declared:
            continue
        suggestion = spellings.get(spelling(name))
        # Optional handles can target features absent from every shader variant.
        if optional and not suggestion:
            continue
        hint = f" (did you mean '{suggestion}'?)" if suggestion else ""
        print(f"{path}:{line}: unknown uniform '{name}'{hint}")
        errors += 1

    print(
        f"Checked {len(lookups)} literal lookups against {len(declared)} "
        f"distinct shader uniforms. Found {errors} errors."
    )
    return int(errors != 0)


if __name__ == "__main__":
    sys.exit(main())
