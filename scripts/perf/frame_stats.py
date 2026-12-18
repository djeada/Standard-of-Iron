"""Summarize real swap intervals and the work that preceded each one."""

from __future__ import annotations

import csv
import math
import statistics
from itertools import groupby
from pathlib import Path


def distribution(values):
    data = sorted(v for v in values if v is not None)
    if not data:
        return {"count": 0}
    stats = {f"p{p}": data[math.ceil(p * len(data) / 100) - 1] for p in (50, 95, 99)}
    return dict(count=len(data), mean=statistics.fmean(data), max=data[-1], **stats)


def frames(path: Path):
    with path.open(newline="") as stream:
        rows = list(csv.DictReader(stream))
    if not rows:
        raise ValueError(f"{path} contains no frame data")
    origin = int(rows[0]["start_ns"])
    previous = 0
    for i, row in enumerate(rows):
        start, swap = int(row["start_ns"]), int(row["swap_ns"])
        # A missing swap invalidates both adjacent deltas. Never turn a
        # measurement gap into a hitch or fall back to render time.
        if previous and previous <= start <= swap and swap > previous:
            item = {key: float(val) if val else None for key, val in row.items()}
            item.update(
                frame=i,
                start_ns=start,
                swap_ns=swap,
                previous_swap_ns=previous,
                start_s=(start - origin) / 1e9,
                interval_ms=(swap - previous) / 1e6,
                pre_ms=(start - previous) / 1e6,
                tail_ms=(swap - start) / 1e6 - item["render_ms"],
                render_wait_ms=item["render_ms"] - item["cpu_ms"],
            )
            item["gpu_ms"] = (
                sum(item[f"gpu_{phase}_ms"] for phase in ("shadow", "color", "post"))
                if all(
                    item[f"gpu_{phase}_ms"] is not None
                    for phase in ("shadow", "color", "post")
                )
                else None
            )
            yield item
        previous = swap if swap >= start else 0


def simulation_rate(rows):
    # The simulation thread publishes its tick counter independently. Use
    # the observation times (end of render), not the GPU or swap times.
    first, last = rows[0], rows[-1]
    if not last.get("simulation_tick"):
        return None
    elapsed_ms = (
        (last["start_ns"] - first["start_ns"]) / 1e6
        + last["render_ms"]
        - first["render_ms"]
    )
    ticks = last["simulation_tick"] - first["simulation_tick"]
    return ticks * 1000 / elapsed_ms if elapsed_ms > 0 and ticks >= 0 else None


def write_timeline(path, rows):
    """Use one row per second of live play, including the warm-up."""
    with path.open("w", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow(
            "second,frames,rpg_frames,actions,ticks_per_second,fps,p50_ms,p95_ms,p99_ms,max_ms,worst_frame,over_33ms,render_cpu_ms,render_ms,gpu_ms,gpu_coverage,pre_ms,tail_ms,soldiers,triangles,upload_bytes".split(
                ","
            )
        )
        for second, group in groupby(rows, key=lambda row: int(row["start_s"])):
            batch = list(group)
            stats = summarize(batch)
            timing = stats["interval_ms"]
            writer.writerow(
                [
                    second,
                    len(batch),
                    stats["rpg_frames"],
                    batch[-1].get("actions"),
                    stats["ticks_per_second"],
                    stats["fps"],
                    timing["p50"],
                    timing["p95"],
                    timing["p99"],
                    timing["max"],
                    stats["worst"][0]["frame"],
                    stats["hitches"],
                    stats["cpu_ms"]["mean"],
                    stats["render_ms"]["mean"],
                    stats["gpu_ms"].get("mean"),
                    stats["gpu_ms"]["count"] / len(batch),
                    stats["pre_ms"]["mean"],
                    stats["tail_ms"]["mean"],
                    *(
                        stats.get(key, {}).get("mean")
                        for key in ("soldiers", "triangles", "upload_bytes")
                    ),
                ]
            )


def worst_cluster(rows):
    # A missing swap or a switch out of this view breaks the sequence.
    longest = length = 0
    previous = None
    for row in rows:
        if row["interval_ms"] > 33.34:
            length = length + 1 if previous == row["previous_swap_ns"] else 1
            longest = max(longest, length)
        else:
            length = 0
        previous = row["swap_ns"]
    return longest


def summarize(rows):
    if not rows:
        raise ValueError("no consecutive swaps")
    stats = {
        key: distribution(row[key] for row in rows)
        for key in rows[0]
        if key.endswith(("_ms", "_us"))
        or key in ("soldiers", "commands", "triangles", "batches", "upload_bytes")
    }
    intervals = stats["interval_ms"]
    hitches = [r for r in rows if r["interval_ms"] > 33.34]
    worst = sorted(rows, key=lambda row: row["interval_ms"], reverse=True)[:10]
    return dict(
        frames=len(rows),
        fps=1000 / intervals["mean"],
        ticks_per_second=simulation_rate(rows),
        **stats,
        missed_60=sum(r["interval_ms"] > 1000 / 60 for r in rows),
        over_25=sum(r["interval_ms"] > 25 for r in rows),
        hitches=len(hitches),
        hitches_per_minute=60000 * len(hitches) / (len(rows) * intervals["mean"]),
        longest_hitch_cluster=worst_cluster(rows),
        over_50=sum(r["interval_ms"] > 50 for r in rows),
        over_100=sum(r["interval_ms"] > 100 for r in rows),
        hitch_time_ms=sum(r["interval_ms"] for r in hitches),
        rpg_frames=sum(bool(r["rpg"]) for r in rows),
        dropped_ticks=int(rows[-1]["dropped_ticks"] - rows[0]["dropped_ticks"]),
        worst=worst,
    )


def analyze(path: Path, warmup: float, timeline: Path | None = None):
    all_frames = list(frames(path))
    measured = [r for r in all_frames if r["start_s"] >= warmup]
    report = summarize(measured)
    report["warmup"] = distribution(
        r["interval_ms"] for r in all_frames if r["start_s"] < warmup
    )
    # Include the time spent waiting for the first measured frame to begin.
    report["start_ns"] = measured[0]["previous_swap_ns"]
    report["end_ns"] = measured[-1]["swap_ns"]
    if timeline is not None:
        write_timeline(timeline, all_frames)
    report["missing_intervals"] = (
        measured[-1]["frame"] - measured[0]["frame"] + 1 - len(measured)
    )
    active = [r for r in measured if r["rpg"]]
    if active:
        report["rpg"] = summarize(active)
        report["rpg_start_s"] = active[0]["start_s"]
        report["rpg_end_s"] = active[-1]["start_s"]
    return report
