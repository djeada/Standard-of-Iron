#!/usr/bin/env python3
"""Record a single 32-second portrait take in Standard of Iron's Commander View.

python3 capture.py take/carthage.mp4 --repo . --xvfb --size 1080x1920 --fps 30 --preset high

Use a fresh output directory for each run. --preview records the same inputs
at 360x640 with the low preset. --prepare writes just the mission and inputs
to a new directory. No game assets or installed profiles are changed.
"""
import argparse
import json
import math
import os
from pathlib import Path
import shutil
import subprocess
import time

DURATION, PREROLL = 32, 2
START_X, START_Z = 169.3, 227.25
HELM_X, HELM_Z = 170.717, 216.67175
BOARD, PUSH_OFF = 6.1, 7.5


def read(path):
    return json.loads(path.read_text(encoding="utf-8"))


def write(path, obj):
    with path.open("x", encoding="utf-8") as file:
        json.dump(obj, file, ensure_ascii=False, indent=2)
        file.write("\n")


def ease(t, begin, end):
    u = min(1.0, max(0.0, (t - begin) / (end - begin)))
    return u * u * (3 - 2 * u)


def fixture(fps):
    actions = []

    def cue(t, name, arg=None):
        # Centre each event inside its frame, away from clock rounding boundaries.
        frame = round(t * fps)
        item = {"at": round(PREROLL + (frame + 0.5) / fps, 6), "action": name}
        if arg is not None:
            item["argument"] = arg
        actions.append(item)

    def facing(t, degrees):
        # atan2(delta x, delta z) is the game's heading convention.
        angle = math.radians(degrees)
        cue(t, "commander_aim",
            f"{172 + 10000 * math.sin(angle):.3f},{216 + 10000 * math.cos(angle):.3f}")

    def turn(start, end, a, b):
        for frame in range(round(start * fps), round(end * fps) + 1):
            t = frame / fps
            facing(t, a + (b - a) * ease(t, start, end))

    def tilt(start, end, degrees):
        # Stock Commander look sensitivity is 0.12 degrees per vertical pixel.
        for frame in range(round(start * fps) + 1, round(end * fps) + 1):
            step = ease(frame / fps, start, end) - ease((frame - 1) / fps, start, end)
            cue(frame / fps, "commander_look", f"0,{-degrees * step / 0.12:.6f}")

    cue(-1.95, "commander_enter")
    facing(-1.50, 90)
    cue(-0.65, "hide_hud")
    facing(-0.55, 90)
    cue(-1 / 3, "commander_key_down", "w")

    # The first frame is partway into a turn through the busy cart lane.
    turn(-0.45, 1.05, 90, 180)
    for frame in range(round(1.05 * fps) + 1, round(3.05 * fps)):
        now = frame / fps
        z = 223.25 if now < 1.59 else 222.15 if now < 2.05 else 217.15
        cue(now, "commander_aim", f"171.285,{z}")
    tilt(-0.47, 1.70, -9)
    tilt(1.8, 4.7, -15)

    # Round the post and step sideways onto the raised quay between the
    # amphorae and the bollard. Keep the camera turned toward the moored hull.
    facing(3.05, 180)
    cue(3.24, "commander_key_down", "a")
    cue(3.44, "commander_key_up", "w")
    cue(3.97, "commander_key_down", "w")
    cue(4.17, "commander_key_up", "a")
    cue(4.60, "commander_key_up", "w")
    turn(4.61, 5.20, 180, 210)
    tilt(4.58, 5.60, -8)
    turn(5.28, 6.14, 210, 165)
    turn(6.23, 7.45, 165, 224)
    cue(BOARD, "commander_ride")

    # Leave the dock with the crew in full view, then fall in behind the boat.
    cue(PUSH_OFF, "commander_key_down", "w")
    cue(PUSH_OFF, "commander_key_down", "d")
    tilt(6.55, 11.15, 29)
    turn(9.45, 10.95, 224, 179)
    cue(10.20, "commander_key_up", "d")
    cue(10.40, "commander_key_down", "shift")
    turn(12.1, 16.25, 179, 100)
    tilt(12.25, 15.6, -24)

    # Look down across the wake as the oars gather speed, then swing back
    # towards the crew and lighthouse as the boat clears the harbour mouth.
    turn(16.3, 23.7, 100, 266)
    cue(18.05, "commander_key_down", "d")
    cue(19.25, "commander_key_up", "w")
    cue(20.60, "commander_key_down", "s")
    cue(21.92, "commander_key_up", "d")
    tilt(17.5, 22.50, 24)
    turn(23.72, 26.95, 266, 259)
    cue(26.8, "commander_key_up", "shift")
    cue(27, "commander_key_up", "s")
    turn(27.13, 31.6, 259, 231)
    tilt(27.8, 31.3, -4)
    actions.sort(key=lambda item: item["at"])
    return {"version": 1, "name": "carthage_cast_off", "loop_seconds": 0.0,
            "required_coverage": ["selection_change"], "actions": actions}


