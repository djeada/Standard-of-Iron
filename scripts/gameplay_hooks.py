#!/usr/bin/env python3
"""Capture versioned five-second gameplay hooks through Arena and the game's film mode."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BIN = ROOT / "build/bin"
FILM = ROOT / "tools/arena/promos/film"
RECIPES = FILM.parent / "hooks/recipes.json"


def read(path):
    return json.loads(path.read_text(encoding="utf-8"))


def write(path, data):
    path.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")


def validate(book):
    if (book["version"], book["fps"], book["seconds"], book["audio"]) != (
        1,
        60,
        5,
        "none",
    ):
        raise ValueError("Expected five seconds of silent 60 fps footage (recipe v1)")
    if book["outputs"] != {"wide": [1920, 1080], "vertical": [1080, 1920]} or book[
        "overlays"
    ] != ["clean", "gameplay"]:
        raise ValueError("Both native aspect ratios and HUD variants are required")
    names = set()
    for hook in book["hooks"]:
        name = hook["name"]
        if not re.fullmatch("[a-z][a-z0-9_]*", name) or name in names:
            raise ValueError(f"Invalid or duplicate hook name {name!r}")
        names.add(name)
        if (
            not hook["caption"].strip()
            or not hook["start"] >= 0
            or not isinstance(hook["seed"], int)
        ):
            raise ValueError(f"{name} needs a caption, start time and seed")
        if "scenario" in hook:
            keys = hook["camera"]
            if not hook["focus"] or [k["time"] for k in keys] != [0, book["seconds"]]:
                raise ValueError(f"{name} needs a camera spanning the whole take")
        else:
            mission = read(FILM / hook["mission"])
            if (
                mission["map_path"] != hook["map"]
                or read(FILM / hook["map"])["biome"]["seed"] != hook["seed"]
            ):
                raise ValueError(f"{name} mission or map seed has drifted")
            actions = read(FILM / hook["actions"])
            end = hook["start"] + book["seconds"]
            if actions["version"] != 1 or not any(
                hook["start"] <= a["at"] < end and not a["action"].startswith("camera_")
                for a in actions["actions"]
            ):
                raise ValueError(f"{name} needs a player action during the take")
            if any(
                a["action"] in {"game_speed", "spectate", "pause", "hide_hud"}
                and a["at"] < end
                for a in actions["actions"]
            ):
                raise ValueError(
                    f"{name} changes speed, visibility or HUD during capture"
                )


def make_spec(book, hook, overlay):
    width, height = book["outputs"]["wide"]
    shot = {**hook, "duration": book["seconds"]}
    if "scenario" in hook:
        # Change only the lens for the second take. Arena records both from
        # the same world pass and writes a camera sidecar for each frame.
        w, h = book["outputs"]["vertical"]
        shot["vertical"] = {
            "width": w,
            "height": h,
            "camera": [
                {**k, "distance": round(k["distance"] * 1.25, 2)}
                for k in hook["camera"]
            ],
        }
    return {
        "id": hook["name"],
        "width": width,
        "height": height,
        "fps": book["fps"],
        "audio": False,
        "record_music": False,
        "gameplay_ui": overlay == "gameplay",
        "shots": [shot],
    }


def verify_replay(log):
    if "SOI_REPLAY_VERIFY: FAIL" in log or not re.search(
        r"SOI_REPLAY_VERIFY: PASS - [1-9]\d* commands, [1-9]\d* digests matched", log
    ):
        raise ValueError("Replay has no verified player commands and matching digests")


def capture_mission(folder, book, hook, overlay, width, height):
    folder.mkdir()
    for key in ("mission", "map"):
        shutil.copyfile(FILM / hook[key], folder / hook[key])
    fixture = read(FILM / hook["actions"])
    if overlay == "clean":
        fixture["actions"].insert(0, {"at": 0.001, "action": "hide_hud"})
    write(folder / "actions.json", fixture)
    replay = folder / "match.soireplay"
    subprocess.run(
        [
            ROOT / "scripts/film-game.sh",
            folder / "take.mp4",
            "--mission-file",
            folder / hook["mission"],
            "--action-fixture",
            folder / "actions.json",
            "--fps",
            str(book["fps"]),
            "--size",
            f"{width}x{height}",
            "--seconds",
            str(book["seconds"]),
            "--start",
            str(hook["start"]),
            "--keep-frames",
            "--",
            "--record-replay",
            replay,
        ],
        cwd=ROOT,
        check=True,
    )
    frames = folder / "take.frames"
    if "hide_hud found no HUD" in (frames / "game.log").read_text(errors="replace"):
        raise ValueError("The clean take still has the HUD")
    # Reject empty/truncated recordings even if the process exits normally.
    log = folder / "replay.log"
    with log.open("w") as stream:
        subprocess.run(
            [BIN / "standard_of_iron", "--replay", replay, "--replay-verify"],
            cwd=BIN,
            env={**os.environ, "XDG_CONFIG_HOME": str(frames / ".cfg")},
            stdout=stream,
            stderr=subprocess.STDOUT,
            check=True,
            timeout=300,
        )
    verify_replay(log.read_text(errors="replace"))
    film = read(frames / "film.json")
    if film["frames"] != book["fps"] * book["seconds"]:
        raise ValueError("Film capture ended early")
    write(
        folder / "shots.json",
        {
            **film,
            "shots": [
                {
                    "name": hook["name"],
                    "clip": "take.mp4",
                    "clip_seconds": film["seconds"],
                }
            ],
        },
    )
    for path in frames.glob("frame_*.png"):
        path.unlink()


def verify_output(path, dims, book):
    result = subprocess.check_output(
        [
            "ffprobe",
            "-v",
            "error",
            "-show_entries",
            "stream=codec_type,width,height,nb_frames,duration,avg_frame_rate",
            "-of",
            "json",
            path,
        ]
    )
    streams = json.loads(result)["streams"]
    if len(streams) != 1 or streams[0]["codec_type"] != "video":
        raise ValueError(f"{path} expected a silent video")
    video = streams[0]
    if (
        [video["width"], video["height"]] != dims
        or int(video["nb_frames"]) != book["seconds"] * book["fps"]
        or video["avg_frame_rate"] != f'{book["fps"]}/1'
        or abs(float(video["duration"]) - book["seconds"]) > 0.001
    ):
        raise ValueError(f"{path} did not match the output contract: {video}")


def capture(book, hook, overlay, out):
    folder = out / f'{hook["name"]}-{overlay}'
    folder.mkdir(parents=True, exist_ok=False)
    spec = make_spec(book, hook, overlay)
    spec_path = folder / "spec.json"
    write(spec_path, spec)
    arena = "scenario" in hook
    binary = BIN / ("arena_app" if arena else "standard_of_iron")
    with binary.open("rb") as stream:
        sha = hashlib.file_digest(stream, "sha256").hexdigest()
    write(
        folder / "source.json",
        {
            "recipe": hook,
            "overlay": overlay,
            "revision": subprocess.check_output(
                ["git", "rev-parse", "HEAD"], cwd=ROOT, text=True
            ).strip(),
            "binary": binary.name,
            "sha256": sha,
        },
    )
    if arena:
        subprocess.run(
            [binary, "--promo-spec", spec_path, "--promo-out", folder],
            cwd=ROOT,
            check=True,
        )
    for aspect, dims in book["outputs"].items():
        clips = folder / (spec["id"] if arena else aspect)
        variant = []
        if arena:
            if aspect == "vertical":
                variant = ["--variant", aspect]
        else:
            capture_mission(clips, book, hook, overlay, *dims)
        video = folder / f"{aspect}.mp4"
        subprocess.run(
            [
                sys.executable,
                ROOT / "scripts/promo-edit.py",
                "--spec",
                spec_path,
                "--clips",
                clips,
                "--out",
                video,
                "--audio",
                book["audio"],
                *variant,
            ],
            cwd=ROOT,
            check=True,
        )
        verify_output(video, dims, book)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--check", action="store_true", help="Validate all recipes without a display"
    )
    parser.add_argument(
        "--hook", action="append", help="Select a hook, repeat to select several"
    )
    parser.add_argument(
        "--overlay", choices=["clean", "gameplay"], help="Default captures both"
    )
    parser.add_argument("--out", type=Path, default=ROOT / "artifacts/hooks")
    args = parser.parse_args()
    book = read(RECIPES)
    validate(book)
    hooks = {h["name"]: h for h in book["hooks"]}
    if unknown := set(args.hook or []) - hooks.keys():
        parser.error(f"Unknown hooks {sorted(unknown)}. Choose from {', '.join(hooks)}")
    if args.check:
        print("Checked hooks", ", ".join(hooks))
        return
    for name in dict.fromkeys(args.hook or hooks):
        for overlay in [args.overlay] if args.overlay else book["overlays"]:
            capture(book, hooks[name], overlay, args.out.resolve())


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError, subprocess.SubprocessError) as error:
        sys.exit(f"gameplay_hooks: {error}")
