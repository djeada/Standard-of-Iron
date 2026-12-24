#!/usr/bin/env python3
"""OpenGL 3.3 Core Profile Requirements Validation

Checks that the codebase cannot accidentally regress from OpenGL 3.3 Core
Profile to Compatibility Profile or GLSL ES shaders.  No display or GPU
required — safe to run as a static analysis step on any CI runner.

OpenGL 3.3 Core is what every computer gets, however new its driver: there is no
second path for better ones.  Whatever only some drivers run, nobody sees fail or
crawl on the machines the game is tested on.

Checks:
  1. Every shader is a vertex or fragment shader and starts with
     '#version 330 core'.
  2. Entry points must request the preferred 4.5 Core context (4.1 on macOS)
     while keeping the portable renderer floor explicitly at 3.3 Core.
  3. Every shader must be compiled into assets.qrc.
  4. OpenGL 4.x entry points (compute dispatch, indirect draws, immutable
     storage, SSBO/image bindings) are not used anywhere, and no shader include
     uses a 4.30 feature.
  5. Every release workflow must execute the packaged renderer self-test, and
     must assert the driver actually granted the 3.3 Core floor.  Requesting a
     context is not the same as getting one: macOS caps OpenGL at 4.1 and can
     hand back a 2.1 compatibility context, which draws nothing.

Usage:
    python3 scripts/validate_opengl_requirements.py
"""

import re
import sys
from pathlib import Path


def find_shaders(shader_dir: Path) -> list[Path]:
    return sorted(
        path
        for path in shader_dir.glob("*")
        if path.suffix in {".vert", ".frag", ".comp", ".geom", ".tesc", ".tese"}
    )


def check_shader_versions(shader_dir: Path) -> list[str]:
    shaders = find_shaders(shader_dir)
    if not shaders:
        return [f"No shaders found in {shader_dir}"]
    errors: list[str] = []
    for path in shaders:
        if path.suffix not in {".vert", ".frag"}:
            errors.append(f"  {path.name}: only vertex and fragment shaders are used")
            continue
        lines = path.read_text(encoding="utf-8").splitlines()
        first = lines[0].strip() if lines else ""
        if first != "#version 330 core":
            errors.append(
                f"  {path.name}: first line is '{first}'"
                f" — expected '#version 330 core'."
            )
    return errors


GL4_API_PATTERN = re.compile(
    r"glDispatchCompute|glMemoryBarrier|glDraw(?:Elements|Arrays)Indirect"
    r"|glMultiDraw(?:Elements|Arrays)Indirect|glBufferStorage|glTexStorage[123]D"
    r"|glBindImageTexture|GL_SHADER_STORAGE_BUFFER|glCopyImageSubData"
    r"|glClearBufferData|GL_MAP_PERSISTENT_BIT"
)
GL43_INCLUDE_PATTERN = re.compile(
    r"layout\s*\(\s*(?:std430|binding)|^\s*buffer\s|imageLoad|imageStore"
    r"|atomicAdd|gl_GlobalInvocationID",
    re.MULTILINE,
)


def check_no_gl4_api(root: Path, shader_dir: Path) -> list[str]:
    errors: list[str] = []
    for top in ("render", "ui", "app", "tools/arena"):
        for path in sorted((root / top).rglob("*")):
            if path.suffix not in {".cpp", ".h"}:
                continue
            match = GL4_API_PATTERN.search(path.read_text(encoding="utf-8"))
            if match:
                errors.append(
                    f"  {path.relative_to(root)}: uses {match.group(0)}, which is not"
                    f" part of OpenGL 3.3"
                )
    include_dir = shader_dir / "include"
    for include in sorted(include_dir.glob("*.glsl")):
        text = include.read_text(encoding="utf-8")
        if "#version" in text:
            errors.append(
                f"  include/{include.name}: an include must not declare #version"
            )
        if GL43_INCLUDE_PATTERN.search(text):
            errors.append(f"  include/{include.name}: needs GLSL 4.30")
    return errors


def check_context_policy(root: Path) -> list[str]:
    errors: list[str] = []
    requirements = root / "render/gl/context_requirements.h"
    if not requirements.exists():
        return ["render/gl/context_requirements.h not found"]
    policy = requirements.read_text(encoding="utf-8")
    for declaration in (
        "required{3, 3}",
        "preferred{4, 5}",
        "apple_maximum{4, 1}",
    ):
        if declaration not in policy:
            errors.append("render/gl/context_requirements.h: missing " + declaration)

    for relative in ("main.cpp", "tools/arena/main.cpp"):
        source = root / relative
        if not source.exists():
            errors.append(f"{relative} not found")
            continue
        content = source.read_text(encoding="utf-8")
        if "CompatibilityProfile" in content:
            errors.append(
                f"{relative}: QSurfaceFormat::CompatibilityProfile is present."
                " All render classes derive from QOpenGLFunctions_3_3_Core and"
                " require Core Profile — do not override to CompatibilityProfile."
            )
        for requirement in (
            "ContextRequirements::preferred",
            "ContextRequirements::apple_maximum",
        ):
            if requirement not in content:
                errors.append(f"{relative}: missing {requirement}")
        if (
            ".setVersion(" not in content
            or ".major" not in content
            or ".minor" not in content
        ):
            errors.append(
                f"{relative}: does not apply the selected OpenGL context version"
            )
    return errors


