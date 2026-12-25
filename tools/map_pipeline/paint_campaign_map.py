#!/usr/bin/env python3
"""Paint the campaign map: the Mediterranean as a painted relief on white plaster.

The renderer draws the whole map with one mesh and one shader from the four
pictures this script writes into assets/campaign_map/:

  campaign_painted.jpg    the finished painting: land, woods, snow, rivers, sea
  campaign_fields.png     red: light on the bare plaster relief (0.5 is flat),
                          green: distance to the coast (0.5 is the coast),
                          blue: distance to the edge of the province
  campaign_provinces.png  red: number of the province, in the order of provinces.json,
                          green: number of the nearest neighbour, 0 is the sea
  campaign_arrival.png    16 bit: when Hannibal's march reaches a place, in
                          missions. Land is bare plaster until then.

It reads only files that are already in assets/campaign_map/: real heights
(ETOPO 2022), coasts and rivers (Natural Earth), the provinces and the march.

  python3 tools/map_pipeline/paint_campaign_map.py [--width 4096] [--out DIR]

Needs numpy, scipy, opencv-python and Pillow.
"""

import argparse
import heapq
import json
import math
import os
from pathlib import Path

import cv2
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

ROOT = Path(__file__).resolve().parents[2]
ASSETS = Path(os.environ.get("CAMPAIGN_MAP_ASSETS", ROOT / "assets" / "campaign_map"))
LON, LAT = (-10.0, 18.0), (30.0, 47.5)
# One degree of longitude is shorter than one of latitude; this is how much.
ASPECT = (LON[1] - LON[0]) * math.cos(math.radians(sum(LAT) / 2)) / (LAT[1] - LAT[0])
REFERENCE = 2048  # every length below is in pixels of a map this wide
HOME_PROVINCES = ("iberia_carthaginian", "carthage_core", "numidia", "libya")
ARRIVAL_RANGE = (-3.0, 9.5)


def pigment(code):
    return np.array([int(code[i : i + 2], 16) / 255 for i in (1, 3, 5)], np.float32)


MEADOW, WHEAT, SAND = map(pigment, ("#b9be7e", "#dcc48a", "#ead3a4"))
WOOD, DRY_WOOD, ROCK, SNOW = map(pigment, ("#7f9a61", "#a8a66b", "#bda995", "#f7f3ec"))
DEEP, SEA, SHELF, SHORE = map(pigment, ("#5b9ca3", "#6dacae", "#91c3ba", "#d3e6d4"))
SHADE = np.array([0.58, 0.51, 0.60], np.float32)
SUN = np.array([1.0, 0.95, 0.82], np.float32)


def mix(a, b, t):
    return a + (b - a) * (t[..., None] if np.ndim(t) == 2 else t)


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


class Canvas:
    def __init__(self, width):
        self.w, self.h = width, round(width / ASPECT)
        self.s = width / REFERENCE

    def at(self, uv):
        return uv[0] * self.w, (1 - uv[1]) * self.h

    def blur(self, a, sigma):
        return cv2.GaussianBlur(a, (0, 0), sigma * self.s)

    def grid(self):
        y, x = np.mgrid[0 : self.h, 0 : self.w].astype(np.float32)
        return x, y

    def noise(self, size, octaves=3, stretch=(1.0, 1.0), seed=0):
        random = np.random.default_rng(1000 + seed)
        out = np.zeros((self.h, self.w), np.float32)
        weight, total = 1.0, 0.0
        for octave in range(octaves):
            cx, cy = (size * self.s / 2**octave * k for k in stretch)
            grid = random.random((int(self.h / cy) + 3, int(self.w / cx) + 3))
            ox, oy = map(float, random.random(2))
            mx = np.arange(self.w, dtype=np.float32) / cx + ox
            my = np.arange(self.h, dtype=np.float32) / cy + oy
            mx, my = (m.astype(np.float32) for m in np.meshgrid(mx, my))
            out += weight * cv2.remap(
                grid.astype(np.float32),
                mx,
                my,
                cv2.INTER_CUBIC,
                borderMode=cv2.BORDER_REFLECT,
            )
            total += weight
            weight *= 0.5
        return out / total

    def polygons(self, rings):
        image = Image.new("L", (self.w * 2, self.h * 2))
        draw = ImageDraw.Draw(image)
        for ring, value in rings:
            draw.polygon([(x * 2, y * 2) for x, y in map(self.at, ring)], fill=value)
        return np.asarray(image.resize((self.w, self.h), Image.BOX), np.float32) / 255


