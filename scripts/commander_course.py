#!/usr/bin/env python3
"""Film the commander proving ground, preserving the inputs and observed outcomes."""

import argparse
import csv
import hashlib
import json
import platform
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FEEL = ROOT / "tools/arena/feel"
GAME = ROOT / "build/bin/standard_of_iron"
FPS = 60
SEED = "5eed5eed5eed5eed"
ISSUE = "https://github.com/djeada/Standard-of-Iron/issues/1641"


def read(path):
    return json.loads(path.read_text(encoding="utf-8"))


def write(path, data):
    path.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")


def prepare(directory, route):
    """Reset the mission for each approach. No in-match teleport or state edits."""
    directory.mkdir()
    level = read(FEEL / "course.map.json")
    player = level["spawns"][0]
    if player["type"] != "roman_veteran_consul" or player["player_id"] != 1:
        raise ValueError("the first spawn must be Scipio")
    x, z = route["start"]
    player.update(x=x, z=z)
    level["camera"]["center"] = [x, 0, z]
    write(directory / "course.map.json", level)
    shutil.copyfile(FEEL / "course.mission.json", directory / "course.mission.json")
    shutil.copyfile(
        FEEL / f"{route['fixture']}.action.json", directory / "input.action.json"
    )


def inspect_trace(name, route, samples):
    """Fail closed on missed ticks, refused actions and incomplete crossings."""
    if len(samples) != route["seconds"] * FPS:
        raise ValueError("wrong number of frames")
    if any(s["frame"] != i or s["seed"] != SEED for i, s in enumerate(samples)):
        raise ValueError("unexpected frame index or match seed")
    # Hit stop can repeat a tick. At 1x and 60 fps a tick may never be skipped.
    if any(
        b["tick"] - a["tick"] not in (0, 1)
        for a, b in zip(samples, samples[1:], strict=False)
    ):
        raise ValueError("missing or reordered simulation tick")
    direct = [s for s in samples if s["active"]]
    if not direct or samples[0]["active"] or samples[-1]["active"]:
        raise ValueError("missing RTS to commander to RTS transition")
    traces = [s["commander"] for s in direct]
    for a, b in zip(direct, direct[1:], strict=False):
        if (
            b["commander"]["sequence"] - a["commander"]["sequence"]
            != b["tick"] - a["tick"]
        ):
            raise ValueError("stale or missing commander tick")
    motors = [t["motor"] for t in traces]
    combat = [t["combat"] for t in traces]
    start = motors[0]["position"]
    if any(
        abs(start[index] + 63.5 - cell) > 1
        for index, cell in zip((0, 2), route["start"], strict=True)
    ):
        raise ValueError("unexpected commander start")
    max_z = max(m["position"][2] + 63.5 for m in motors)
    max_y = max(m["position"][1] for m in motors)
    wall_height = max(s["wall_elevation"] for s in direct)
    crossed_water = any(s["ford_depth"] > 0 for s in direct)
    crossed_deck = any(s["on_bridge"] for s in direct)
    damage = max(c["damaging_contacts"] for c in combat)
    attacked = any(c["action_running"] for c in combat)
    guarded = any(c["guard_active"] for c in combat)
    dodged = any(m["displacement_source"] == "dodge_roll" for m in motors)
    checkpoints = {
        "gate": max_z > 41
        and any(t["input"]["jump_consumed_sequence"] > 0 for t in traces)
        and any(not m["grounded"] for m in motors)
        and motors[-1]["grounded"],
        "stairs": wall_height > 1.8,
        "bridge": crossed_deck and not crossed_water and max_z > 89 and max_y > 1,
        "ford": crossed_water and not crossed_deck and max_z > 69,
        "deep": 57 < max_z < 64 and not (crossed_water or crossed_deck),
        "bank": 73 < max_z < 82,
        "formation": max_z > 22,
        "target": attacked,
        "duel": attacked and guarded and dodged,
        "pressure": damage > 0 and guarded and attacked,
    }
    return {
        "checkpoint_reached": checkpoints[name],
        "last_tick": samples[-1]["tick"],
        "max_grid_z": max_z,
        "max_world_y": max_y,
        "max_wall_elevation": wall_height,
        "ford": crossed_water,
        "bridge": crossed_deck,
        "attacked": attacked,
        "guarded": guarded,
        "dodged": dodged,
        "damaging_contacts": damage,
        "first_damage_s": next(
            (
                s["film_seconds"]
                for s in direct
                if s["commander"]["combat"]["damaging_contacts"]
            ),
            None,
        ),
    }


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT, text=True)


