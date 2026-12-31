#!/usr/bin/env python3
"""Paints the tablet that names a great foe at the top of the screen.

    paint_tablet.py OUTPUT_DIRECTORY

It is a tabula ansata, the name plate of the time: a stone with a dove's tail at either
end, by which it is nailed up. Under the name lies a band of red paint, his life. Three
pictures are made for every people, and all of them are read by ui/qml/FoeTablet.qml:

    tablet_*.png  the stone, and the bare limewash with the underdrawing of the ornament
    paint_*.png   the whole band of paint, as it lies on that stone
    flakes_*.png  the same paint broken into a hundred flakes, one in every cell
"""

import sys
from pathlib import Path

import numpy as np
from paint_stones import PAINT_RED, SCALE, SHADOW, STONES, cloud, colour, smooth
from PIL import Image, ImageDraw

# All measures are units: pixels of a screen 1440 high.
MARGIN = 16  # around the stone, for its shadow
HANDLE = 34
BODY = 576
TALL = 72
BAND_X, BAND_Y, BAND_WIDTH, BAND_HEIGHT = 38, 42, 500, 20
CANVAS = (BODY + 2 * HANDLE + 2 * MARGIN, TALL + 2 * MARGIN)
FLAKES = 100
PITCH = BAND_WIDTH // FLAKES
# How far a flake reaches out of its own hundredth, and the room above and below it.
REACH = 11
SPARE = 4
CELL = (PITCH + 2 * REACH, BAND_HEIGHT + 2 * SPARE)
CELLS_IN_A_ROW = 20
# One wave, or two pairs of leaves, or two teeth: a twentieth of the band.
STEP = 25

LIMEWASH = np.array([214, 200, 172], float)
RED_EARTH = np.array([158, 66, 48], float)
OXBLOOD = np.array([104, 14, 30], float)
IRON = np.array([78, 69, 63], float)
WARM = np.array([1.0, 0.985, 0.955])


def blur(field: np.ndarray, radius: float) -> np.ndarray:
    reach = max(1, int(3 * radius))
    weights = np.exp(-0.5 * (np.arange(-reach, reach + 1) / radius) ** 2)
    weights /= weights.sum()
    for axis in (0, 1):
        pad = [(0, 0), (0, 0)]
        pad[axis] = (reach, reach)
        wide = np.pad(field, pad, mode="edge")
        size = field.shape[axis]
        field = sum(
            weight * np.take(wide, np.arange(i, i + size), axis=axis)
            for i, weight in enumerate(weights)
        )
    return field


def places(width: int, height: int) -> tuple[np.ndarray, np.ndarray]:
    """Where every pixel lies, in units."""
    y, x = np.mgrid[0 : height * SCALE, 0 : width * SCALE].astype(float)
    return x / SCALE, y / SCALE


def picture(rgb: np.ndarray, alpha: np.ndarray) -> Image.Image:
    return Image.fromarray(
        np.dstack([np.clip(rgb, 0, 255), alpha * 255]).astype(np.uint8), "RGBA"
    )


def mix(under: np.ndarray, over: np.ndarray, share: np.ndarray) -> np.ndarray:
    return under * (1 - share[..., None]) + over * share[..., None]


def bend(*corners: tuple[float, float]) -> list[tuple[float, float]]:
    """One pull of the brush, led by four points."""
    a, b, c, d = (np.array(corner, float) for corner in corners)
    t = np.linspace(0, 1, 18)[:, None]
    line = (
        (1 - t) ** 3 * a + 3 * (1 - t) ** 2 * t * b + 3 * (1 - t) * t**2 * c + t**3 * d
    )
    return [tuple(point) for point in line]