def load(name):
    return json.loads((ASSETS / name).read_text())


def read_land(c):
    rings = []
    for feature in load("land_uv.geojson")["features"]:
        geometry = feature["geometry"]
        parts = geometry["coordinates"]
        for part in [parts] if geometry["type"] == "Polygon" else parts:
            rings.append((part[0], 255))
            rings += [(hole, 0) for hole in part[1:]]
    return c.polygons(rings)


def read_heights(c):
    meta = load("terrain_height.json")
    raw = np.asarray(Image.open(ASSETS / "terrain_height.png")).astype(np.float32)
    metres = raw / 65535 * (meta["max_m"] - meta["min_m"]) + meta["min_m"]
    return cv2.resize(metres, (c.w, c.h), interpolation=cv2.INTER_CUBIC)


def relief(c, heights, solid):
    """Heights as a sculptor would leave them: big forms, a few gullies."""
    up = np.where(solid, np.maximum(heights, 8), 0).astype(np.float32)
    gy, gx = np.gradient(c.blur(up, 5))
    slope = np.hypot(gx, gy) + 1e-6
    x, y = c.grid()
    grain, gullies = c.noise(9, 2, seed=5) - 0.5, np.zeros_like(up)
    for i in range(-9, 10):
        reach = i * 1.1 * c.s
        gullies += cv2.remap(
            grain,
            (x + gx / slope * reach).astype(np.float32),
            (y + gy / slope * reach).astype(np.float32),
            cv2.INTER_LINEAR,
            borderMode=cv2.BORDER_REFLECT,
        )
    steep = np.clip(slope * c.s / 60, 0, 1)
    form = c.blur(up, 2) + gullies / 19 * steep * 1500
    return up, c.blur(np.where(solid, form, 0).astype(np.float32), 1)


def light(c, form, solid):
    """Sun low from the upper left: slopes, long shadows, dim valleys."""
    exaggeration, sun = 0.0125, (-0.80, -0.60)
    altitude = math.radians(38)

    def lambert(sigma):
        gy, gx = np.gradient(c.blur(form, sigma) * exaggeration * c.s)
        facing = -(gx * sun[0] + gy * sun[1]) * math.cos(altitude) + math.sin(altitude)
        return facing / np.sqrt(gx * gx + gy * gy + 1) / math.sin(altitude)

    lit = 0.5 * lambert(1.0) + 0.5 * lambert(4.5)
    # The land is a slab that stands on the water, the ranges stand on the land.
    slab = np.where(solid, form * exaggeration * c.s + 5.5 * c.s, 0).astype(np.float32)
    roof = np.zeros_like(slab)
    for i in range(1, int(70 * c.s)):
        shift = np.float32([[1, 0, -sun[0] * i], [0, 1, -sun[1] * i]])
        moved = cv2.warpAffine(slab, shift, (c.w, c.h), borderMode=cv2.BORDER_REPLICATE)
        roof = np.maximum(roof, moved - i * 0.46)
    cast = c.blur(np.clip((roof - slab) / (6 * c.s), 0, 1), 1.6)
    hollow = np.clip((c.blur(form, 14) - form) * exaggeration / 9, 0, 1)
    return lit, cast, hollow


def shine(colour, lit, cast, hollow, shade=SHADE, glow=0.36):
    dark = np.clip(1 - lit, 0, 1)[..., None]
    bright = np.clip(lit - 1, 0, 1)[..., None]
    out = colour * (1 - dark * (1 - shade)) * (1 - cast[..., None] * 0.6 * (1 - shade))
    out = out * (1 - hollow[..., None] * 0.14)
    return out + bright * glow * SUN * (1.04 - out)