def stage_map(scene):
    docks = {s["id"]: s for s in scene["structures"] if s.get("style") == "dock"}
    dock = docks.get("merchant_s0_2", {})
    if (dock.get("x"), dock.get("z"), dock.get("rotation")) != (168.26, 220.25, 180):
        raise ValueError("The south quay has moved. Recheck the boarding route.")
    hero = next(s for s in scene["spawns"] if s.get("id") == "p1_commander")
    if hero["type"] != "carthage_sword_commander":
        raise ValueError("The player's commander class has changed.")
    hero.update(x=START_X, z=START_Z, rotation=90.0)
    return scene


def prepare(root, work, fps):
    # Use the stock player and full roster. Only the starting mark and facing
    # change in a disposable copy of map_carthage, before the match starts.
    write(work / "harbour.map.json", stage_map(read(root / "assets/maps/map_carthage.json")))
    mission = read(root / "tools/arena/promos/film/commander.mission.json")
    mission.update(id="carthage_cast_off", title="Cast off", map_path="harbour.map.json")
    mission["player_setup"].update(nation="carthage", faction="carthaginian", color="brown")
    mission["ai_setups"][0].update(id="roman_camp", nation="roman_republic",
                                    faction="roman", color="red")
    mission["defeat_conditions"][0]["description"] = "The captain falls."
    write(work / "harbour.mission.json", mission)
    write(work / "harbour.action.json", fixture(fps))


def validate(samples, fps):
    if len(samples) != fps * DURATION:
        raise ValueError(f"Expected {fps * DURATION} frames. Found {len(samples)}.")
    motors = []
    for frame, sample in enumerate(samples):
        if sample["frame"] != frame or not sample["active"] or "commander" not in sample:
            raise ValueError(f"Missing Commander View at frame {frame}.")
        motors.append(sample["commander"]["motor"])

    def position(t):
        x, _, z = motors[round(t * fps)]["position"]
        return x, z

    arrival = position(5.9)
    sample = samples[round(5.9 * fps)]
    height = sample["commander"]["camera"]["commander_position"][1]
    print(f"Boarding from {arrival}, feet at {height} m", flush=True)
    if not (168.8 < arrival[0] < 169.59 and 217.45 < arrival[1] < 218.5 and height > 0.25):
        raise ValueError("The commander has not reached the raised dock.")
    if math.dist(arrival, (HELM_X, HELM_Z)) > 2.91:
        raise ValueError(f"Missed the berth at {arrival}. Check commander.jsonl.")
    if not any(m["displacement_source"] == "climb" for m in motors[6 * fps:7 * fps]):
        raise ValueError("No boarding step detected.")
    for frame in range(7 * fps, len(motors)):
        if motors[frame]["displacement_source"] != "ride":
            raise ValueError(f"Commander lost the boat at frame {frame}.")
    if math.dist(position(7), (HELM_X, HELM_Z)) > 0.3:
        raise ValueError("The captain boarded a different vessel.")
    if position(16)[1] > 211 or position(31)[0] < 222:
        raise ValueError("The boat did not clear the harbour mouth.")


def trace_rows(path):
    if path.exists():
        with path.open(encoding="utf-8") as trace:
            for line in trace:
                # The recorder may still be writing the final line.
                if line.endswith("\n"):
                    yield json.loads(line)


def progress(frames, fps, started):
    n = len(list(frames.glob("frame_*.png")))
    elapsed = time.monotonic() - started
    last = next(reversed(list(trace_rows(frames / "commander.jsonl"))), {})
    motor = last.get("commander", {}).get("motor", {})
    position = motor.get("position", [])
    print(f"{n}/{DURATION * fps} frames, {elapsed:.0f}s elapsed, "
          f"{motor.get('displacement_source', 'loading')} "
          f"{[round(v, 3) for v in position]}", flush=True)


