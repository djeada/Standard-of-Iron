#!/usr/bin/env python3
"""QML entry points must not read simulation state directly.

Three threads share the world: the Qt GUI thread runs QML, a simulation thread
runs `GameEngine::simulate` and `GameEngine::update_presentation` under
`GameEngine::m_frame_mutex`, and the scene-graph render thread runs
`GameEngine::render`. QML has no lock of its own: a `Q_INVOKABLE` or a
`Q_PROPERTY READ` runs on the GUI thread the moment a binding re-evaluates or a
Timer fires, right in the middle of a render-thread frame.

Reaching the world from there without the frame lock is a data race, and the
failure mode is not a wrong pixel: `ActivityViewModel::pop_combat_damage_events`
drained `CombatFeedbackStore::m_pending` from a 33 ms QML Timer while the render
thread was inside `CombatFeedbackStore::update`, and the render thread walked
off the end of the buffer.

Taking the frame lock on the read path fixes the race but not the cost -- the
lock is held for a whole presentation pass, and measured in a real match the GUI
thread took it about ninety times per rendered frame and blocked for hundreds of
milliseconds in the worst case. So shared state is split three ways:

  * State that genuinely crosses threads as a queue owns its own lock, next to
    the data (`CombatFeedbackStore`, `PlayerFeedbackBus`). Callers cannot get it
    wrong and the GUI thread never waits on frame work.
  * State QML polls every frame is published once per frame by
    `GameEngine::publish_frame_snapshots`, on the thread that already holds the
    frame lock, and read back through `App::Core::Published` (see
    app/core/published.h). Reads never block.
  * Commands -- input handlers that mutate the world -- still take
    `m_host.lock_frame()`. They are user-driven, not per-frame.

This check enforces the first rule of that split: a Q_INVOKABLE or Q_PROPERTY
READ body may not reach world/session/selection state unless it holds the frame
lock. Bodies that only read a published snapshot touch none of it and pass.

It also enforces the converse for periodic work. A QML Timer fires on the GUI
thread whether or not the user did anything, so whatever it reaches must never
*wait* for the frame lock: the simulation holds that lock for its whole tick, and
a GUI thread parked behind it cannot sync the next scene-graph frame. Measured
in a live Aurelia Magna session, a 16 ms hover timer that took the blocking lock
queued the GUI thread 6,625 times for 41 s in seven minutes, and frames whose
render and GPU work took 5-25 ms were presented 60-94 ms apart. Every C++ entry
point reachable from a Timer handler (directly, or through the QML functions it
calls) must therefore use `try_lock_frame()` and skip the work when the
simulation is mid-tick. Mark a genuinely safe body
`// frame-lock-timer-exempt: <reason>`.

The render thread is held to a stricter rule, because `GameEngine::render` runs
*without* the frame lock, alongside the simulation tick. It may read only the
render snapshot, the immutable `PresentationFrame`, and state it owns. Reading
anything else is a use-after-free waiting for the simulation to resize a vector:
the commander telegraph overlay walked the live world and segfaulted mid-mission.
So every engine member named in a render-thread function must appear in
`RENDER_THREAD_MEMBERS` with the reason it is safe, `m_world` may only hand over
the snapshot.

The same line holds in the other direction: the simulation never calls the renderer,
the fog or the rain. A call from a tick lands in the middle of a frame that is being
drawn, and the camera set that way gave every eighteenth picture the wrong shape: the
screen wobbled on every machine and every preset. What the picture needs goes into
`PresentationFrame`, and `BattlefieldPresenter` applies the whole of it before each one.
Only the loaders, which run while nothing is drawn, set the renderer up themselves.

To exempt a body that is genuinely safe, put a reason on it:

    // frame-lock-exempt: reads an atomic snapshot published by the GUI thread

  usage: check-frame-lock.py [repo-root]
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

SOURCES = (
    ("app/viewmodels", None),
    ("app/core", re.compile(r"game_engine.*\.cpp$")),
)


SHARED = re.compile(
    r"""
      m_context\.(?:world|selection|input|cursor|session|visibility|camera
                 |active_camera|camera_controller|commands|production|picking
                 |rts_camera|commander_camera)\b
    | \bm_world\b
    | \bm_session\b
    | \bm_control\b
    | get_system\s*<
    | ->\s*get_entity\s*\(
    | collect_entities_with
    | entities_with\s*[<(]
    """,
    re.VERBOSE,
)

HELD = re.compile(r"lock_frame\s*\(|frame_lock\b|m_frame_mutex")
EXEMPT = re.compile(r"//\s*frame-lock-exempt:")


def qml_surface(header: Path) -> set[str]:
    """Names declared Q_INVOKABLE or exposed as a Q_PROPERTY READ."""
    text = header.read_text(errors="ignore")
    names = {m.group(1) for m in re.finditer(r"Q_INVOKABLE[^;{]*?(\w+)\s*\(", text)}
    names |= {
        m.group(1) for m in re.finditer(r"Q_PROPERTY\([^)]*?\bREAD\s+(\w+)", text, re.S)
    }
    return names


def body_of(text: str, start: int) -> tuple[str, int] | None:
    """Return the brace-matched body that begins at or after `start`."""
    open_at = text.find("{", start)
    if open_at < 0:
        return None
    depth = 0
    for i in range(open_at, len(text)):
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0:
                return text[open_at : i + 1], i
    return None


def definitions(text: str, name: str):
    """Yield (body, line) for every out-of-line definition of `name` in `text`."""
    pattern = re.compile(
        r"\n[\w:<>&*\[\] ]*?\b\w+::" + re.escape(name) + r"\s*\([^;{]*?\{",
        re.S,
    )
    for match in pattern.finditer(text):
        found = body_of(text, match.start())
        if found is None:
            continue
        body, _ = found
        yield body, text.count("\n", 0, match.start()) + 2


PUBLISH_CALL = re.compile(r"(?<!::)\bpublish_frame\s*\(\s*\)")


PUBLISH_DEFINITION = re.compile(r"\bGameEngine::publish_frame_snapshots\s*\([^;{]*\{")


def check_publish_sites(root: Path) -> list[str]:
    findings: list[str] = []
    for directory in ("app", "ui", "tools"):
        base = root / directory
        if not base.is_dir():
            continue
        for source in sorted(base.rglob("*.cpp")):
            text = source.read_text(errors="ignore")
            if not PUBLISH_CALL.search(text):
                continue

            allowed = (0, 0)
            definition = PUBLISH_DEFINITION.search(text)
            if definition is not None:
                found = body_of(text, definition.start())
                if found is not None:
                    allowed = (definition.start(), found[1])

            for match in PUBLISH_CALL.finditer(text):
                if allowed[0] <= match.start() < allowed[1]:
                    continue
                line = text.count("\n", 0, match.start()) + 1
                findings.append(
                    f"{source.relative_to(root)}:{line}: publish_frame() called "
                    "outside GameEngine::publish_frame_snapshots(), where the "
                    "frame lock is not held"
                )
    return findings


def check(root: Path) -> list[str]:
    findings: list[str] = []
    for directory, name_filter in SOURCES:
        base = root / directory
        if not base.is_dir():
            continue
        for source in sorted(base.glob("*.cpp")):
            if name_filter is not None and not name_filter.search(source.name):
                continue
            header = source.with_suffix(".h")
            if not header.exists():

                header = base / (
                    re.sub(r"_[a-z]+\.cpp$", ".cpp", source.name)[:-4] + ".h"
                )
            if not header.exists():
                continue
            surface = qml_surface(header)
            if not surface:
                continue
            text = source.read_text(errors="ignore")
            for name in sorted(surface):
                for body, line in definitions(text, name):
                    if HELD.search(body) or EXEMPT.search(body):
                        continue
                    hit = SHARED.search(body)
                    if hit is None:
                        continue
                    rel = source.relative_to(root)
                    findings.append(
                        f"{rel}:{line}: {name}() reaches {hit.group(0).strip()} "
                        f"from the QML thread without the frame lock"
                    )
    return findings


QML_FUNCTION = re.compile(r"\bfunction\s+(\w+)\s*\(")
QML_TIMER = re.compile(r"\bTimer\s*\{")
QML_CALL = re.compile(r"\b(\w+)\s*\(")
QML_GAME_CALL = re.compile(r"\bgame\.(?:(\w+)\.)?(\w+)\s*\(")
BLOCKING_LOCK = re.compile(
    r"(?<!try_)\block_frame\s*\(|lock_guard<std::recursive_mutex>[^;]*frame_mutex\(\)"
)
TIMER_EXEMPT = re.compile(r"//\s*frame-lock-timer-exempt:")
TIMER_SOURCES = ("app/viewmodels", "app/core")


def timer_reachable_calls(qml: Path) -> set[str]:
    """C++ method names a Timer in `qml` reaches, through same-file functions."""
    text = qml.read_text(errors="ignore")
    functions: dict[str, str] = {}
    for match in QML_FUNCTION.finditer(text):
        found = body_of(text, match.end())
        if found is not None:
            functions[match.group(1)] = found[0]

    methods: set[str] = set()
    for match in QML_TIMER.finditer(text):
        found = body_of(text, match.start())
        if found is None or "onTriggered" not in found[0]:
            continue
        pending = [found[0]]
        seen: set[str] = set()
        while pending:
            chunk = pending.pop()
            for call in QML_GAME_CALL.finditer(chunk):
                methods.add(call.group(2))
            for call in QML_CALL.finditer(chunk):
                name = call.group(1)
                if name in functions and name not in seen:
                    seen.add(name)
                    pending.append(functions[name])
    return methods


def check_timer_paths(root: Path) -> list[str]:
    qml_root = root / "ui" / "qml"
    if not qml_root.is_dir():
        return []
    reached: dict[str, set[str]] = {}
    for qml in sorted(qml_root.rglob("*.qml")):
        for method in timer_reachable_calls(qml):
            reached.setdefault(method, set()).add(str(qml.relative_to(root)))

    findings: list[str] = []
    for directory in TIMER_SOURCES:
        base = root / directory
        if not base.is_dir():
            continue
        for source in sorted(base.glob("*.cpp")):
            text = source.read_text(errors="ignore")
            for method, origins in sorted(reached.items()):
                for body, line in definitions(text, method):
                    if TIMER_EXEMPT.search(body) or "try_lock_frame" in body:
                        continue
                    if BLOCKING_LOCK.search(body) is None:
                        continue
                    findings.append(
                        f"{source.relative_to(root)}:{line}: {method}() waits for the "
                        f"frame lock but a QML Timer reaches it "
                        f"({', '.join(sorted(origins))})"
                    )
    return findings


RENDER_THREAD_SOURCE = "app/core/game_engine.cpp"

RENDER_THREAD_FUNCTIONS = (
    "render",
    "render_effects_pass",
    "prewarm_overlay_gpu_resources",
)

RENDER_THREAD_MEMBERS = {
    "m_renderer": "owned by the render thread",
    "m_presenter": "owned by the render thread",
    "m_presentation_frame": "atomic shared_ptr to an immutable frame",
    "m_world": "checked separately: only hands over the render snapshot",
    "m_session": "binds the WorldView; add no new service to it without synchronising it",
    "m_terrain_scene": "terrain submission, rebuilt only while loading",
    "m_scatter": "guards itself with its own mutex",
    "m_surface": "terrain meshes, rebuilt only while loading",
    "m_features": "terrain meshes, rebuilt only while loading",
    "m_loading_overlay": "load handshake designed for both threads",
    "m_runtime": "loading flag, stable while frames are drawn",
}

ENGINE_MEMBER = re.compile(r"\bm_\w+")
WORLD_USE = re.compile(
    r"\bm_world\b(?!\s*(?:->\s*acquire_render_snapshot\b|\)|;|\|\|))"
)


def check_render_thread(root: Path) -> list[str]:
    source = root / RENDER_THREAD_SOURCE
    if not source.is_file():
        return []
    text = source.read_text(errors="ignore")
    findings: list[str] = []
    for name in RENDER_THREAD_FUNCTIONS:
        found = list(definitions(text, "GameEngine::" + name))
        if not found:
            found = [
                item
                for item in definitions(text, name)
                if f"GameEngine::{name}(" in text
            ]
        if not found:
            findings.append(
                f"{RENDER_THREAD_SOURCE}: render-thread function {name}() not found; "
                "update RENDER_THREAD_FUNCTIONS"
            )
        for body, line in found:
            for member in sorted(set(ENGINE_MEMBER.findall(body))):
                if member not in RENDER_THREAD_MEMBERS:
                    findings.append(
                        f"{RENDER_THREAD_SOURCE}:{line}: {name}() reaches {member} on "
                        "the render thread; publish the value in PresentationFrame"
                    )
            if WORLD_USE.search(body):
                findings.append(
                    f"{RENDER_THREAD_SOURCE}:{line}: {name}() uses the live m_world on "
                    "the render thread; draw from the render snapshot"
                )
    return findings


RENDERER_WRITERS = (
    ("app/core/battlefield_presenter.cpp", "applies a PresentationFrame"),
    ("app/session/", "loads a match while nothing is drawn"),
    ("app/persistence/", "restores a match while nothing is drawn"),
)

RENDERER_WRITE = re.compile(
    r"\b(?:m_)?(?:renderer|fog|rain|boundary_fog|ambient_fog)(?:\.get\(\))?"
    r"\s*(?:->|\.)\s*"
    r"((?:set|clear|configure|update|advance|present|begin|end|pause|resume)\w*)"
    r"\s*\("
)


def check_renderer_writes(root: Path) -> list[str]:
    findings: list[str] = []
    for source in sorted((root / "app").rglob("*.cpp")):
        relative = source.relative_to(root).as_posix()
        if any(relative.startswith(path) for path, _ in RENDERER_WRITERS):
            continue
        text = source.read_text(errors="ignore")
        if relative == RENDER_THREAD_SOURCE:
            for name in RENDER_THREAD_FUNCTIONS:
                for body, _ in definitions(text, name):
                    text = text.replace(body, re.sub(r"[^\n]", " ", body))
        for call in RENDERER_WRITE.finditer(text):
            line = text.count("\n", 0, call.start()) + 1
            findings.append(
                f"{relative}:{line}: {call.group(1)}() changes the renderer from "
                "outside the render thread; publish the value in PresentationFrame"
            )
    return findings


def main() -> int:
    root = Path(sys.argv[1] if len(sys.argv) > 1 else ".").resolve()
    render_findings = check_render_thread(root)
    if render_findings:
        print("Render thread reading unsynchronised state:\n")
        for finding in render_findings:
            print(f"  {finding}")
        print(
            f"\n{len(render_findings)} unsafe render-thread read(s). The render "
            "thread holds no frame lock."
        )
        return 1
    write_findings = check_renderer_writes(root)
    if write_findings:
        print("The renderer is changed while it may be drawing:\n")
        for finding in write_findings:
            print(f"  {finding}")
        return 1
    timer_findings = check_timer_paths(root)
    if timer_findings:
        print("QML Timers reaching a blocking frame lock:\n")
        for finding in timer_findings:
            print(f"  {finding}")
        print(
            f"\n{len(timer_findings)} periodic entry point(s) wait on the simulation. "
            "Use `m_host.try_lock_frame()` and skip the work when it is not "
            "owned, or mark the body `// frame-lock-timer-exempt: <reason>`."
        )
        return 1
    findings = check(root) + check_publish_sites(root)
    if findings:
        print("QML entry points touching simulation state without the frame lock:\n")
        for finding in findings:
            print(f"  {finding}")
        print(
            f"\n{len(findings)} unguarded entry point(s). Take "
            "`m_host.lock_frame()` at the top of the body, or mark it "
            "`// frame-lock-exempt: <reason>` if it is genuinely safe."
        )
        return 1
    print("✓ Every QML entry point that touches simulation state holds the frame lock")
    print(
        "✓ The render thread reads only snapshots, published frames and its own state"
    )
    print("✓ Only the presenter and the loaders change the renderer")
    return 0


if __name__ == "__main__":
    sys.exit(main())
