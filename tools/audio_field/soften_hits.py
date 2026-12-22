#!/usr/bin/env python3
"""Take the sting out of a metal hit and put the arm back behind it.

A close recording of steel on steel keeps nearly all of its energy between 2
and 8 kHz, where the ear is most sensitive, and next to none below 600 Hz. One
such hit sounds bright. The same hit every 90 ms is painful, and it has no
weight. This cuts the sting, rolls off the hiss above it and lays a short low
knock under the transient.

    python3 tools/audio_field/soften_hits.py SOURCE.ogg OUT.ogg [CUT_DB] [WEIGHT]

It works on a finished cue, so give it the original recording: running it on
its own output cuts twice.
"""

from __future__ import annotations

import dataclasses
import math
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import build_oneshots
import oneshots
import slice as slicer

PEAK = 0.8


def toned(source: Path, cut_db: float) -> list[float]:
    chain = (
        f"equalizer=f=3600:t=o:w=1.6:g={-cut_db:g},"
        f"highshelf=f=6500:g={-cut_db:g},lowpass=f=13000"
    )
    take = dataclasses.replace(oneshots.TAKES["sword_hit"], highpass=0.0, lowpass=0.0)
    with tempfile.TemporaryDirectory() as folder:
        shaped = Path(folder) / "shaped.wav"
        subprocess.run(
            ["ffmpeg", "-v", "error", "-i", str(source), "-af", chain, str(shaped)],
            check=True,
        )
        return build_oneshots.decode(shaped, take)


def add_weight(samples: list[float], level: float) -> list[float]:
    """Lay two damped partials that fall in pitch, as a struck board does."""
    peak = max(abs(s) for s in samples)
    start = next(i for i, s in enumerate(samples) if abs(s) >= peak * 0.35)
    out = list(samples)
    low = mid = 0.0
    for i in range(min(len(out) - start, int(0.24 * oneshots.RATE))):
        t = i / oneshots.RATE
        fall = math.exp(-t / 0.035)
        low += 2.0 * math.pi * (92.0 + 70.0 * fall) / oneshots.RATE
        mid += 2.0 * math.pi * (260.0 + 150.0 * fall) / oneshots.RATE
        knock = math.sin(low) * math.exp(-t / 0.060)
        knock += 0.55 * math.sin(mid) * math.exp(-t / 0.028)
        out[start + i] += peak * level * min(1.0, t / 0.002) * knock
    return out


def main() -> int:
    if len(sys.argv) < 3:
        print(__doc__, file=sys.stderr)
        return 1
    source, out = Path(sys.argv[1]), Path(sys.argv[2])
    cut_db = float(sys.argv[3]) if len(sys.argv) > 3 else 7.0
    weight = float(sys.argv[4]) if len(sys.argv) > 4 else 0.5
    # The source's own peak, or the retone would only turn a quiet hit up again.
    loudest = max(abs(s) for s in toned(source, 0.0))
    hit = add_weight(toned(source, cut_db), weight)
    build_oneshots.encode(slicer.normalise(hit, min(loudest, PEAK)), out)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