def capture(args, work):
    game = args.repo / "build/bin/standard_of_iron"
    frames, fps = args.output.parent, args.fps
    config = work / "profile/djeada"
    config.mkdir(parents=True)
    (config / "StandardOfIron.ini").write_text(
        "[audio]\nmaster_volume=0\n[display]\nvsync=false\n"
        "[commander]\ncamera_distance=1.27\n"
        "[ui]\ncamera_legend_seen=true\neconomy_coach=false\n"
        "formation_hints=false\nedge_scroll_enabled=false\n", encoding="utf-8")
    env = dict(os.environ, XDG_CONFIG_HOME=str(config.parent), XDG_DATA_HOME=str(work / "data"),
               __GL_SYNC_TO_VBLANK="0", vblank_mode="0", QT_SCALE_FACTOR="1")
    cmd = [game, "--mission-file", work / "harbour.mission.json", "--skip-briefing",
           "--action-fixture", work / "harbour.action.json", "--film", frames,
           "--film-commander-trace", "--film-seconds", str(DURATION), "--film-fps",
           str(fps), "--film-size", args.size, "--film-start", str(PREROLL + 0.5 / fps),
           "--game-speed", "1", "--graphics-preset", args.preset]
    if args.xvfb:
        env.update(LIBGL_ALWAYS_SOFTWARE="1", QT_QPA_PLATFORM="xcb")
        env.setdefault("LP_NUM_THREADS", str(min(os.cpu_count() or 4, 4)))
        cmd = ["xvfb-run", "-a", "-s", f"-screen 0 {args.size}x24", *cmd]
    started = time.monotonic()
    print(f"Recording native Commander View at {args.size}, {fps} fps, {args.preset}",
          flush=True)
    with (frames / "game.log").open("x") as log:
        with subprocess.Popen(cmd, cwd=game.parent, env=env, stdout=log,
                              stderr=subprocess.STDOUT) as proc:
            while proc.poll() is None:
                try:
                    proc.wait(timeout=30)
                except subprocess.TimeoutExpired:
                    progress(frames, fps, started)
            progress(frames, fps, started)
            if proc.returncode:
                raise RuntimeError(f"Game exited with status {proc.returncode}.")

    samples = list(trace_rows(frames / "commander.jsonl"))
    for t in (0, 1.5, 3.2, 3.8, 4.6, 5.9, 6.4, 7, 8, 12, 16, 20, 26, 31):
        if round(t * fps) < len(samples):
            motor = samples[round(t * fps)].get("commander", {}).get("motor", {})
            print(f"{t}s {motor.get('displacement_source')} {motor.get('position')}", flush=True)
    # Verify the route once the native frames are safely encoded.
    manifest = read(frames / "film.json")
    count = DURATION * fps
    if manifest["frames"] != count or manifest["fps"] != fps:
        raise ValueError(f"Incomplete film manifest {manifest}")
    pngs = [frames / f"frame_{i:06d}.png" for i in range(count)]
    if not all(p.is_file() and p.stat().st_size for p in pngs):
        raise ValueError("The recorder dropped frames.")
    print("Checking and encoding the capture...", flush=True)
    take = work / "take.mp4"
    subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-xerror", "-n",
                    "-framerate", str(fps), "-i", frames / "frame_%06d.png",
                    "-an", "-frames:v", str(count), "-c:v", "libx264", "-preset", "slow",
                    "-crf", "16", "-maxrate", "13M", "-bufsize", "26M",
                    "-pix_fmt", "yuv420p", "-movflags", "+faststart", take],
                   check=True)
    info = json.loads(subprocess.check_output(
        ["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries",
         "stream=width,height,nb_frames,duration", "-of", "json", take]))["streams"][0]
    if (int(info["nb_frames"]) != count or abs(float(info["duration"]) - DURATION) > 0.001
            or f"{info['width']}x{info['height']}" != args.size):
        raise ValueError(f"Unexpected encoded output {info}")
    take.rename(args.output)
    validate(samples, fps)
    if not args.keep:
        for path in pngs:
            path.unlink()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--repo", type=Path, default=Path.cwd())
    parser.add_argument("--prepare", action="store_true", help="write the fixture into a new directory")
    parser.add_argument("--preview", action="store_true", help="record a 360x640 proof")
    parser.add_argument("--size", default="720x1280", choices=("360x640", "540x960", "720x1280", "1080x1920"))
    parser.add_argument("--fps", type=int, default=24, choices=(24, 30))
    parser.add_argument("--preset", default="medium", choices=("low", "medium", "high", "ultra"))
    parser.add_argument("--keep", action="store_true", help="retain the PNG frames after encoding")
    parser.add_argument("--xvfb", action="store_true", help="use a software GL display on Linux")
    args = parser.parse_args()
    args.repo = args.repo.resolve()
    args.output = args.output.absolute()
    if args.preview:
        args.size, args.preset = "360x640", "low"
    if args.output.exists() or args.output.is_symlink():
        parser.error("Choose an unused output path.")
    if args.prepare:
        args.output.mkdir(parents=True)
        prepare(args.repo, args.output, args.fps)
        return
    if not (args.repo / "build/bin/standard_of_iron").is_file() or any(
            not shutil.which(name) for name in ("ffmpeg", "ffprobe")):
        parser.error("Build build/bin/standard_of_iron and install FFmpeg before recording.")
    folder = args.output.parent
    folder.mkdir(exist_ok=True, parents=True)
    if any((folder / f).exists() for f in ("game.log", "commander.jsonl", "film.json", "fixture")) or any(folder.glob("frame_*.png")):
        parser.error("Use a fresh directory for each take.")
    work = folder / "fixture"
    work.mkdir()
    prepare(args.repo, work, args.fps)
    try:
        capture(args, work)
    except Exception:
        if (folder / "game.log").is_file():
            print((folder / "game.log").read_text(errors="replace")[-3000:], flush=True)
        print(f"Retained frames and diagnostics in {folder}", flush=True)
        raise
    print(f"Wrote {args.output}. Diagnostics saved in {folder}")


if __name__ == "__main__":
    main()
