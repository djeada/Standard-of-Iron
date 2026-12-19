#!/usr/bin/env python3
"""Compare tick-for-tick RPG runs while measuring presentation independently."""

import argparse
import json
import math
import subprocess
import sys
from pathlib import Path

RATES = (60, 30, 72, 100, 120, 144, 165)
SCENARIOS = ("rpg_locomotion_hitch", "rpg_strike_lunge")
HZ = 60


def check(condition: bool, message: str) -> None:
    if not condition:
        raise ValueError(message)


def lines(path):
    with path.open(encoding="utf-8") as handle:
        for line in handle:
            yield json.loads(line)


def presentation(directory, report):
    fps = report["presentation_fps"]
    total = report["simulation_ticks"]
    elapsed = 0.0
    frames = previous_tick = repeated = 0
    max_eye_step = max_age = max_alpha = max_first_seen_age = 0.0
    previous_eye = None
    hitches = []
    for frames, frame in enumerate(lines(directory / "trace.jsonl"), 1):
        tick = frame["simulation_tick"]
        hitch = frame["hitch_ms"]
        if hitch:
            hitches.append(hitch)
        delta = hitch / 1000 if hitch else 1 / fps
        elapsed += delta
        check(
            math.isclose(frame["presentation_delta_ms"], delta * 1000)
            and math.isclose(frame["presentation_seconds"], elapsed)
            and tick == min(total, math.floor(elapsed * HZ + 1e-6)),
            f"incorrect schedule at frame {frames}",
        )
        if tick == 0:
            continue
        if tick == previous_tick:
            repeated += 1
        else:
            max_first_seen_age = max(
                max_first_seen_age, (elapsed - previous_tick / HZ) * 1000
            )
        age = frame["input_age_ms"]
        check(
            math.isclose(age, (elapsed - (tick - 1) / HZ) * 1000), "invalid input age"
        )
        max_age = max(max_age, age)
        commander = frame["commander"]
        alpha = commander["motor"]["presentation_alpha"]
        check(0 <= alpha <= 2, "pose outside interpolation/extrapolation range")
        max_alpha = max(max_alpha, alpha)
        eye = commander["camera"]["eye_resolved"]
        check(
            commander["camera"]["valid"]
            and len(eye) == 3
            and all(map(math.isfinite, eye)),
            "invalid camera",
        )
        if previous_eye is not None:
            max_eye_step = max(max_eye_step, math.dist(previous_eye, eye))
        previous_eye = eye
        previous_tick = tick
    check(
        frames == report["rendered_frames"]
        and previous_tick == total
        and math.isclose(report["presentation_seconds"], elapsed),
        "truncated presentation trace",
    )
    if report["scenario"] == "rpg_locomotion_hitch":
        check(hitches == [33, 50, 100, 100], "missing or altered presentation hitches")
    return {
        "fps": fps,
        "frames": frames,
        "same_tick_frames": repeated,
        "hitches_ms": hitches,
        "peak_alpha": max_alpha,
        "peak_eye_step_m": max_eye_step,
        "peak_latest_input_ms": max_age,
        "peak_first_seen_input_ms": max_first_seen_age,
    }


def compare(root, scenario):
    samples = []
    baseline = None
    for fps in RATES:
        directory = root / str(fps) / scenario
        report = json.loads((directory / "report.json").read_text(encoding="utf-8"))
        check(
            report["completed"]
            and not report["cancelled"]
            and report["scenario"] == scenario
            and report["simulation_hz"] == HZ
            and report["presentation_fps"] == fps
            and report["simulation_ticks"] > 0
            and report["script_schedule"]
            and int(report["world_digest"], 16) != 0,
            f"{directory}: incomplete or incompatible run",
        )
        # Neither fixture adds resource patches after placement. Each must
        # prepare its terrain and configure the renderer exactly once.
        terrain = report["environment"]
        check(
            terrain["terrain_builds"] == terrain["terrain_render_configurations"] == 1,
            f"{directory}: unexpected terrain rebuild or renderer configuration",
        )
        ticks = list(lines(directory / "commander_ticks.jsonl"))
        check(len(ticks) == report["simulation_ticks"], f"{directory}: missing ticks")
        for index, tick in enumerate(ticks, 1):
            check(
                tick["simulation_tick"] == index
                and "move_axes" in tick["input"]
                and "accepted_displacement" in tick["motor"]
                and "damaging_contacts" in tick["combat"],
                f"{directory}: invalid tick {index}",
            )
        if baseline is None:
            baseline = report, ticks
        else:
            for field in (
                "script_schedule",
                "simulation_ticks",
                "elapsed_seconds",
                "world_digest",
            ):
                check(
                    report[field] == baseline[0][field],
                    f"{directory}: {field} differs from 60 FPS",
                )
            for index, (current, reference) in enumerate(
                zip(ticks, baseline[1], strict=True), 1
            ):
                for field in ("input", "motor", "combat"):
                    check(
                        current[field] == reference[field],
                        f"{directory}: {field} differs at tick {index}",
                    )
        samples.append(presentation(directory, report))
    return samples


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "root", type=Path, help="Artifact root with one subdirectory per FPS"
    )
    parser.add_argument(
        "--run",
        action="store_true",
        help="Run sequential gates into a fresh root before comparing",
    )
    parser.add_argument("--build-dir", type=Path, default=Path("build"))
    parser.add_argument(
        "--enforce-performance",
        action="store_true",
        help="Enforce existing reference hardware budgets during --run",
    )
    args = parser.parse_args()
    root = args.root.resolve()
    gate_status = 0
    try:
        if args.run:
            root.mkdir(parents=True, exist_ok=False)
            for fps in RATES:
                command = [
                    str(Path(__file__).with_name("run-rpg-gates.sh")),
                    "--build-dir",
                    str(args.build_dir.resolve()),
                    "--artifact-dir",
                    str(root / str(fps)),
                    "--fps",
                    str(fps),
                ]
                if fps != RATES[0]:
                    command += ["--skip-build", "--skip-tests"]
                if args.enforce_performance:
                    command.append("--enforce-performance")
                for scenario in SCENARIOS:
                    command += ["--scenario", scenario]
                result = subprocess.run(command, check=False)
                if result.returncode == 2:
                    return 2
                gate_status = gate_status or result.returncode
        data = {scenario: compare(root, scenario) for scenario in SCENARIOS}
        print(json.dumps(data, indent=2))
    except (OSError, KeyError, TypeError, ValueError) as error:
        print(f"RPG clock comparison failed: {error}", file=sys.stderr)
        return 1
    return gate_status


if __name__ == "__main__":
    sys.exit(main())
