#!/usr/bin/env python3
"""Rebuild the Colosseum score, gates and crowd with ffmpeg and libvorbis.

Run python3 tools/audio_field/build_arena.py [--cache DIR]. Only the four
CC0 field recordings are downloaded. The music and gate layers come from the
project's audio library. See audio_manifest.json for the source credits.
"""

from __future__ import annotations

import argparse
import subprocess
import tempfile
from pathlib import Path

from build_beds import REPO, download

AUDIO = REPO / "assets/audio"
EXCITED = "829453_3625328"
MISSED = "829452_3625328"
STANDS = "528799_11431915"
APPLAUSE = "829454_3625328"


def encode(output: str, *args: str) -> None:
    target = AUDIO / (output + ".ogg")
    target.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(
        [
            "ffmpeg",
            "-nostdin",
            "-loglevel",
            "error",
            "-y",
            *args,
            "-map_metadata",
            "-1",
            "-c:a",
            "libvorbis",
            "-q:a",
            "5",
            str(target),
        ],
        check=True,
    )


def score() -> None:
    # First gate opens at 5 s. Later tracks begin on the six-second warning.
    # Preserve whole bars after TrackDecoder blends the last 120 ms into the head.
    for bout, track, start, bars, bpm in (
        ("hanno", "base/base_march_of_the_old_gods", 11.89, 15, 85),
        ("hasdrubal", "combat/combat_dust_of_cannae", 22.76, 11, 250 / 3),
        ("hannibal", "combat/combat_siege_at_dawn", 8.29, 17, 85),
        ("unburied", "events/skeletons_awaken", 19.50, 12, 80),
    ):
        length = bars * 240 / bpm + 0.12
        encode(
            f"music/arena/{bout}",
            "-ss",
            str(start),
            "-i",
            str(AUDIO / "music" / (track + ".ogg")),
            "-t",
            str(length),
            "-af",
            "highpass=f=32,bass=g=2:f=98:w=0.8,volume=-3dB,"
            f"afade=t=in:d=0.004,afade=t=out:st={length - 0.004}:d=0.004",
        )


def crowd(cache: Path) -> None:
    def recording(take: str) -> str:
        url = f"https://cdn.freesound.org/previews/{take[:3]}/{take}-hq.mp3"
        return str(download(url, cache))

    # Keep separate takes for the instant shout, the rising roar and the
    # sustained ovation. Avoid PA, whistle blasts and recognisable speech.
    for name, take, start, length, speed, release in (
        ("ambience/colosseum_crowd", STANDS, 8.5, 37.5, 0.88, 0),
        ("sfx/arena/entrance", EXCITED, 15.0, 4.8, 0.89, 1.5),
        ("sfx/arena/first_blow", EXCITED, 0.5, 3.8, 0.93, 1.4),
        ("sfx/arena/cheer", EXCITED, 7.25, 2.8, 0.97, 1.35),
        ("sfx/arena/cheer_alt", MISSED, 0.55, 2.65, 1.00, 1.1),
        ("sfx/arena/gasp", MISSED, 39.2, 2.8, 0.96, 1.2),
        ("sfx/arena/gasp_alt", MISSED, 16.65, 2.85, 0.91, 1.05),
        ("sfx/arena/parry", APPLAUSE, 37.55, 2.5, 1.02, 1.05),
        ("sfx/arena/last_stand", EXCITED, 51.1, 6.4, 0.91, 2.3),
        ("sfx/arena/panic", MISSED, 51.8, 6.3, 1.04, 2.3),
        ("sfx/arena/defeat", MISSED, 45.6, 4.0, 0.82, 1.4),
    ):
        filters = [
            "aresample=48000",
            f"asetrate={round(48000 * speed)}",
            "aresample=48000",
            "highpass=f=90",
            "equalizer=f=2800:t=o:w=1.5:g=-3",
            "lowpass=f=5600" if release else "lowpass=f=2900",
            "volume=-4dB",
        ]
        if release:
            filters += [
                "afade=t=in:d=0.08",
                f"afade=t=out:st={length - release}:d={release}",
            ]
        encode(
            name,
            "-ss",
            str(start),
            "-i",
            recording(take),
            "-t",
            str(length),
            "-af",
            ",".join(filters),
        )

    # Let applause take over as the roar recedes, leaving space for the next call.
    encode(
        "sfx/arena/bout_won",
        "-ss",
        "34.0",
        "-i",
        recording(EXCITED),
        "-ss",
        "37.8",
        "-i",
        recording(APPLAUSE),
        "-filter_complex",
        "[0]aresample=48000,asetrate=45120,aresample=48000,volume=-5dB,"
        "afade=t=out:st=4.2:d=3.0[roar];"
        "[1]aresample=48000,asetrate=45120,aresample=48000,atrim=duration=5.8,"
        "volume=-3dB,afade=t=in:d=0.85,afade=t=out:st=3.9:d=1.9,"
        "adelay=1610:all=1[claps];"
        "[roar][claps]amix=inputs=2:normalize=0,highpass=f=90,"
        "equalizer=f=2800:t=o:w=1.5:g=-3,lowpass=f=5600,"
        "afade=t=in:d=0.08,alimiter=limit=0.78:level=0",
        "-t",
        "7.5",
    )


def signal_and_gates() -> None:
    # Each layer is a local sound, playback speed, delay in ms and gain in dB.
    bolt = "orders/gate_bolt_slide"
    timber = "city/door_close_01"
    slam = "city/door_close_03"
    for name, layers in (
        (
            "challenge",
            [
                ("orders/stop_drum", 0.94, 0, -2),
                ("orders/attack_horn_stab", 0.92, 80, -2),
                ("orders/attack_horn_stab", 0.91, 210, -10),
            ],
        ),
        (
            "gate_open",
            [(bolt, 0.74, 0, 5), (timber, 0.61, 260, 0), (slam, 0.65, 690, -3)],
        ),
        (
            "gate_close",
            [(timber, 0.73, 0, -5), (slam, 0.56, 240, -1), (bolt, 0.7, 485, 4)],
        ),
    ):
        inputs = []
        filters = []
        for i, (clip, speed, offset, gain) in enumerate(layers):
            inputs.extend(["-i", str(AUDIO / "sfx" / (clip + ".ogg"))])
            filters.append(
                f"[{i}]aresample=48000,asetrate={round(48000 * speed)},aresample=48000,"
                f"adelay={offset},volume={gain}dB[a{i}]"
            )
        mix = "".join(f"[a{i}]" for i in range(len(layers)))
        filters.append(
            f"{mix}amix=inputs={len(layers)}:normalize=0,highpass=f=36,"
            "aecho=0.9:0.9:93|165:0.24|0.11,alimiter=limit=0.8:level=0"
        )
        encode(f"sfx/arena/{name}", *inputs, "-filter_complex", ";".join(filters))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cache", type=Path, help="Reuse downloaded recordings")
    options = parser.parse_args()
    with tempfile.TemporaryDirectory() as work:
        score()
        crowd(options.cache or Path(work))
        signal_and_gates()
