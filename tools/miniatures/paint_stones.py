#!/usr/bin/env python3
"""Paints the stones of the wall at the foot of the screen.

    paint_stones.py OUTPUT_DIRECTORY

Every stone is one picture that the interface stretches in the middle, so its two ends
stay as they are. The upper part is the top of the wall, on which the miniatures stand;
the lower part is the face, on which the words are painted.
"""

import sys
from pathlib import Path

import numpy as np
from PIL import Image

# Two pixels of the picture are one pixel of a 2560 x 1440 screen.
SCALE = 2
WIDTH = 220 * SCALE
LEDGE = 26 * SCALE
FACE = 84 * SCALE
ROUNDING = 4.5 * SCALE

SHADOW = np.array([64, 40, 36], float)
STONES = {
    "rome": ["#e3d3b0", "#d9c69f", "#e9dcbd", "#d3bf97"],
    "carthage": ["#ece4d2", "#e2d7c0", "#f1ead9", "#dfd3bb"],
    # Stones the dead have dragged from their own graves.
    "grave": ["#a9a896", "#9d9c8b", "#b2b1a0", "#979686"],
}
PAINT_RED = np.array([163, 32, 42], float)
PURPLE = np.array([91, 42, 134], float)
SOOT = np.array([44, 46, 40], float)
BANDS = {"rome": PAINT_RED, "carthage": PURPLE, "grave": SOOT}


def colour(text: str) -> np.ndarray:
    return np.array([int(text[i : i + 2], 16) for i in (1, 3, 5)], float)


def cloud(rng: np.random.Generator, shape: tuple[int, int], size: float) -> np.ndarray:
    """Soft unevenness between -1 and 1, with patches about `size` pixels wide."""
    rows, columns = (max(2, int(n / size) + 2) for n in shape)
    seeds = Image.fromarray(rng.uniform(-1, 1, (rows, columns)).astype(np.float32))
    return np.asarray(seeds.resize((shape[1], shape[0]), Image.BICUBIC))


def smooth(low: float, high: float, value: np.ndarray) -> np.ndarray:
    t = np.clip((value - low) / (high - low), 0, 1)
    return t * t * (3 - 2 * t)


