#!/usr/bin/env python3
"""Fail the build when OpenGL leaks out of the renderer.

OpenGL belongs to render/gl (handles and wrappers) and render/backend
(pipelines, executors, the campaign map renderer). Everything above them -- the
app, the UI, the game, the shared scene types -- talks to the renderer through
GL-free interfaces. Three things are checked in the production code outside
render/ (app/, ui/, game/, scene/, animation/, utils/, steam/ and main.cpp):

  * it includes nothing from render/gl or render/backend except the door
    headers in DOORS, which name no GL type themselves (check-render-layers.py
    keeps the render-side doors GL-free);
  * it includes a Qt OpenGL header only in a window host listed in HOSTS, and
    only the headers listed for that host: a Qt Quick item has to hand Qt a
    framebuffer, and the process has to request a context, but no host owns a
    shader, buffer, vertex array or texture of its own;
  * it calls a gl*/wgl* function only in a host listed with calls allowed.

tools/ and tests/ are not checked: they are developer hosts that read pixels
back and poke the driver on purpose.

  usage: check-gl-confinement.py [repo-root]
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

CHECKED_FOLDERS = ("app", "ui", "game", "scene", "animation", "utils", "steam")
CHECKED_FILES = ("main.cpp",)
SOURCE_SUFFIXES = (".h", ".cpp")

# GL-free headers in render/gl and render/backend that code above the renderer
# may include.
DOORS: dict[str, str] = {
    "render/backend/render_backend_factory.h": "creates a backend, probes the context",
    "render/backend/campaign_map/campaign_map.h": "the campaign map behind a GL-free face",
    "render/gl/context_requirements.h": "the version numbers a context is asked for",
}


class Host:
    def __init__(self, reason: str, headers: tuple[str, ...], calls: bool = False):
        self.reason = reason
        self.headers = headers
        self.calls = calls


FBO_ITEM = (
    "QOpenGLContext",
    "QOpenGLFramebufferObject",
    "QOpenGLFramebufferObjectFormat",
)

HOSTS: dict[str, Host] = {
    "main.cpp": Host(
        "requests the default surface format and checks the context Qt made",
        ("QOpenGLContext", "QOpenGLFunctions"),
    ),
    "app/bootstrap/windows_gl_probe.cpp": Host(
        "probes the driver through WGL before Qt starts, to pick a fallback",
        (),
        calls=True,
    ),
    "ui/gl_view.h": Host(
        "the battlefield Qt Quick item blits software frames",
        ("QOpenGLTextureBlitter",),
    ),
    "ui/gl_view.cpp": Host(
        "the battlefield Qt Quick item: hands Qt a framebuffer and blits the"
        " software rasteriser's frame",
        FBO_ITEM
        + (
            "QOpenGLDebugLogger",
            "QOpenGLFunctions",
            "QOpenGLTexture",
            "QOpenGLTextureBlitter",
            "qopenglcontext",
            "qopenglframebufferobject",
        ),
        calls=True,
    ),
    "ui/campaign_map_view.cpp": Host(
        "the campaign map Qt Quick item hands Qt a framebuffer", FBO_ITEM
    ),
    "ui/commander_portrait_view.cpp": Host(
        "the commander portrait Qt Quick item hands Qt a framebuffer", FBO_ITEM
    ),
    "ui/commander_portrait_scenes.cpp": Host(
        "warms portrait scenes in an offscreen framebuffer and restores the"
        " binding Qt had",
        FBO_ITEM + ("QOpenGLFunctions",),
        calls=True,
    ),
}

RENDER_INTERNAL = re.compile(
    r'^\s*#\s*include\s*"(?:\.\./)*(render/(?:gl|backend)/[^"]+)"'
)
QT_GL_INCLUDE = re.compile(
    r"^\s*#\s*include\s*<(QOpenGL\w*|QtOpenGL\w*|qopengl\w*)(?:\.h)?>"
)
GL_CALL = re.compile(r"(?<![\w.])(?:\w+(?:->|\.))?w?gl[A-Z][A-Za-z0-9]*\s*\(")
COMMENT = re.compile(r"//.*$")


def sources(root: Path) -> list[Path]:
    found: list[Path] = []
    for folder in CHECKED_FOLDERS:
        directory = root / folder
        if directory.is_dir():
            found.extend(p for p in directory.rglob("*") if p.suffix in SOURCE_SUFFIXES)
    found.extend(root / name for name in CHECKED_FILES if (root / name).is_file())
    return sorted(found)


def check(root: Path) -> list[str]:
    problems: list[str] = []
    for source in sources(root):
        relative = source.relative_to(root).as_posix()
        host = HOSTS.get(relative)
        in_block_comment = False
        for number, line in enumerate(
            source.read_text(errors="replace").splitlines(), 1
        ):
            code = line
            if in_block_comment:
                if "*/" not in code:
                    continue
                code = code.split("*/", 1)[1]
                in_block_comment = False
            if "/*" in code and "*/" not in code.split("/*", 1)[1]:
                in_block_comment = True
                code = code.split("/*", 1)[0]
            code = COMMENT.sub("", code)

            internal = RENDER_INTERNAL.match(line)
            if internal is not None and internal.group(1) not in DOORS:
                problems.append(
                    f"{relative}:{number}: includes {internal.group(1)}; outside render/ "
                    "only the GL-free door headers may be included"
                )
                continue
            qt_gl = QT_GL_INCLUDE.match(line)
            if qt_gl is not None:
                header = qt_gl.group(1)
                if host is None:
                    problems.append(
                        f"{relative}:{number}: includes <{header}>; only a window "
                        "host listed in HOSTS may include Qt OpenGL"
                    )
                elif header not in host.headers:
                    problems.append(
                        f"{relative}:{number}: includes <{header}>, which this "
                        f"host is not allowed ({', '.join(host.headers) or 'none'}); "
                        "GL objects belong in render/backend"
                    )
                continue
            if GL_CALL.search(code) is not None and (host is None or not host.calls):
                problems.append(
                    f"{relative}:{number}: calls OpenGL directly; put it behind "
                    "render/backend"
                )
    for listed in sorted(HOSTS):
        if not (root / listed).is_file():
            problems.append(f"{listed}: listed in HOSTS but missing")
    for door in sorted(DOORS):
        if not (root / door).is_file():
            problems.append(f"{door}: listed in DOORS but missing")
    return problems


def main(argv: list[str]) -> int:
    root = (
        Path(argv[1]).resolve()
        if len(argv) > 1
        else Path(__file__).resolve().parent.parent
    )
    problems = check(root)
    if problems:
        print("OpenGL outside the renderer:")
        for problem in problems:
            print(f"  {problem}")
        print(f"{len(problems)} violation(s). See {Path(__file__).name}.")
        return 1
    print(
        f"GL confinement: OpenGL stays in render/gl and render/backend "
        f"({len(HOSTS)} window hosts, {len(DOORS)} door headers)"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