def check_embedded_shaders(root: Path, shader_dir: Path) -> list[str]:
    qrc = root / "assets.qrc"
    if not qrc.exists():
        return ["assets.qrc not found"]
    content = qrc.read_text(encoding="utf-8")
    return [
        f"  {path.name}: missing from assets.qrc"
        for path in find_shaders(shader_dir)
        if f"<file>assets/shaders/{path.name}</file>" not in content
    ]


def check_release_renderer_self_tests(root: Path) -> list[str]:
    errors: list[str] = []
    main_content = (root / "main.cpp").read_text(encoding="utf-8") + (
        root / "app" / "bootstrap" / "self_test_driver.cpp"
    ).read_text(encoding="utf-8")
    for marker in ("--renderer-self-test", "SOI_RENDERER_SELF_TEST: PASS"):
        if marker not in main_content:
            errors.append(f"main.cpp: missing renderer self-test marker {marker!r}")

    for platform in ("windows", "macos", "linux"):
        workflow = root / ".github" / "workflows" / f"build-{platform}.yml"
        if not workflow.exists():
            errors.append(f"{workflow.relative_to(root)} not found")
            continue
        content = workflow.read_text(encoding="utf-8")
        if "--release-self-test" not in content:
            errors.append(
                f"{workflow.relative_to(root)}: packaged release self-test missing"
            )
        if "SOI_RENDERER_SELF_TEST: PASS" not in content:
            errors.append(
                f"{workflow.relative_to(root)}: strict PASS marker check missing"
            )
        if "SOI_GL_FLOOR: PASS" not in content:
            errors.append(
                f"{workflow.relative_to(root)}: does not assert the OpenGL 3.3"
                " Core floor was actually granted"
            )
        tier_marker = (
            "SOI_GL_TIER_41: PASS" if platform == "macos" else "SOI_GL_TIER_45: PASS"
        )
        if tier_marker not in content:
            errors.append(
                f"{workflow.relative_to(root)}: missing preferred context check "
                f"{tier_marker!r}"
            )

        if platform == "windows":
            for marker in (
                "MESA_DIST_VERSION",
                "MESA_DIST_SHA256",
                "mesa-dist-win/releases/download",
                "libgallium_wgl.dll",
                "GALLIUM_DRIVER",
            ):
                if marker not in content:
                    errors.append(
                        f"{workflow.relative_to(root)}: modern Mesa fallback is "
                        f"missing {marker!r}"
                    )

    for marker in ("GALLIUM_DRIVER", "llvmpipe"):
        if marker not in main_content:
            errors.append(f"main.cpp: software fallback is missing {marker!r}")
    return errors


def main() -> int:
    root = Path(__file__).resolve().parent.parent
    shader_dir = root / "assets" / "shaders"

    print("=== OpenGL 3.3 Core Profile Requirements ===")
    total_errors: list[str] = []

    shaders = find_shaders(shader_dir)
    print(f"\n[1/5] Shader GLSL version headers  ({len(shaders)} files)")
    errs = check_shader_versions(shader_dir)
    if errs:
        total_errors.extend(errs)
        for e in errs:
            print(f"  FAIL {e}")
    else:
        print(f"  OK   {len(shaders)} shaders declare '#version 330 core'")

    print("\n[2/5] Surface format profile  (entry points)")
    errs = check_context_policy(root)
    if errs:
        total_errors.extend(errs)
        for e in errs:
            print(f"  FAIL {e}")
    else:
        print("  OK   Core Profile, OpenGL 4.5 preferred with Apple's 4.1 ceiling")

    print("\n[3/5] Embedded shader resources  (assets.qrc)")
    errs = check_embedded_shaders(root, shader_dir)
    if errs:
        total_errors.extend(errs)
        for e in errs:
            print(f"  FAIL {e}")
    else:
        print(f"  OK   all {len(shaders)} shaders are embedded")

    print("\n[4/5] OpenGL 4.x entry points stay in one file")
    errs = check_no_gl4_api(root, shader_dir)
    if errs:
        total_errors.extend(errs)
        for e in errs:
            print(f"  FAIL {e}")
    else:
        print("  OK   a 3.3-only driver never reaches a 4.x call or 4.30 include")

    print("\n[5/5] Packaged renderer self-tests  (release workflows)")
    errs = check_release_renderer_self_tests(root)
    if errs:
        total_errors.extend(errs)
        for e in errs:
            print(f"  FAIL {e}")
    else:
        print("  OK   Windows, macOS and Linux require a presented gameplay frame")

    print()
    if total_errors:
        print(f"FAILED — {len(total_errors)} error(s).")
        return 1
    print("PASSED — OpenGL 3.3 Core Profile requirements satisfied.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