def ornament(quarry: str) -> np.ndarray:
    """The pattern along the band, 1 where the brush has been."""
    fine = 8
    sheet = Image.new("L", (BAND_WIDTH * fine, BAND_HEIGHT * fine), 0)
    draw = ImageDraw.Draw(sheet)

    def pull(points: list[tuple[float, float]], thick: float) -> None:
        scaled = [(x * fine, y * fine) for x, y in points]
        draw.line(scaled, fill=255, width=int(thick * fine), joint="curve")
        end = thick * fine / 2
        for x, y in (scaled[0], scaled[-1]):
            draw.ellipse((x - end, y - end, x + end, y + end), fill=255)

    def fill(points: list[tuple[float, float]]) -> None:
        draw.polygon([(x * fine, y * fine) for x, y in points], fill=255)

    halves = np.arange(-1, 2 * BAND_WIDTH // STEP + 1) * STEP / 2
    if quarry == "carthage":
        # The sea, wave after wave.
        for x in np.arange(-1, BAND_WIDTH // STEP + 1) * STEP:
            pull(
                bend((x - 3, 15.6), (x + 9, 16.4), (x + 7.4, 4.2), (x + 16, 4.4))
                + bend((x + 16, 4.4), (x + 22.8, 4.6), (x + 22.7, 12.6), (x + 17, 12.4))
                + bend((x + 17, 12.4), (x + 13.2, 12.2), (x + 14, 7.8), (x + 17, 8.6)),
                2.1,
            )
    elif quarry == "rome":
        # Laurel.
        pull([(-4, 10), (BAND_WIDTH + 4, 10)], 1.1)
        t = np.linspace(0, 1, 22)[:, None]
        for x in halves:
            for side in (-1, 1):
                foot = np.array([x + 1.0, 10 + 0.6 * side])
                way = np.array([12.0, 6.0 * side])
                across = np.array([-way[1], way[0]]) / np.hypot(*way)
                swell = np.sin(np.pi * t**0.85) * 2.3 * across
                leaf = np.vstack(
                    [foot + way * t + swell, (foot + way * t - swell)[::-1]]
                )
                fill([tuple(point) for point in leaf])
    else:
        # Wolf's teeth.
        for x in halves:
            fill([(x + 0.8, 17), (x + 11.7, 17), (x + 6.25, 4.2)])
    small = sheet.resize((BAND_WIDTH * SCALE, BAND_HEIGHT * SCALE), Image.LANCZOS)
    laid = np.zeros((CANVAS[1] * SCALE, CANVAS[0] * SCALE))
    top, left = (MARGIN + BAND_Y) * SCALE, (MARGIN + HANDLE + BAND_X) * SCALE
    laid[top : top + small.height, left : left + small.width] = np.asarray(small) / 255
    return laid


def handle(out: np.ndarray, y: np.ndarray) -> np.ndarray:
    """How deep a point lies in a dove's tail, `out` units away from the tablet."""
    half = TALL * (0.205 + 0.20 * np.clip(out / HANDLE, -0.3, 1.3))
    ends = np.minimum(out + 9, HANDLE - out)
    return np.minimum(ends, (half - np.abs(y - TALL / 2)) * 0.93)


def paint_tablet(quarry: str, seed: int) -> Image.Image:
    rng = np.random.default_rng(seed)
    x, y = places(*CANVAS)
    x, y = x - MARGIN - HANDLE, y - MARGIN
    shape = x.shape
    wear = cloud(rng, shape, 40) * 0.60 + cloud(rng, shape, 13) * 0.42
    tails = np.maximum(handle(-x, y), handle(x - BODY, y))
    body = np.minimum(np.minimum(x, BODY - x), np.minimum(y, TALL - y))
    inside = np.maximum(body, tails) + wear
    # Its edges have been knocked, wide and shallow, most of them low down.
    for _ in range(7):
        edge = 0 if rng.random() < 0.4 else TALL
        cx, size = rng.uniform(20, BODY - 20), rng.uniform(1.6, 3.4)
        knock = np.hypot((x - cx) / rng.uniform(2.4, 4.6), y - edge) - size
        inside = np.minimum(inside, knock + cloud(rng, shape, 10) * 0.8)

    # The relief: a raised border, a field within it, and the bed of the paint.
    field = np.minimum(
        np.minimum(x - 6.5, BODY - 6.5 - x), np.minimum(y - 5.5, TALL - 5.5 - y)
    )
    outside = (x < -1) | (x > BODY + 1)
    bed = np.minimum(
        np.minimum(x - BAND_X + 1.6, BAND_X + BAND_WIDTH + 1.6 - x),
        np.minimum(y - BAND_Y + 1.6, BAND_Y + BAND_HEIGHT + 1.6 - y),
    )
    bed = bed + wear * 0.25
    height = 2.3 * smooth(-0.2, 3.4, inside)
    height -= 1.25 * smooth(0, 2.6, field + wear * 0.4)
    height -= 0.95 * smooth(0, 2.2, np.where(outside, tails - 5 + wear * 0.4, -9))
    height -= 1.15 * smooth(-0.2, 1.5, bed)
    height += 0.12 * cloud(rng, shape, 18) + 0.035 * rng.normal(0, 1, shape)
    down, across = np.gradient(blur(height, 1.0) * SCALE)
    # The sun stands to the right and above, as it does over the wall.
    slope = np.clip(down * 0.85 - across * 0.75, -1.2, 1.1)
    light = 0.845 + np.where(slope > 0, 0.135, 0.27) * slope
    light += 0.026 * cloud(rng, shape, 110) + 0.012 * cloud(rng, shape, 16)
    light += 0.007 * rng.normal(0, 1, shape) - 0.055 * smooth(TALL * 0.5, TALL, y)
    for _ in range(18):
        cx, cy, size = (
            rng.uniform(0, BODY),
            rng.uniform(4, TALL - 4),
            rng.uniform(0.7, 1.7),
        )
        pit = np.exp(-(((x - cx) / (size * 1.4)) ** 2 + ((y - cy) / size) ** 2))
        light -= 0.10 * pit * np.clip(0.8 - (y - cy) / size, -0.5, 1)
    rgb = colour(STONES[quarry][0]) * light[..., None] * WARM

    # Under the paint lies limewash, and on that the ornament, drawn in red earth.
    grain = 0.93 + 0.035 * cloud(rng, shape, 26) + 0.02 * cloud(rng, shape, 5)
    lime = LIMEWASH * (grain + 0.01 * rng.normal(0, 1, shape))[..., None]
    drawn = ornament(quarry)
    drawn = np.clip((drawn - 0.72 * blur(drawn, 1.7)) * 2.1, 0, 1) * 0.50
    drawn *= np.clip(
        0.60 + 0.55 * cloud(rng, shape, 12) + 0.25 * cloud(rng, shape, 4), 0.12, 1
    )
    rgb = mix(rgb, mix(lime, RED_EARTH, drawn), smooth(0.5, 1.7, bed))
    shade = 1 - smooth(1.2, 4.6, y - BAND_Y + 1.6)
    shade += 0.6 * (1 - smooth(1.0, 3.6, BAND_X + BAND_WIDTH + 1.6 - x))
    rgb *= (1 - 0.30 * np.clip(shade, 0, 1) * smooth(0.6, 1.8, bed))[..., None]

    # An iron nail holds each tail.
    for nail in (-HANDLE * 0.52, BODY + HANDLE * 0.52):
        off_x, off_y = x - nail, y - TALL / 2
        rgb *= (1 - 0.45 * np.exp(-((np.hypot(off_x + 0.8, off_y - 1.2) / 3.9) ** 4)))[
            ..., None
        ]
        dome = 0.78 + 0.7 * np.clip((off_x * 0.5 - off_y * 0.7) / 3.0, -0.6, 1)
        head = 1 - smooth(2.7, 3.3, np.hypot(off_x, off_y))
        rgb = mix(rgb, IRON * dome[..., None], head)

    solid = smooth(-0.4, 0.4, inside)
    dark = blur(np.roll(solid, 7, axis=0), 9.0) * 0.60 * (1 - solid)
    alpha = solid + dark
    mixed = rgb * solid[..., None] + SHADOW * 0.5 * dark[..., None]
    return picture(mixed / np.maximum(alpha, 1e-4)[..., None], alpha)


def paint_band(quarry: str, seed: int) -> tuple[Image.Image, Image.Image]:
    """The band, and the flakes into which it breaks. Each is a hundredth of his life."""
    rng = np.random.default_rng(seed)
    x, y = places(*CANVAS)
    x, y = x - MARGIN - HANDLE - BAND_X, y - MARGIN - BAND_Y
    shape = x.shape

    # Every point belongs to the nearest flake. They lie high, low and between by turns.
    bent_x = x + cloud(rng, shape, 13) * 1.9 + cloud(rng, shape, 5) * 0.8
    bent_y = y + cloud(rng, shape, 13) * 1.9 + cloud(rng, shape, 5) * 0.8
    turns = np.resize([0.20, 0.78, 0.48, 0.92, 0.30, 0.66, 0.08], FLAKES)
    heights = (turns + rng.uniform(-0.12, 0.12, FLAKES)) * BAND_HEIGHT
    nearest = np.full(shape, 1e9)
    second = np.full(shape, 1e9)
    flake = np.zeros(shape, int)
    for i in range(FLAKES):
        middle = (i + 0.5) * PITCH
        away = np.hypot(
            bent_x - middle - rng.uniform(-0.45, 0.45) * PITCH, bent_y - heights[i]
        ) - rng.uniform(-0.9, 0.9)
        away = np.where(np.abs(x - middle) < REACH - 2, away, 1e8)
        closer = away < nearest
        second = np.where(closer, nearest, np.minimum(second, away))
        flake = np.where(closer, i, flake)
        nearest = np.where(closer, away, nearest)

    edge = np.minimum(np.minimum(x, BAND_WIDTH - x), np.minimum(y, BAND_HEIGHT - y))
    edge = edge + cloud(rng, shape, 40) * 0.8 + cloud(rng, shape, 9) * 0.5
    laid = smooth(-0.4, 0.4, edge)
    # It was laid on with long pulls of a broad brush.
    hairs = rng.uniform(-1, 1, (shape[0], 4)).astype(np.float32)
    streaks = Image.fromarray(hairs).resize((shape[1], shape[0]), Image.BICUBIC)
    tone = 1.045 + 0.060 * blur(np.asarray(streaks), 0.8)
    tone += 0.050 * cloud(rng, shape, 130) + 0.028 * cloud(rng, shape, 24)
    tone += rng.uniform(-0.02, 0.02, FLAKES)[flake]
    tone += 0.10 * (1 - smooth(0.6, 3.2, y))
    tone -= 0.13 * (1 - smooth(0.4, 4.4, BAND_HEIGHT - y))
    cracks = 1 - smooth(0.05, 0.75, second - nearest)
    pattern = ornament(quarry) * np.clip(0.86 + 0.22 * cloud(rng, shape, 9), 0, 1)
    rgb = PAINT_RED * np.array([1.10, 1.04, 0.90]) * (tone - 0.075 * cracks)[..., None]
    rgb = mix(rgb, OXBLOOD * tone[..., None], 0.60 * pattern)
    band = picture(rgb, laid)

    rows = -(-FLAKES // CELLS_IN_A_ROW)
    sheet = Image.new(
        "RGBA", (CELL[0] * CELLS_IN_A_ROW * SCALE, CELL[1] * rows * SCALE)
    )
    left, top = (MARGIN + HANDLE + BAND_X - REACH) * SCALE, (
        MARGIN + BAND_Y - SPARE
    ) * SCALE
    wide, tall = CELL[0] * SCALE, CELL[1] * SCALE
    for i in range(FLAKES):
        part = np.s_[
            top : top + tall, left + i * PITCH * SCALE : left + i * PITCH * SCALE + wide
        ]
        whole = (flake[part] == i).astype(float)
        # A little larger than its place, or the wall would show between two of them.
        grown = smooth(0.12, 0.30, blur(whole, 0.9)) * laid[part]
        # The broken edge that looks to the sun is as pale as the plaster on its back.
        lit = np.clip(whole - np.roll(whole, (1, -2), axis=(0, 1)), 0, 1)
        lit = blur(np.clip(lit + (grown > 0.2) * (whole < 0.5) * 0.6, 0, 1), 0.6) * 0.42
        piece = picture(mix(rgb[part], LIMEWASH * 1.08, lit), grown)
        cell = (i % CELLS_IN_A_ROW * wide, i // CELLS_IN_A_ROW * tall)
        sheet.paste(piece, cell)
    return band, sheet


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    output = Path(sys.argv[1])
    output.mkdir(parents=True, exist_ok=True)
    for seed, quarry in enumerate(STONES):
        band, flakes = paint_band(quarry, 9 + seed)
        for name, art in (
            ("tablet", paint_tablet(quarry, 17 + seed)),
            ("paint", band),
            ("flakes", flakes),
        ):
            art.save(output / f"{name}_{quarry}.png", optimize=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