def paint_land(c, up, lit, cast, hollow, land):
    x, y = c.grid()
    lat = LAT[1] - (LAT[1] - LAT[0]) * y / c.h
    broad, middle, fine = (
        c.noise(260, 3, seed=1),
        c.noise(90, 3, seed=2),
        c.noise(22, 3, seed=3),
    )
    one = np.ones((c.h, c.w, 1), np.float32)
    high = c.blur(up, 6)

    dry = step(45.5, 37.5, lat + (broad - 0.5) * 9)
    desert = step(35.6, 32.8, lat + (broad - 0.5) * 2.5 + step(500, 1400, high) * 1.4)
    colour = mix(mix(MEADOW * one, WHEAT * one, dry), SAND * one, desert)

    favour = middle * 0.60 + fine * 0.16 - 0.5 * step(1500, 1900, high)
    favour += 0.42 * step(150, 800, high) * (1 - 0.62 * dry)
    wood = step(0.525, 0.55, c.blur(favour, 1.5))
    wood *= step(34.2, 35.0, lat + (broad - 0.5) * 2 + (fine - 0.5))
    colour = mix(colour, mix(WOOD * one, DRY_WOOD * one, dry), wood * 0.9)
    crowns = wood * (2.2 + 5.5 * (c.blur(c.noise(7, 2, seed=41), 0.6) - 0.5)) * c.s
    gy, gx = np.gradient(c.blur(crowns, 0.8))
    lit = lit * (1 + np.clip(gx * 0.8 + gy * 0.6, -0.6, 0.6) * 0.55)

    rock = step(1100, 1900, high - 350 * (lat < 37))
    colour = mix(colour, ROCK * one, rock * 0.85)
    cold = c.blur(up, 2.5) + (fine - 0.5) * 300 + 330 * step(42, 45, lat)
    colour = mix(colour, SNOW * one, step(1950, 2350, cold - 1100 * (lat < 35.5)))
    painted = shine(colour, lit, cast, hollow)

    image = Image.new("L", (c.w * 2, c.h * 2))
    draw = ImageDraw.Draw(image)
    for line in load("rivers_uv.json")["lines"]:
        draw.line(
            [(a * 2, b * 2) for a, b in map(c.at, line)],
            fill=255,
            width=max(1, round(c.s * 3.4)),
            joint="curve",
        )
    rivers = np.asarray(image.resize((c.w, c.h), Image.BOX), np.float32) / 255
    return mix(painted, SEA * one, np.clip(c.blur(rivers, 0.5) * 1.05, 0, 1) * land)


def paint_sea(c, heights, solid, cast):
    one = np.ones((c.h, c.w, 1), np.float32)
    offshore = ndimage.distance_transform_edt(~solid).astype(np.float32) / c.s
    depth = c.blur(np.where(solid, 0, np.maximum(-heights, 2)).astype(np.float32), 8)
    depth += (c.noise(90, 3, seed=2) - 0.5) * 200
    sea = mix(SHELF * one, SEA * one, step(70, 520, depth))
    sea = mix(sea, DEEP * one, step(700, 2600, depth))
    sea = mix(sea, SHELF * one, step(16, 2, offshore) * 0.8)
    sea = mix(sea, SHORE * one, step(3.4, 1.8, offshore) * 0.9)
    return sea * (1 - cast[..., None] * np.array([0.42, 0.34, 0.28], np.float32))


