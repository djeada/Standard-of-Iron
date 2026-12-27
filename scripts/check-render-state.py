#!/usr/bin/env python3
"""Fail when a renderer file asks the driver about its state, or changes it unseen.

Asking (glIsEnabled, glGet*) can stop the processor until the driver's own thread
has caught up. The renderer used to do it several hundred times a frame, which
cost slow machines more than the drawing itself. render/gl/render_state.* now
remembers what was last set, so nobody has to ask -- and that only works while
every change goes through it.

Checked: every source file in render/ except

  * render/gl/render_state.*, which makes the calls for everybody;
  * render/backend/campaign_map/, which draws whole frames of its own, sets
    everything it needs and never asks.

LIMITS lists the questions about the machine rather than its state (how many
texels a buffer texture may hold). They are asked once and stay allowed.

Also checked: every glDraw* call is reported with tally_draw(). That call is what
notices a program being drawn for the first time in the middle of a battle, when
the driver may stop the frame to finish compiling it.

  usage: check-render-state.py [repo-root]
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

FOLDER = "render"
SOURCE_SUFFIXES = (".h", ".cpp")
EXEMPT = ("render/gl/render_state.", "render/backend/campaign_map/")

# State the RenderState object keeps, and the call that belongs there instead.
CHANGES: dict[str, str] = {
    "glEnable": "enable()",
    "glDisable": "disable()",
    "glDepthMask": "set_depth_write()",
    "glDepthFunc": "set_depth_func()",
    "glBlendFunc": "set_blend_func()",
    "glBlendFuncSeparate": "set_blend_func()",
    "glBlendEquation": "set_blend_equation()",
    "glCullFace": "set_cull_face()",
    "glFrontFace": "set_front_face()",
    "glPolygonOffset": "set_polygon_offset()",
    "glPolygonMode": "set_polygon_mode()",
    "glViewport": "set_viewport()",
    "glBindFramebuffer": "bind_framebuffer()",
}
QUESTIONS = (
    "glIsEnabled",
    "glGetBooleanv",
    "glGetFloatv",
    "glGetIntegerv",
    "glGetInteger64v",
    "glGetDoublev",
)

DRAWS = re.compile(r"(?<!\w)glDraw(?:Arrays|Elements|RangeElements)\w*\s*\(")
TALLY = "tally_draw("
TALLY_WITHIN_LINES = 14

LIMITS = re.compile(r"GL_(?:MAX_\w+|\w+_ALIGNMENT|MAJOR_VERSION|MINOR_VERSION)\b")

# Uses the object cannot express: file, the text on the line, and why.
ALLOWED: tuple[tuple[str, str, str], ...] = (
    (
        "render/backend/directional_shadow_pass.cpp",
        "GL_READ_FRAMEBUFFER",
        "copies the cached shadow layer: only the read side changes",
    ),
    (
        "render/gl/shader.cpp",
        "GL_CURRENT_PROGRAM",
        "pins sampler units once after a link and puts the caller's program back",
    ),
)

# Draws that bake something once while loading, with their reason.
UNTALLIED = {
    "render/gl/surface_textures.cpp": "bakes the surface textures while loading",
    "render/gl/terrain_noise_atlas.cpp": "bakes the ground's noise while loading",
}

CALL = re.compile(
    r"(?<!\w)("
    + "|".join(sorted((*CHANGES, *QUESTIONS), key=len, reverse=True))
    + r")\s*\("
)
COMMENT = re.compile(r"//.*$")


def allowed(relative: str, line: str) -> bool:
    return any(relative == file and text in line for file, text, _ in ALLOWED)


def untallied_draws(relative: str, lines: list[str]) -> list[str]:
    if relative in UNTALLIED:
        return []
    problems = []
    for index, line in enumerate(lines):
        if DRAWS.search(COMMENT.sub("", line)) is None:
            continue
        if not any(
            TALLY in after for after in lines[index : index + TALLY_WITHIN_LINES]
        ):
            problems.append(
                f"{relative}:{index + 1}: a draw nobody counts; follow it with "
                "tally_draw() from render/gl/draw_tally.h"
            )
    return problems


def check(root: Path) -> list[str]:
    problems: list[str] = []
    for source in sorted((root / FOLDER).rglob("*")):
        relative = source.relative_to(root).as_posix()
        if source.suffix not in SOURCE_SUFFIXES or relative.startswith(EXEMPT):
            continue
        lines = source.read_text(errors="replace").splitlines()
        problems += untallied_draws(relative, lines)
        for number, line in enumerate(lines, 1):
            call = CALL.search(COMMENT.sub("", line))
            if call is None or allowed(relative, line):
                continue
            name = call.group(1)
            if name in CHANGES:
                problems.append(
                    f"{relative}:{number}: {name} behind the renderer's back; use "
                    f"render_state().{CHANGES[name]}"
                )
            elif LIMITS.search(line) is None:
                problems.append(
                    f"{relative}:{number}: {name} asks the driver and can stall the "
                    "frame; read it from render_state()"
                )
    for file, text, _ in ALLOWED:
        path = root / file
        if not path.is_file() or text not in path.read_text(errors="replace"):
            problems.append(f"{file}: listed in ALLOWED for {text}, which it lacks")
    return problems


def main(argv: list[str]) -> int:
    root = (
        Path(argv[1]).resolve()
        if len(argv) > 1
        else Path(__file__).resolve().parent.parent
    )
    problems = check(root)
    if problems:
        print("Driver state used outside render/gl/render_state:")
        for problem in problems:
            print(f"  {problem}")
        print(f"{len(problems)} violation(s). See {Path(__file__).name}.")
        return 1
    print("Render state: every change and read goes through it, every draw is counted")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