def main():
    course = read(FEEL / "course.routes.json")
    if course["version"] != 1:
        raise ValueError("unsupported course version")
    routes = course["routes"]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="new directory, never overwritten")
    parser.add_argument("--route", choices=routes, action="append", help="repeatable")
    parser.add_argument("--hardware", help="CPU, GPU, driver and display refresh rate")
    parser.add_argument(
        "--prepare-only",
        action="store_true",
        help="write playable missions without filming",
    )
    parser.add_argument(
        "--keep-frames", action="store_true", help="retain PNGs after encoding"
    )
    args = parser.parse_args()
    output = args.output.resolve()
    if output.exists():
        parser.error(f"{output} already exists")
    if not args.prepare_only and (not args.hardware or not GAME.is_file()):
        parser.error(f"capture requires --hardware and a built {GAME}")
    status = git("status", "--short")
    output.mkdir(parents=True)
    (output / "worktree.patch").write_bytes(
        subprocess.check_output(["git", "diff", "--binary", "HEAD"], cwd=ROOT)
    )
    metadata = {
        "revision": git("rev-parse", "HEAD").strip(),
        "status": status,
        "machine": args.hardware,
        "system": platform.platform(),
        "invocation": sys.argv,
        "commands": {},
    }
    if not args.prepare_only:
        with GAME.open("rb") as binary:
            metadata["game_sha256"] = hashlib.file_digest(binary, "sha256").hexdigest()
    with (output / "symptoms.csv").open("w", newline="", encoding="utf-8") as file:
        csv.writer(file).writerow(
            ["route", "seconds", "tick", "symptom", "owner", "issue"]
        )
    failed = []
    for name in dict.fromkeys(args.route or routes):
        stage = output / name
        route = routes[name]
        prepare(stage, route)
        command = [
            "scripts/film-game.sh",
            str(stage / "review.mp4"),
            "--mission-file",
            str(stage / "course.mission.json"),
            "--action-fixture",
            str(stage / "input.action.json"),
            "--fps",
            str(FPS),
            "--seconds",
            str(route["seconds"]),
            "--size",
            "1280x720",
            "--keep-frames",
            "--",
            "--film-commander-trace",
            "--game-speed",
            "1",
            "--graphics-preset",
            "medium",
            "--language",
            "en",
        ]
        metadata["commands"][name] = command
        write(output / "run.json", metadata)
        if args.prepare_only:
            continue
        frames = stage / "review.frames"
        try:
            subprocess.run(command, cwd=ROOT, check=True)
            for frame in range(route["seconds"] * FPS):
                if not (frames / f"frame_{frame:06}.png").is_file():
                    raise ValueError(f"missing saved frame {frame}")
            with (frames / "commander.jsonl").open(encoding="utf-8") as stream:
                report = inspect_trace(
                    name, route, [json.loads(line) for line in stream]
                )
            if not args.keep_frames:
                for png in frames.glob("frame_*.png"):
                    png.unlink()
        except (OSError, KeyError, ValueError, subprocess.CalledProcessError) as error:
            report = {"checkpoint_reached": False, "error": str(error)}
        write(stage / "observed.json", report)
        if not report["checkpoint_reached"]:
            failed.append(name)
            with (output / "symptoms.csv").open(
                "a", newline="", encoding="utf-8"
            ) as file:
                owner = (
                    "combat" if name in {"target", "duel", "pressure"} else "movement"
                )
                if "error" in report:
                    owner = "capture"
                csv.writer(file).writerow(
                    [
                        name,
                        route["seconds"],
                        report.get("last_tick", ""),
                        report.get("error", "checkpoint not observed by end of take"),
                        owner,
                        ISSUE,
                    ]
                )
    if failed:
        sys.exit(f"Review incomplete routes in {output}: {', '.join(failed)}")


if __name__ == "__main__":
    main()