class Flood:
    """Cheapest way from the seeds to every cell of a coarse grid."""

    WIDTH = 512
    STEPS = [
        (dy, dx, math.hypot(dy, dx))
        for dy in range(-2, 3)
        for dx in range(-2, 3)
        if math.gcd(dy, dx) == 1
    ]

    def __init__(self, c, land, up):
        self.w, self.h = self.WIDTH, round(self.WIDTH / ASPECT)
        self.land = self.shrink(land)
        self.up = self.shrink(c.blur(up, 6))

    def shrink(self, a):
        return cv2.resize(
            a.astype(np.float32), (self.w, self.h), interpolation=cv2.INTER_AREA
        )

    def run(self, cost, seeds):
        far = 1e9
        dist = [[far] * self.w for _ in range(self.h)]
        name = np.zeros((self.h, self.w), np.int32)
        queue, cost = [], cost.tolist()
        for value, y, x, seed in seeds:
            if value < dist[y][x]:
                dist[y][x], name[y, x] = value, seed
                heapq.heappush(queue, (value, y, x))
        while queue:
            value, y, x = heapq.heappop(queue)
            if value > dist[y][x]:
                continue
            for dy, dx, length in self.STEPS:
                b, a = y + dy, x + dx
                if 0 <= b < self.h and 0 <= a < self.w:
                    there = value + length * 0.5 * (cost[y][x] + cost[b][a])
                    if there < dist[b][a]:
                        dist[b][a], name[b, a] = there, name[y, x]
                        heapq.heappush(queue, (there, b, a))
        return np.array(dist, np.float32), name


def draw_provinces(c, flood, provinces):
    """The surveyed polygons have ruler-straight sides; let the borders between
    their cores find the ridges instead."""
    image = Image.new("L", (flood.w, flood.h))
    draw = ImageDraw.Draw(image)
    for number, province in enumerate(provinces, 1):
        points = [(u * flood.w, (1 - v) * flood.h) for u, v in province["triangles"]]
        for i in range(0, len(points) - 2, 3):
            draw.polygon(points[i : i + 3], fill=number, outline=number)
    drawn = np.asarray(image)
    seeds = []
    for number in range(1, len(provinces) + 1):
        body = np.pad(ndimage.binary_fill_holes(drawn == number), 1, mode="edge")
        core = ndimage.distance_transform_edt(body)[1:-1, 1:-1]
        islet = (core > 0.5) & (flood.land > 0.3) & (core.max() < 3)
        ys, xs = np.nonzero((core > min(9, core.max() * 0.5)) | islet)
        seeds += [(0.0, y, x, number) for y, x in zip(ys, xs, strict=False)]
    ridge = np.clip((flood.up - cv2.GaussianBlur(flood.up, (0, 0), 9)) / 160, 0, 6)
    _, name = flood.run(np.where(flood.land > 0.2, 1 + ridge * 2.2, 6), seeds)

    x, y = c.grid()
    x += (c.noise(40, 3, seed=31) - 0.5) * 26 * c.s
    y += (c.noise(40, 3, seed=32) - 0.5) * 26 * c.s
    best = np.zeros((c.h, c.w), np.float32)
    numbers = np.zeros((c.h, c.w), np.uint8)
    for number in range(1, len(provinces) + 1):
        share = cv2.GaussianBlur((name == number).astype(np.float32), (0, 0), 1.6)
        share = cv2.resize(share, (c.w, c.h), interpolation=cv2.INTER_CUBIC)
        share = cv2.remap(
            share, x, y, cv2.INTER_LINEAR, borderMode=cv2.BORDER_REPLICATE
        )
        wins = share > best
        best[wins], numbers[wins] = share[wins], number
    return numbers, name