def paint(tint: np.ndarray, seed: int, band: bool) -> Image.Image:
    rng = np.random.default_rng(seed)
    shape = (LEDGE + FACE, WIDTH)
    y, x = np.mgrid[0 : shape[0], 0 : shape[1]].astype(float)

    # The ends are worn, never straight.
    wear = cloud(rng, shape, 26) * 1.2 + cloud(rng, shape, 9) * 0.7
    left = x - 1.5 + wear
    right = WIDTH - 2.5 - x + cloud(rng, shape, 24) * 1.6
    far = y - 2 + cloud(rng, shape, 30) * 1.6
    lip = y - LEDGE + cloud(rng, shape, 40) * 1.5

    # The sun stands to the right: the top is brightest, the right ends catch it.
    light = np.where(lip < 0, 1.03, 0.0)
    face = 0.885 + 0.03 * np.exp(-np.maximum(lip, 0) / (10 * SCALE))
    light = np.where(lip >= 0, face, light)
    light += 0.11 * np.exp(-((lip / (0.45 * ROUNDING)) ** 2))
    light -= 0.30 * (1 - smooth(0, ROUNDING, left))
    light += 0.07 * (1 - smooth(0, ROUNDING, right))
    light -= 0.10 * (1 - smooth(0, ROUNDING * 1.4, far)) * (lip < 0)
    light += 0.024 * cloud(rng, shape, 90) + 0.010 * cloud(rng, shape, 14)
    light += 0.007 * rng.normal(0, 1, shape)

    # A few pits, darker above and lit on the lower rim.
    for _ in range(7):
        cx, cy = rng.uniform(12, WIDTH - 12), rng.uniform(LEDGE + 8, shape[0] - 6)
        rx, ry = rng.uniform(2, 5) * SCALE / 2, rng.uniform(1.5, 3) * SCALE / 2
        pit = np.exp(-(((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2))
        light -= 0.11 * pit * np.clip(0.8 - (y - cy) / ry, -0.5, 1)

    warm = np.array([1.0, 0.985, 0.955])
    rgb = tint * light[..., None] * np.where(lip[..., None] >= 0, warm, 1.0)
    if band:
        dry = 0.80 + 0.35 * cloud(rng, shape, 6) + 0.2 * cloud(rng, shape, 30)
        edge = lip / SCALE + 0.7 * cloud(rng, shape, 18)
        stripe = (
            smooth(4.5, 5.7, edge) * (1 - smooth(9.6, 10.8, edge)) * np.clip(dry, 0, 1)
        )
        rgb = (
            rgb * (1 - stripe[..., None])
            + PURPLE * light[..., None] * stripe[..., None]
        )

    solid = smooth(-0.7, 0.7, left) * smooth(-0.7, 0.7, right) * smooth(-0.7, 0.7, far)
    # Behind the joint it is dark, so two stones never show the grass between them.
    joint = (lip >= -ROUNDING) & (solid < 1)
    rgb = np.where(
        joint[..., None], rgb * solid[..., None] + SHADOW * (1 - solid[..., None]), rgb
    )
    alpha = np.where(lip >= -ROUNDING, 1.0, solid)
    picture = np.dstack([np.clip(rgb, 0, 255), alpha * 255])
    return Image.fromarray(picture.astype(np.uint8), "RGBA")


def paint_block(tint: np.ndarray, band: np.ndarray, seed: int) -> Image.Image:
    """One block of the battlements that stand for a man's life."""
    rng = np.random.default_rng(seed)
    columns, rows, top = 31 * SCALE, 35 * SCALE, 8 * SCALE
    shape = (rows, columns)
    y, x = np.mgrid[0:rows, 0:columns].astype(float)
    left = x - 1.5 + cloud(rng, shape, 14) * 0.9
    right = columns - 2.5 - x + cloud(rng, shape, 14) * 0.9
    far = y - 1.5 + cloud(rng, shape, 16) * 0.8
    near = rows - 1.5 - y + cloud(rng, shape, 16) * 0.8
    lip = y - top + cloud(rng, shape, 18) * 0.9
    light = np.where(lip < 0, 1.05, 0.90)
    light += 0.10 * np.exp(-((lip / (0.4 * ROUNDING)) ** 2))
    light -= 0.26 * (1 - smooth(0, ROUNDING, left))
    light += 0.05 * (1 - smooth(0, ROUNDING, right))
    light -= 0.16 * (1 - smooth(0, ROUNDING, near))
    light += 0.02 * cloud(rng, shape, 30) + 0.007 * rng.normal(0, 1, shape)
    rgb = tint * light[..., None]
    edge = lip / SCALE + 0.4 * cloud(rng, shape, 12)
    stripe = smooth(8.6, 9.6, edge) * (1 - smooth(14.0, 15.0, edge))
    stripe *= np.clip(0.86 + 0.25 * cloud(rng, shape, 6), 0, 1)
    rgb = rgb * (1 - stripe[..., None]) + band * light[..., None] * stripe[..., None]
    solid = np.ones(shape)
    for side in (left, right, far, near):
        solid = solid * smooth(-0.7, 0.7, side)
    return Image.fromarray(
        np.dstack([np.clip(rgb, 0, 255), solid * 255]).astype(np.uint8), "RGBA"
    )


def paint_rubble(tint: np.ndarray, seed: int) -> Image.Image:
    """What is left where such a block has fallen."""
    rng = np.random.default_rng(seed)
    columns, rows = 31 * SCALE, 14 * SCALE
    y, x = np.mgrid[0:rows, 0:columns].astype(float)
    rgb = np.broadcast_to(SHADOW, (rows, columns, 3)).copy()
    alpha = np.zeros((rows, columns))
    middles = sorted(rng.uniform(0.3, 0.86, 6))
    for depth in middles:
        cx, cy = rng.uniform(6, columns - 6), depth * rows
        rx = rng.uniform(1.6, 4.4) * SCALE * (0.6 + 0.5 * depth)
        ry = rx * rng.uniform(0.55, 0.75)
        off = np.hypot((x - cx) / rx, (y - cy) / ry)
        fallen = 0.32 * (
            1
            - smooth(
                0.7, 1.5, np.hypot((x - cx + rx * 0.5) / rx, (y - cy - ry * 0.45) / ry)
            )
        )
        rgb = np.where((fallen > alpha)[..., None], SHADOW, rgb)
        alpha = np.maximum(alpha, fallen)
        body = 1 - smooth(1 - 1.2 / ry, 1 + 0.6 / ry, off)
        light = 0.93 + 0.16 * (x - cx) / rx - 0.22 * (y - cy) / ry
        rgb = rgb * (1 - body[..., None]) + tint * light[..., None] * body[..., None]
        alpha = np.maximum(alpha, body)
    return Image.fromarray(
        np.dstack([np.clip(rgb, 0, 255), alpha * 255]).astype(np.uint8), "RGBA"
    )


def paint_ring(
    size: tuple[int, int], width: float, seed: int, strength: float
) -> Image.Image:
    """A ring laid down with one pull of the brush, seen from the height of the camera."""
    rng = np.random.default_rng(seed)
    columns, rows = (n * SCALE for n in size)
    shape = (rows, columns)
    y, x = np.mgrid[0:rows, 0:columns].astype(float)
    dx = (x - columns / 2 + 0.5) / (columns / 2 - width * SCALE)
    dy = (y - rows / 2 + 0.5) / (rows / 2 - width * SCALE)
    turn = np.arctan2(dy, dx)
    off = (np.hypot(dx, dy) - 1) * np.hypot(
        (columns / 2 - width * SCALE) * np.cos(turn),
        (rows / 2 - width * SCALE) * np.sin(turn),
    )
    # The brush runs a little dry on its way round.
    thick = width * SCALE * (0.62 - 0.16 * np.sin(turn / 2 + 0.6))
    alpha = 1 - smooth(
        thick - 0.8, thick + 0.8, np.abs(off + 0.5 * cloud(rng, shape, 12))
    )
    alpha *= np.clip(0.92 + 0.2 * cloud(rng, shape, 7), 0, 1) * strength
    rgb = np.broadcast_to(PAINT_RED, (*shape, 3))
    return Image.fromarray(np.dstack([rgb, alpha * 255]).astype(np.uint8), "RGBA")


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    output = Path(sys.argv[1])
    output.mkdir(parents=True, exist_ok=True)
    for nation, tints in STONES.items():
        for index, tint in enumerate(tints):
            seed = 100 * (nation == "carthage") + index
            picture = paint(colour(tint), seed, nation == "carthage")
            picture.save(output / f"stone_{nation}_{index + 1}.png", optimize=True)
        seed = sum(map(ord, nation))
        paint_block(colour(tints[0]), BANDS[nation], seed).save(
            output / f"block_{nation}.png", optimize=True
        )
        paint_rubble(colour(tints[1]), seed).save(
            output / f"rubble_{nation}.png", optimize=True
        )
    paint_ring((88, 26), 3.2, 7, 1.0).save(output / "ring.png", optimize=True)
    paint_ring((20, 8), 1.5, 8, 0.85).save(output / "empty.png", optimize=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
