"""Rebuild the two uncut city soundtracks from project recordings.

Pass the directory containing rome/01_rome.mp4 and carthage/01_carthage.mp4.
Timings follow the 114/118 second city flights. Preserve their music-off setting.
"""

import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

AUDIO = Path(__file__).resolve().parents[2] / "assets/audio"
# Bed, in, out, gain dB, low-pass Hz, source offset. Leave space above rooftops.
BEDS = {
    "rome": [
        ("mediterranean_plains", 0, 21, -4, 12500, 0),
        ("city_garden_day", 13, 26, -11, 6100, 18),
        ("city_street_day", 18, 42, -4, 11500, 4),
        ("mediterranean_city_market", 25, 39, -9, 6500, 4),
        ("drill_field", 32, 42, -10, 4100, 9),
        ("temple_precinct", 37, 61, -11, 4600, 6),
        ("city_street_day", 49, 65, -13, 3400, 36),
        ("city_square_crowd", 55, 74, -5, 7200, 14),
        ("temple_precinct", 65, 85, -6, 7800, 36),
        ("city_street_day", 74, 99, -7, 5100, 16),
        ("drill_field", 81, 91, -13, 3200, 36),
        ("quay_work", 94, 114, -4, 11000, 31),
        ("mediterranean_harbor", 102, 114, -10, 7300, 2),
    ],
    "carthage": [
        ("quay_work", 0, 40, -4, 11500, 0),
        ("mediterranean_harbor", 11, 32, -9, 7500, 0),
        ("city_street_day", 31, 56, -6, 6800, 25),
        ("city_square_crowd", 37, 52, -9, 5000, 32),
        ("city_garden_dusk", 48, 65, -8, 7200, 11),
        ("city_street_night", 53, 71, -6, 6700, 7),
        ("temple_precinct", 62, 94, -12, 3100, 19),
        ("city_street_night", 81, 97, -10, 4200, 37),
        ("drill_field", 87, 105, -7, 4800, 19),
        ("mediterranean_plains", 97, 118, -4, 10800, 0),
    ],
}
# Start, recording, peak dBFS before mastering, stereo position.
EVENTS = {
    "rome": [
        (7.4, "wildlife/sheep_bleat_calm_03", -24, -0.42),
        (21.5, "city/cart_wheels_02", -19, 0.32),
        (28.2, "city/door_close_02", -23, -0.46),
        (37.7, "wildlife/pigeon_flutter_01", -20, 0.24),
        (60.1, "movement/hooves_walk", -20, -0.32),
        (69.4, "city/temple_bell_01", -23, 0.23),
        (84.6, "movement/hooves_walk", -24, 0.38),
        (103.4, "wildlife/gull_02", -21, 0.45),
        (107.5, "city/water_splash_01", -22, -0.25),
    ],
    "carthage": [
        (5.8, "wildlife/gull_01", -22, -0.36),
        (22.6, "city/water_splash_02", -20, 0.4),
        (30.4, "wildlife/gull_03", -24, 0.55),
        (43.8, "city/cart_wheels_03", -23, -0.27),
        (50.6, "wildlife/elephant_rumble_01", -17, 0.18),
        (56.1, "wildlife/pigeon_flutter_02", -24, -0.4),
        (92.8, "movement/hooves_walk", -22, 0.29),
        (108.5, "wildlife/sheep_bleat_calm_04", -24, -0.52),
    ],
}


def measure(path):
    report = subprocess.run(
        [
            "ffmpeg",
            "-hide_banner",
            "-i",
            str(path),
            "-vn",
            "-af",
            "ebur128=peak=true",
            "-f",
            "null",
            "-",
        ],
        stderr=subprocess.PIPE,
        text=True,
        check=True,
    ).stderr
    summary = report.rsplit("Summary:", 1)[1]
    return tuple(
        float(re.search(key + r":\s+([-\d.]+)", summary)[1])
        for key in ("I", "Peak", "LRA")
    )


def remix(root, city, duration):
    video = root / city / f"01_{city}.mp4"
    info = subprocess.check_output(
        [
            "ffprobe",
            "-v",
            "error",
            "-select_streams",
            "v:0",
            "-show_entries",
            "stream=duration",
            "-of",
            "json",
            video,
        ]
    )
    if abs(float(json.loads(info)["streams"][0]["duration"]) - duration) > 0.05:
        raise ValueError(f"{video} does not match the timed mix")
    out = root / "remixed"
    out.mkdir(exist_ok=True)
    inputs, filters = [], []

    def layer(path, start, chain):
        index = len(filters)
        inputs.extend(["-i", path])
        filters.append(
            f"[{index}:a]aresample=48000,aformat=channel_layouts=stereo,"
            f"{chain},adelay={round(start * 1000)}:all=1[a{index}]"
        )

    for name, start, end, gain, cutoff, offset in BEDS[city]:
        length = end - start
        fade_in = 0.65 if start == 0 else min(4, length / 3)
        fade_out = 2 if end == duration else min(4, length / 3)
        layer(
            AUDIO / "ambience" / (name + ".ogg"),
            start,
            f"atrim=start={offset}:duration={length},asetpts=PTS-STARTPTS,"
            f"highpass=f=58,lowpass=f={cutoff},volume={gain}dB,"
            f"afade=t=in:d={fade_in}:curve=qsin,"
            f"afade=t=out:st={length-fade_out}:d={fade_out}:curve=qsin",
        )
    for start, name, peak, pan in EVENTS[city]:
        path = AUDIO / "sfx" / (name + ".ogg")
        _, source_peak, _ = measure(path)
        layer(
            path,
            start,
            f"atrim=duration=5,highpass=f=40,volume={peak-source_peak:.2f}dB,"
            f"stereotools=balance_out={pan},afade=t=in:d=0.005,afade=t=out:st=4:d=1",
        )
    count = len(filters)
    filters.append(
        "".join(f"[a{i}]" for i in range(count))
        + f"amix=inputs={count}:normalize=0,atrim=duration={duration}[mix]"
    )
    cmd = ["ffmpeg", "-v", "error", "-y"]
    with tempfile.TemporaryDirectory(dir=out) as temp:
        raw = Path(temp) / "mix.wav"
        result = Path(temp) / "mix.mp4"
        subprocess.run(
            cmd
            + inputs
            + [
                "-filter_complex",
                ";".join(filters),
                "-map",
                "[mix]",
                "-c:a",
                "pcm_f32le",
                raw,
            ],
            check=True,
        )
        gain = -17 - measure(raw)[0]
        subprocess.run(
            cmd
            + [
                "-i",
                video,
                "-i",
                raw,
                "-map",
                "0:v:0",
                "-map",
                "1:a:0",
                "-c:v",
                "copy",
                "-af",
                f"volume={gain:.2f}dB,aresample=96000,"
                "alimiter=limit=0.75:level=0:latency=1,aresample=48000",
                "-c:a",
                "aac",
                "-b:a",
                "256k",
                "-movflags",
                "+faststart",
                result,
            ],
            check=True,
        )
        loudness, peak, spread = measure(result)
        print(city, loudness, "LUFS", peak, "dBTP", spread, "LU range", flush=True)
        if peak > -1 or abs(loudness + 17) > 1:
            raise ValueError("Check master levels before delivery")
        result.replace(out / f"{city}.mp4")


if __name__ == "__main__":
    for name, seconds in (("rome", 114), ("carthage", 118)):
        remix(Path(sys.argv[1]), name, seconds)