def march_arrival(c, flood, provinces, names):
    march = load("hannibal_path.json")["march"]
    points = np.array([(u * flood.w, (1 - v) * flood.h) for u, v in march["points"]])
    along = np.r_[0, np.cumsum(np.hypot(*np.diff(points, axis=0).T))]
    stages = [(0, -1)] + [
        (s["index"], s["order"]) for s in march["stops"] if "order" in s
    ]
    stage = np.interp(along, [along[i] for i, _ in stages], [o for _, o in stages])
    fine = np.linspace(0, along[-1], 900)
    first, per_mission = 0.030 * flood.w, 0.050 * flood.w
    seeds = []
    for px, py, s in zip(
        np.interp(fine, along, points[:, 0]),
        np.interp(fine, along, points[:, 1]),
        np.interp(fine, along, stage),
        strict=False,
    ):
        x, y = int(px), int(py)
        if 0 <= x < flood.w and 0 <= y < flood.h and flood.land[y, x] > 0.25:
            seeds.append((s - first / per_mission, y, x, 1))
    for number, province in enumerate(provinces, 1):
        if province["id"] in HOME_PROVINCES:
            ys, xs = np.nonzero((names == number) & (flood.land > 0.2))
            seeds += [(ARRIVAL_RANGE[0], y, x, 1) for y, x in zip(ys, xs, strict=False)]
    cost = np.where(flood.land > 0.25, 1 / per_mission, 60 / per_mission)
    when, _ = flood.run(cost, seeds)
    when = cv2.GaussianBlur(np.minimum(when, 40), (0, 0), 1.2)
    when = cv2.resize(when, (c.w, c.h), interpolation=cv2.INTER_CUBIC)
    # One smooth seam, like a day's work in a fresco, with a hair of dry brush.
    when += (c.noise(120, 2, seed=11) - 0.5) * 0.9
    return when + (c.noise(7, 2, (3.0, 0.5), 12) - 0.5) * 0.16


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--width", type=int, default=4096)
    parser.add_argument("--out", type=Path, default=ASSETS)
    options = parser.parse_args()
    options.out.mkdir(parents=True, exist_ok=True)
    cv2.setNumThreads(2)
    c = Canvas(options.width)
    provinces = load("provinces.json")["provinces"]

    land = read_land(c)
    solid = land > 0.5
    heights = read_heights(c)
    up, form = relief(c, heights, solid)
    lit, cast, hollow = light(c, form, solid)
    ground = paint_land(c, up, lit, cast, hollow, land)
    picture = mix(paint_sea(c, heights, solid, cast), ground, land)
    Image.fromarray((np.clip(picture, 0, 1) * 255 + 0.5).astype(np.uint8)).save(
        options.out / "campaign_painted.jpg", quality=90, subsampling=0
    )
    del ground, picture

    flood = Flood(c, land, up)
    numbers, names = draw_provinces(c, flood, provinces)
    when = march_arrival(c, flood, provinces, names)

    half = (c.w // 2, c.h // 2)
    calm = c.blur(lit, 1.7)
    tone = np.clip(1 - calm, 0, 1) + 0.6 * cast * np.clip(calm, 0, 1) + 0.3 * hollow
    tone = 0.5 - 0.44 * np.clip(tone, 0, 1) + 0.5 * np.clip(calm - 1, 0, 1) * (1 - cast)
    coast = ndimage.distance_transform_edt(solid) - ndimage.distance_transform_edt(
        ~solid
    )
    own = np.where(solid, numbers, 0)
    edge = np.zeros((c.h, c.w), np.float32)
    beyond = np.zeros((c.h, c.w), np.uint8)
    for number in range(1, len(provinces) + 1):
        inside = own == number
        if inside.any():
            away, (ys, xs) = ndimage.distance_transform_edt(inside, return_indices=True)
            edge[inside], beyond[inside] = away[inside], own[ys, xs][inside]
    fields = np.stack([tone, 0.5 + coast / c.s / 32, edge / c.s / 32], axis=2).astype(
        np.float32
    )
    fields = cv2.resize(np.clip(fields, 0, 1), half, interpolation=cv2.INTER_AREA)
    Image.fromarray((fields * 255 + 0.5).astype(np.uint8)).save(
        options.out / "campaign_fields.png", optimize=True
    )
    pair = np.stack([numbers, beyond, np.zeros_like(beyond)], axis=2)
    Image.fromarray(cv2.resize(pair, half, interpolation=cv2.INTER_NEAREST)).save(
        options.out / "campaign_provinces.png", optimize=True
    )
    low, high = ARRIVAL_RANGE
    when = cv2.resize(when, (half[0] // 2, half[1] // 2), interpolation=cv2.INTER_AREA)
    when = np.clip((when - low) / (high - low), 0, 1)
    Image.fromarray((when * 65535 + 0.5).astype(np.uint16)).save(
        options.out / "campaign_arrival.png", optimize=True
    )
    print(f"campaign map painted, {c.w} x {c.h}, into {options.out}")


if __name__ == "__main__":
    main()
