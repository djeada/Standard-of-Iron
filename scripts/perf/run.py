#!/usr/bin/env python3
"""Profile the live game. Keep frame measurements separate from sampled runs."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import platform
import signal
import subprocess
import sys
import time
from pathlib import Path

from frame_stats import analyze
from workloads import ROOT, SCENARIOS, STREETS, fixture, save


def perf_command(mode, folder):
    if mode == "record":
        return [
            "perf",
            "record",
            "-e",
            "cpu-clock:u",
            "--clockid",
            "mono",
            "-F",
            "399",
            "--call-graph",
            "fp",
            "-o",
            str(folder / "perf.data"),
            "--",
        ]
    if mode == "stat":
        return [
            "perf",
            "stat",
            "--no-scale",
            "-I",
            "500",
            "-x",
            ";",
            "-e",
            "task-clock:u,cycles:u,instructions:u,branches:u,branch-misses:u,"
            "cache-references:u,cache-misses:u,context-switches:u,page-faults:u",
            "-o",
            str(folder / "stat.csv"),
            "--",
        ]
    return []


def perf_report(folder, start_ns, end_ns, target="hotspots.txt"):
    window = f"{start_ns / 1e9:.9f},{end_ns / 1e9:.9f}"
    with (folder / target).open("w") as out:
        subprocess.run(
            [
                "perf",
                "report",
                "--stdio",
                "--no-children",
                "-g",
                "none",
                "--time",
                window,
                "--percent-limit",
                "0.05",
                "-i",
                str(folder / "perf.data"),
            ],
            stdout=out,
            check=True,
        )


def competition(group, suspended):
    # /proc/comm truncates standard_of_iron and includes renamed release copies.
    result = set()
    for path in Path("/proc").glob("[0-9]*/stat"):
        try:
            line = path.read_text()
        except (OSError, UnicodeError):
            continue
        name, _, status = line.partition("(")[2].rpartition(")")
        fields = status.split()
        if len(fields) < 3 or fields[0] == "Z":
            continue
        if int(fields[2]) == group:
            if fields[0] == "T":
                result.add("benchmark stopped")
        elif name in {
            "standard_of_iro",
            "arena_app",
            "sim_benchmark",
            "soi_netplay",
            "cc1plus",
            "lto1",
            "lto1-ltrans",
            "lto1-wpa",
            "ffmpeg",
            "ld",
        }:
            if fields[0] == "T":
                suspended.add(name)
            else:
                result.add(name)
    return result


def inactive_desktop(env, active_vt=Path("/sys/class/tty/tty0/active")):
    # A switched-away Linux desktop can deliver one swap per second even
    # when the GPU is idle. Remote and virtual displays may have no VT.
    vt = env.get("XDG_VTNR", "")
    if not vt.isdigit() or int(vt) == 0:
        return False
    try:
        active = active_vt.read_text().strip()
    except OSError:
        return False
    return active.startswith("tty") and active != f"tty{vt}"


def launch(command, env, folder, timeout, meta):
    with (folder / "game.log").open("w") as log:
        start = time.monotonic_ns()
        process = subprocess.Popen(
            command,
            env=env,
            stdout=log,
            stderr=subprocess.STDOUT,
            start_new_session=True,
            cwd=ROOT,
        )
        competing, suspended = set(), set()
        inactive = False
        try:
            while process.poll() is None:
                competing.update(competition(process.pid, suspended))
                inactive |= inactive_desktop(env)
                if time.monotonic_ns() - start > timeout * 1e9:
                    raise TimeoutError(f"exceeded {timeout}s")
                try:
                    process.wait(timeout=0.5)
                except subprocess.TimeoutExpired:
                    pass
        finally:
            if process.poll() is None:
                os.killpg(process.pid, signal.SIGKILL)
                process.wait()
            meta.update(
                start_ns=start,
                end_ns=time.monotonic_ns(),
                inactive_desktop=inactive,
                competitors=sorted(competing),
                suspended=sorted(suspended),
                exit_code=process.returncode,
            )
            save(folder / "run.json", meta)
    if process.returncode:
        raise ValueError(f"process exited {process.returncode}")


def validate_extent(game, size, preset_scale):
    target = game["render_target_pixels"]
    if preset_scale != game.get("use_preset_scale", False):
        raise ValueError("benchmark did not use the requested render scale mode")
    window = game["window_pixels"] if preset_scale else target
    if "{width}x{height}".format(**window) != size:
        raise ValueError(f"unexpected view size {window}")
    if not all(0 < target[k] <= window[k] for k in ("width", "height")):
        raise ValueError(f"invalid render target {target}")


def run(args, folder, scenario):
    folder.mkdir()
    trace, report = folder / "frames.csv", folder / "report.json"
    command = perf_command(args.mode, folder) + [
        str(args.binary),
        *fixture(scenario, folder / "inputs"),
        "--skip-briefing",
        "--graphics-preset",
        args.preset,
        "--benchmark-seconds",
        str(args.seconds),
        "--benchmark-output",
        str(report),
    ]
    overrides = dict(
        SOI_BENCHMARK_BACKGROUND=args.size,
        SOI_BENCHMARK_PRESET_SCALE=str(int(args.preset_scale)),
        SOI_BENCHMARK_TRACE=str(trace),
        SOI_SWAP_INTERVAL=str(int(args.vsync)),
        SOI_BENCHMARK_CAMERA_CYCLE="0",
        SOI_FILM_FPS="0",
        __GL_SYNC_TO_VBLANK=str(int(args.vsync)),
        SOI_PROFILE_SIMULATION="1",
        SOI_AUDIO_OFFLINE="1",
        SOI_GPU_BREAKDOWN=str(int(args.mode == "gpu")),
        XDG_CONFIG_HOME=str(folder / "config"),
        XDG_CACHE_HOME=str(args.cache),
        __GL_SHADER_DISK_CACHE_PATH=str(args.cache),
        XDG_DATA_HOME=str(folder / "data"),
    )
    for key in (
        "__GL_SHADER_DISK_CACHE",
        "SOI_GL_DEBUG",
        "SOI_TRACE_PLAYABLE_GL",
        "SOI_BUILDING_OCCLUSION",
    ):
        if key in os.environ:
            overrides[key] = os.environ[key]
    Path(overrides["__GL_SHADER_DISK_CACHE_PATH"]).mkdir(parents=True, exist_ok=True)
    meta = dict(
        command=command,
        mode=args.mode,
        vsync=args.vsync,
        environment=overrides,
        scenario=scenario,
        kernel=platform.release(),
        load=os.getloadavg(),
        cpu_affinity=(
            sorted(os.sched_getaffinity(0))
            if hasattr(os, "sched_getaffinity")
            else None
        ),
        binary_sha256=hashlib.sha256(args.binary.read_bytes()).hexdigest(),
    )
    launch(command, os.environ | overrides, folder, args.seconds + 180, meta)
    game = json.loads(report.read_text())
    if not game.get("valid") or game.get("graphics_preset") != args.preset:
        raise ValueError("invalid run or wrong preset")
    validate_extent(game, args.size, args.preset_scale)
    summary = analyze(trace, game["warmup_seconds"], folder / "timeline.csv")
    save(folder / "summary.json", summary)
    if args.mode == "record":
        perf_report(folder, summary["start_ns"], summary["end_ns"])
        slowest = summary["worst"][0]
        if slowest["interval_ms"] > 33.34:
            perf_report(
                folder,
                slowest["previous_swap_ns"],
                slowest["swap_ns"],
                "worst-frame.txt",
            )

    def describe(data):
        interval = data["interval_ms"]
        return (
            f"{data['fps']:.1f} fps, p95 {interval['p95']:.1f} ms, "
            f"p99 {interval['p99']:.1f} ms, {data['hitches']} hitches, "
            f"peak {interval['max']:.1f} ms at {data['worst'][0]['start_s']:.2f} s"
        )

    print(
        f"{folder.name} "
        + "{width}x{height} ".format(**game["render_target_pixels"])
        + describe(summary)
        + (f" | in RPG {describe(summary['rpg'])}" if "rpg" in summary else "")
        + (f" | other work {meta['competitors']}" if meta["competitors"] else "")
        + (f" | stopped {meta['suspended']}" if meta["suspended"] else ""),
        flush=True,
    )
    if not game.get("action_fixture", {"passed": True})["passed"]:
        raise ValueError(f"missing actions or coverage {game['action_fixture']}")
    if scenario.startswith("rpg_"):
        warmup = game["warmup_seconds"]
        entered, left = (warmup, 1e9) if scenario in STREETS else (4, 28)
        expected = min(left, warmup + args.seconds) - entered
        if (
            not summary["rpg_frames"]
            or summary["rpg_end_s"] - summary["rpg_start_s"] < expected - 1
        ):
            raise ValueError("RPG view did not cover the expected interval")
    if summary["missing_intervals"]:
        raise ValueError(f"missing swap intervals: {summary['missing_intervals']}")
    if summary["gpu_ms"]["count"] < 0.9 * summary["frames"]:
        raise ValueError("insufficient GPU query coverage")
    if meta["inactive_desktop"]:
        raise ValueError("desktop switched away during capture")
    if meta["competitors"]:
        raise ValueError("competing workload detected")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--binary", type=Path, default=Path("build/bin/standard_of_iron")
    )
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--seconds", type=int, default=32)
    parser.add_argument("--repeats", type=int, default=1)
    parser.add_argument(
        "--mode", choices=["frames", "record", "stat", "gpu"], default="frames"
    )
    parser.add_argument(
        "--preset", choices=["low", "medium", "high", "ultra"], default="ultra"
    )
    parser.add_argument("--size", default="1920x1080")
    parser.add_argument(
        "--preset-scale",
        action="store_true",
        help="use the normal battlefield resolution for this preset and window",
    )
    parser.add_argument(
        "--vsync", action="store_true", help="request a swap interval of one"
    )
    parser.add_argument(
        "--cache",
        type=Path,
        help="reuse a private driver and Qt cache between runs (default OUTPUT/cache)",
    )
    parser.add_argument("--scenario", action="append", choices=SCENARIOS)
    args = parser.parse_args()
    args.binary, args.output = args.binary.resolve(), args.output.resolve()
    args.cache = (args.cache or args.output / "cache").resolve()
    if args.seconds <= 0 or args.repeats <= 0 or not os.access(args.binary, os.X_OK):
        parser.error("requires an executable game, positive seconds and repeats")
    if args.output.exists():
        parser.error("choose a new output directory to keep previous measurements")
    args.output.mkdir(parents=True)
    failed = False
    for repeat in range(1, args.repeats + 1):
        for scenario in args.scenario or SCENARIOS:
            folder = args.output / f"{scenario}.{repeat}"
            print(f"Running {folder}", flush=True)
            try:
                run(args, folder, scenario)
                save(folder / "validation.json", {"accepted": True})
            except (OSError, ValueError, KeyError, subprocess.SubprocessError) as error:
                if folder.is_dir():
                    save(
                        folder / "validation.json",
                        {"accepted": False, "reason": str(error)},
                    )
                print(f"{folder}: {error}", file=sys.stderr, flush=True)
                failed = True
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
