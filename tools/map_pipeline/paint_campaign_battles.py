#!/usr/bin/env python3
"""Paint the battles of the campaign map: one small picture per mission and the
standard that marks the next one, into assets/campaign_map/battles/.

The men are plain toy bodies; the elephant and the buildings are the game's own
meshes, sampled as points and lit by one sun from the upper left.

  python3 tools/map_pipeline/paint_campaign_battles.py 44 OUTDIR MESHES [NAME ...]

44 is the scale of the shipped pictures. MESHES holds the game's meshes as .tri
files: triangles of float32 corners, each x y z, normal x y z, u v, r g b and
the material number. Needed: elephant, carthage_defense_tower, roman_home and
roman_temple. Needs numpy, opencv-python and Pillow.
"""
import math
import os
import sys

import numpy as np

SC = float(sys.argv[1])
OUT = sys.argv[2]
K = os.path.join(sys.argv[3], "")
ONLY = sys.argv[4:]
os.makedirs(OUT, exist_ok=True)
R = np.random.default_rng(3)


def hx(s):
    return np.array([int(s[i : i + 2], 16) / 255 for i in (1, 3, 5)])


def rot(ax, d):
    c, s = math.cos(math.radians(d)), math.sin(math.radians(d))
    return {
        "x": np.array([[1, 0, 0], [0, c, -s], [0, s, c]]),
        "y": np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]]),
        "z": np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]]),
    }[ax]


class Cloud:
    def __init__(s, p, n, c):
        s.p, s.n, s.c = p, n, c

    def __add__(s, o):
        return Cloud(np.r_[s.p, o.p], np.r_[s.n, o.n], np.r_[s.c, o.c])

    def at(s, t=(0, 0, 0), k=1.0, m=None):
        p, n = (s.p * k, s.n) if m is None else ((s.p * k) @ m.T, s.n @ m.T)
        return Cloud(p + np.array(t), n, s.c)

    def tint(s, f):
        return Cloud(s.p, s.n, np.clip(s.c * f, 0, 1))

    def thin(s, q):
        i = R.random(len(s.p)) < q
        return Cloud(s.p[i], s.n[i], s.c[i])


# points per unit of area, at body size 1
D = max(9000.0, (SC * 3) ** 2 * 1.6)


def tri(name, mats=None, col=None, dens=None):
    d = np.fromfile(K + name + ".tri", np.float32).reshape(-1, 3, 12).astype(float)
    a, b, c = d[:, 0, :3], d[:, 1, :3], d[:, 2, :3]
    ar = np.linalg.norm(np.cross(b - a, c - a), axis=1) / 2
    n = max(1, int(ar.sum() * (dens or D)))
    i = R.choice(len(d), n, p=ar / ar.sum())
    u, v = R.random(n), R.random(n)
    f = u + v > 1
    u[f], v[f] = 1 - u[f], 1 - v[f]
    w = np.stack([1 - u - v, u, v], 1)
    p = np.einsum("ij,ijk->ik", w, d[i, :, :3])
    nn = np.einsum("ij,ijk->ik", w, d[i, :, 3:6])
    nn /= np.linalg.norm(nn, axis=1)[:, None] + 1e-9
    cc = np.clip(d[i, 0, 8:11], 0, 1)
    mid = d[i, 0, 11].astype(int)
    if mats:
        for k_, h in mats.items():
            cc[mid == k_] = hx(h)
    if col is not None:
        cc[:] = hx(col)
    return Cloud(p, nn, cc)


def ball(c, r, col, dens=None):
    r = np.broadcast_to(np.array(r, float), 3)
    n = int(4 * math.pi * (r.prod() ** (2 / 3)) * (dens or D)) + 40
    q = R.normal(size=(n, 3))
    q /= np.linalg.norm(q, axis=1)[:, None]
    m = q / r
    m /= np.linalg.norm(m, axis=1)[:, None]
    return Cloud(q * r + np.array(c), m, np.tile(hx(col), (n, 1)))


def limb(a, b, ra, rb, col, dens=None):
    a, b = np.array(a, float), np.array(b, float)
    ax = b - a
    L = np.linalg.norm(ax)
    ax /= L
    t = np.cross(ax, (0, 0, 1) if abs(ax[2]) < 0.9 else (1, 0, 0))
    t /= np.linalg.norm(t)
    u = np.cross(ax, t)
    n = int(2 * math.pi * (ra + rb) / 2 * L * (dens or D)) + 30
    s, th = R.random(n), R.random(n) * 2 * math.pi
    r = ra + (rb - ra) * s
    m = np.cos(th)[:, None] * t + np.sin(th)[:, None] * u + ax * (ra - rb) / L
    return Cloud(
        a
        + ax * (s * L)[:, None]
        + (np.cos(th)[:, None] * t + np.sin(th)[:, None] * u) * r[:, None],
        m / np.linalg.norm(m, axis=1)[:, None],
        np.tile(hx(col), (n, 1)),
    ) + ball(b, rb, col, dens)


def slab(lo, hi, col, dens=None):
    lo, hi = np.array(lo, float), np.array(hi, float)
    s = hi - lo
    o = None
    for ax in range(3):
        a, b = [q for q in range(3) if q != ax]
        for sg in (0, 1):
            n = int(s[a] * s[b] * (dens or D)) + 8
            p = lo + R.random((n, 3)) * s
            p[:, ax] = hi[ax] if sg else lo[ax]
            m = np.zeros((n, 3))
            m[:, ax] = 1 if sg else -1
            c = Cloud(p, m, np.tile(hx(col), (n, 1)))
            o = c if o is None else o + c
    return o


LIGHT = np.array([-0.62, 0.66, 0.42])
LIGHT /= np.linalg.norm(LIGHT)


def render(cloud, W, H, scale, origin, pitch=36, ss=3, water=None):
    """picture (RGBA, straight) of a cloud; origin: pixel of (0,0,0); the shadow on the ground is part of the picture"""
    cp, sp = math.cos(math.radians(pitch)), math.sin(math.radians(pitch))
    w, h, s = W * ss, H * ss, scale * ss
    ox, oy = origin[0] * ss, origin[1] * ss

    def proj(p):
        return (
            ox + p[:, 0] * s,
            oy - (p[:, 1] * cp - p[:, 2] * sp) * s,
            p[:, 1] * sp + p[:, 2] * cp,
        )

    # shadow map
    t = np.cross(LIGHT, (0, 1, 0))
    t /= np.linalg.norm(t)
    u = np.cross(t, LIGHT)
    q = s * 0.8
    a, b, z = cloud.p @ t * q, cloud.p @ u * q, cloud.p @ LIGHT
    a0, b0 = a.min() - 2, b.min() - 2
    sw, sh = int(a.max() - a0) + 4, int(b.max() - b0) + 4
    sm = np.full(sw * sh, -1e9)
    k = (b - b0).astype(int) * sw + (a - a0).astype(int)
    np.maximum.at(sm, k, z)
    sm = sm.reshape(sh, sw)
    import cv2

    def shade(p, bias):
        x, y, zz = ((p @ t) * q - a0), ((p @ u) * q - b0), p @ LIGHT
        o = np.zeros(len(p))
        for dx, dy in (
            (0, 0),
            (2, 0),
            (-2, 0),
            (0, 2),
            (0, -2),
            (1.5, 1.5),
            (-1.5, 1.5),
            (1.5, -1.5),
            (-1.5, -1.5),
        ):
            xi, yi = (x + dx).astype(int), (y + dy).astype(int)
            ok = (xi >= 0) & (yi >= 0) & (xi < sw) & (yi < sh)
            v = np.full(len(p), -1e9)
            v[ok] = sm[yi[ok], xi[ok]]
            o += v > zz + bias
        return o / 9

    lit = np.clip(cloud.n @ LIGHT, 0, 1) * (1 - shade(cloud.p, 0.035))
    sky = 0.5 + 0.5 * cloud.n[:, 1]
    k = np.clip(0.20 + 0.92 * lit + 0.16 * sky, 0, 1.25)[:, None]
    dark = np.array([0.50, 0.40, 0.50])
    col = (
        cloud.c
        * (
            dark * (1 - np.clip(k, 0, 1))
            + np.clip(k, 0, 1) * np.array([1.04, 1.0, 0.94])
        )
        + np.clip(k - 1, 0, 1) * 0.25
    )
    x, y, z = proj(cloud.p)
    xi, yi = x.astype(int), y.astype(int)
    ok = (xi >= 0) & (yi >= 0) & (xi < w) & (yi < h) & (cloud.p[:, 1] > -0.002)
    o = np.argsort(z[ok], kind="stable")
    idx = (yi[ok] * w + xi[ok])[o]
    rgb = np.zeros((w * h, 3))
    al = np.zeros(w * h)
    rgb[idx] = col[ok][o]
    al[idx] = 1
    rgb = rgb.reshape(h, w, 3)
    al = al.reshape(h, w)
    # holes between points
    hole = al < 0.5
    f = cv2.morphologyEx(al, cv2.MORPH_CLOSE, np.ones((3, 3)))
    fill = hole & (f > 0.5)
    bl = cv2.blur(rgb, (3, 3))
    ba = cv2.blur(al, (3, 3))
    rgb[fill] = bl[fill] / np.maximum(ba[fill], 1e-3)[:, None]
    al = np.maximum(al, f)
    gy, gx = np.mgrid[0:h, 0:w]
    g = np.stack(
        [(gx + 0.5 - ox) / s, np.zeros_like(gx, float), (gy + 0.5 - oy) / s / sp], -1
    ).reshape(-1, 3)
    gs = shade(g, 0.0).reshape(h, w)
    gs = cv2.GaussianBlur(gs, (0, 0), 0.5 * ss)
    gs *= 0.46
    sc = np.array([0.20, 0.13, 0.22])
    A = al + gs * (1 - al)
    C = (rgb * al[..., None] + sc * (gs * (1 - al))[..., None]) / np.maximum(A, 1e-4)[
        ..., None
    ]
    P = np.dstack([C * A[..., None], A])
    P = cv2.resize(P, (W, H), interpolation=cv2.INTER_AREA)
    P[..., :3] /= np.maximum(P[..., 3:], 1e-4)
    return np.clip(P, 0, 1)


def save(P, path):
    from PIL import Image

    Image.fromarray((P * 255 + 0.5).astype(np.uint8), "RGBA").save(path)


SK, BRONZE, STEEL = "#e8b083", "#c98f3f", "#8f8f95"


def man(kind, spear=True, dens=None):
    "one toy soldier, 1.35 high with his helmet, facing +z"
    rome = kind == "rome"
    T = "#b3262c" if rome else "#e3c79a"
    d = dens or D
    m = (
        limb((-0.10, 0.30, 0), (-0.11, 0.05, 0.02), 0.065, 0.055, SK, d)
        + limb((0.10, 0.30, 0), (0.11, 0.05, 0.02), 0.065, 0.055, SK, d)
        + ball((-0.11, 0.035, 0.05), (0.06, 0.04, 0.10), "#5a3420", d)
        + ball((0.11, 0.035, 0.05), (0.06, 0.04, 0.10), "#5a3420", d)
    )
    m = (
        m
        + limb((0, 0.30, 0), (0, 0.66, 0), 0.20, 0.145, T, d)
        + limb(
            (0, 0.47, 0), (0, 0.67, 0), 0.176, 0.155, STEEL if rome else "#6f2560", d
        )
        + ball((0, 0.93, 0.01), (0.185, 0.20, 0.19), SK, d)
    )
    for sx in (-1, 1):
        m = m + limb(
            (0.17 * sx, 0.66, 0),
            (0.25 * sx, 0.47, 0.12),
            0.06,
            0.05,
            T if rome else SK,
            d,
        )
    if rome:
        m = (
            m
            + ball((0, 0.985, -0.01), (0.205, 0.19, 0.21), BRONZE, d).cut(
                lambda p: p[:, 1] > 0.94
            )
            + plume(d)
            + shield_r(d)
        )
    else:
        m = (
            m
            + ball((0, 1.0, -0.01), (0.20, 0.23, 0.205), BRONZE, d).cut(
                lambda p: p[:, 1] > 0.955
            )
            + ball((0, 1.25, -0.01), 0.035, BRONZE, d)
            + shield_c(d)
        )
    if spear:
        m = (
            m
            + limb((0.29, 0.02, 0.16), (0.29, 1.62, 0.10), 0.014, 0.014, "#7a4a28", d)
            + limb((0.29, 1.60, 0.10), (0.29, 1.80, 0.095), 0.032, 0.004, "#c9c9cf", d)
        )
    return m


def cut(s, f):
    i = f(s.p)
    return Cloud(s.p[i], s.n[i], s.c[i])


Cloud.cut = cut


def plume(d):
    o = None
    for i in range(9):
        a = math.radians(-62 + i * 15.5)
        c = ball(
            (0, 0.985 + 0.245 * math.cos(a), -0.01 - 0.245 * math.sin(a)),
            (0.035, 0.062, 0.062),
            "#c4232b",
            d,
        )
        o = c if o is None else o + c
    return o


def shield_r(d):
    n = int(0.62 * 0.42 * d * 2.4)
    u, v = R.random(n) * 2 - 1, R.random(n) * 2 - 1
    th = u * 0.62
    r = 0.30
    e = (abs(v) < 1) & (abs(u) ** 5 + abs(v) ** 5 < 1.0)
    p = np.stack(
        [np.sin(th) * r * 1.1, 0.52 + v * 0.33, 0.02 + np.cos(th) * r - 0.06], 1
    )[e]
    m = np.stack([np.sin(th), 0 * th, np.cos(th)], 1)[e]
    c = np.tile(hx("#a81f27"), (e.sum(), 1))
    edge = abs(u[e]) ** 5 + abs(v[e]) ** 5 > 0.62
    c[edge] = hx("#e0a63a")
    c[(abs(u[e]) < 0.10)] = hx("#e9c27a")
    boss = np.hypot(u[e], v[e] * 1.2) < 0.30
    c[boss] = hx("#d9d2c4")
    return Cloud(p - (0.10, 0, 0), m, c) + Cloud(
        p * (1, 1, 1) - (0.10, 0, 0.02), -m, np.tile(hx("#7a4a28"), (len(p), 1))
    )


def shield_c(d):
    n = int(math.pi * 0.33**2 * d * 2.6)
    a, q = R.random(n) * 2 * math.pi, np.sqrt(R.random(n))
    p = np.stack(
        [
            np.cos(a) * q * 0.33 - 0.12,
            0.55 + np.sin(a) * q * 0.33,
            0.24 + 0.07 * (1 - q**2),
        ],
        1,
    )
    m = np.stack([np.cos(a) * q * 0.45, np.sin(a) * q * 0.45, np.ones(n)], 1)
    m /= np.linalg.norm(m, axis=1)[:, None]
    c = np.tile(hx("#f1e3c4"), (n, 1))
    c[q > 0.84] = hx("#d49a3c")
    c[(q > 0.30) & (q < 0.52)] = hx("#7a2468")
    c[q < 0.16] = hx("#d49a3c")
    return Cloud(p, m, c) + Cloud(p - (0, 0, 0.02), -m, np.tile(hx("#7a4a28"), (n, 1)))


def elephant(dens=None, tower=True):
    d = dens or D
    e = tri("elephant", col="#a59ea1", dens=d * 3.4).at(k=1.9)
    p = e.p
    if not tower:
        return e
    back = p[(abs(p[:, 0] - BACK) < 0.15)][:, 1].max()
    y = back - 0.06
    # a purple cloth over the back, on it a small crenellated box with two men
    cloth = e.cut(lambda q: (abs(q[:, 0] - BACK) < 0.42) & (q[:, 1] > back - 0.72))
    n = cloth.n.copy()
    c = np.tile(hx("#8a2f77"), (len(n), 1))
    edge = (cloth.p[:, 1] < back - 0.62) | (abs(cloth.p[:, 0] - BACK) > 0.36)
    c[edge] = hx("#efe3cb")
    cloth = Cloud(cloth.p + n * 0.025, n, c)
    box = slab(
        (BACK - 0.36, y, -0.34), (BACK + 0.36, y + 0.46, 0.34), "#c08a52", d
    ) + slab(
        (BACK - 0.39, y + 0.16, -0.37), (BACK + 0.39, y + 0.24, 0.37), "#efe3cb", d
    )
    for x in (-0.29, 0, 0.29):
        for z in (-0.30, 0.30):
            box = box + slab(
                (BACK + x - 0.08, y + 0.46, z - 0.05),
                (BACK + x + 0.08, y + 0.60, z + 0.05),
                "#c08a52",
                d,
            )

    def man_(x):
        return (
            ball((BACK + x, y + 0.72, 0), (0.13, 0.15, 0.13), SK, d)
            + ball((BACK + x, y + 0.80, 0), (0.15, 0.13, 0.15), BRONZE, d)
            + limb(
                (BACK + x, y + 0.3, 0), (BACK + x, y + 0.6, 0), 0.13, 0.11, "#e3c79a", d
            )
        )

    return e + cloth + box + man_(-0.15) + man_(0.17)


BACK = -0.27


def crowd(proto, spots, jitter=0.05, seed=1):
    r = np.random.default_rng(seed)
    o = None
    for x, z, a in spots:
        c = proto.at(
            (x + r.normal() * jitter, 0, z + r.normal() * jitter),
            0.97 + 0.06 * r.random(),
            rot("y", a + r.normal() * 6),
        )
        o = c if o is None else o + c
    return o


rome, carth = man("rome", dens=D), man("carthage", dens=D)
rome0, carth0 = man("rome", False, D), man("carthage", False, D)


def half(c, y):
    q = c.cut(lambda p: p[:, 1] > y)
    return q.at((0, -y, 0))


def horse(col, d):
    m = (
        ball((0, 0.78, 0), (0.21, 0.24, 0.46), col, d)
        + limb((0, 0.86, 0.32), (0, 1.22, 0.56), 0.15, 0.10, col, d)
        + ball((0, 1.24, 0.68), (0.085, 0.10, 0.20), col, d)
        + limb((0, 0.92, -0.44), (0, 0.45, -0.60), 0.05, 0.03, "#3a241c", d)
        + limb((0, 1.38, 0.48), (0, 1.02, 0.24), 0.045, 0.05, "#3a241c", d)
    )
    for x, z, k in (
        (-0.12, 0.30, 0.10),
        (0.12, 0.30, -0.05),
        (-0.12, -0.30, 0.05),
        (0.12, -0.30, -0.10),
    ):
        m = m + limb((x, 0.70, z), (x, 0.06, z + k), 0.075, 0.045, col, d)
    return m


def rider(who, col):
    up = (rome if who == "rome" else carth).cut(lambda p: p[:, 1] > 0.32)
    return horse(col, D) + up.at((0, 0.62, -0.02))


def ground(poly_r, col, squash=1.0, y=0.004, seed=0, wob=0.12, k=1.0):
    "a flat patch: water, snow"
    r = np.random.default_rng(seed)
    n = int(math.pi * poly_r**2 * squash * D * 0.9 * k)
    a, q = r.random(n) * 2 * math.pi, np.sqrt(r.random(n))
    e = 1 + wob * (np.sin(3 * a + seed) + 0.6 * np.sin(5 * a + 2 * seed))
    p = np.stack(
        [
            np.cos(a) * q * poly_r * e,
            np.full(n, y),
            np.sin(a) * q * poly_r * squash * e,
        ],
        1,
    )
    c = np.tile(hx(col), (n, 1))
    rim = q > 0.945
    c[rim] = hx("#dcebdc" if col.startswith("#6") else "#efe3cb")
    return Cloud(p, np.tile((0, 1.0, 0), (n, 1)), c)


def rock(c, r, col, seed, top=None):
    b = ball((0, 0, 0), r, col, D)
    q = b.p / np.array(r)
    f = (
        1
        + 0.16 * np.sin(q @ np.array([5.1, 3.2, 1.7]) + seed)
        + 0.10 * np.sin(q @ np.array([-3.3, 6.2, 7.1]) + seed * 2)
    )
    p = b.p * f[:, None]
    facet = np.round((b.n + 0.10 * np.sin(q * 6 + seed)) * 1.7) / 1.7
    facet /= np.linalg.norm(facet, axis=1)[:, None] + 1e-6
    o = Cloud(p + np.array(c), 0.4 * b.n + 0.6 * facet, b.c.copy())
    if top:
        k = (o.n[:, 1] > 0.45) & (o.p[:, 1] > top[1])
        o.c[k] = hx(top[0])
    return o.cut(lambda p: p[:, 1] > 0)


def reeds(spots, col="#7f8f4a"):
    o = None
    for i, (x, z) in enumerate(spots):
        for j in range(7):
            a = j * 0.9 + i
            c = limb(
                (x, 0, z),
                (
                    x + 0.16 * math.cos(a),
                    0.42 + 0.1 * math.sin(3 * a),
                    z + 0.16 * math.sin(a),
                ),
                0.022,
                0.006,
                col,
                D,
            )
            o = c if o is None else o + c
    return o


W_ = "#6dacae"


def rhone():
    raft = None
    for i in range(9):
        c = limb(
            (-1.25, 0.12, -0.86 + i * 0.215),
            (1.25, 0.12, -0.86 + i * 0.215),
            0.105,
            0.105,
            "#a8743f" if i % 2 else "#96642f",
            D,
        )
        raft = c if raft is None else raft + c
    e = elephant(D, False)
    s = (
        ground(3.4, W_, 0.52)
        + raft
        + slab((-1.0, 0.20, -0.8), (-0.86, 0.30, 0.85), "#7a4a28", D)
        + slab((0.86, 0.20, -0.8), (1.0, 0.30, 0.85), "#7a4a28", D)
        + e.at((0, 0.24, 0), 0.95, rot("y", 0))
    )
    return (
        s
        + carth.at((-0.98, 0.24, 0.62), 1, rot("y", -40))
        + limb((-1.6, 0.9, 1.35), (-0.85, 1.0, 0.70), 0.02, 0.02, "#7a4a28", D)
        + carth0.at((2.35, 0, 1.15), 1, rot("y", -70))
        + carth.at((2.75, 0, 0.35), 1, rot("y", -80))
        + rome.at((-2.7, 0, -0.9), 0.0001)
    )


def alps():
    s = (
        rock((1.5, 0, -1.0), (1.35, 2.7, 1.0), "#a8968a", 1, ("#f7f3ec", 0.75))
        + rock((-0.4, 0, -1.35), (1.2, 1.9, 0.9), "#b09d90", 4, ("#f7f3ec", 0.6))
        + rock((2.8, 0, -0.5), (0.8, 1.35, 0.7), "#a8968a", 7, ("#f7f3ec", 0.5))
        + ground(3.1, "#f3eee4", 0.42)
    )
    return (
        s
        + elephant(D, False).at((0.55, 0, 0.35), 0.92, rot("y", 180))
        + crowd(
            carth, [(-1.35, 0.35, -90), (-2.15, 0.55, -90), (2.35, 0.75, -90)], seed=4
        )
    )


def ticinus():
    return (
        ground(3.1, "#c3c283", 0.50, seed=6)
        + rider("carthage", "#efe6d8").at((0.75, 0, 0.35), 1, rot("y", -82))
        + rider("carthage", "#8a5a38").at((1.9, 0, -0.45), 1, rot("y", -78))
        + rider("carthage", "#c9a070").at((2.5, 0, 0.75), 1, rot("y", -86))
        + rider("rome", "#7a4a30").at((-1.05, 0, -0.1), 1, rot("y", 80))
        + rider("rome", "#3f2c28").at((-2.15, 0, 0.65), 1, rot("y", 84))
    )


def trebia():
    s = ground(3.3, W_, 0.55, seed=2) + crowd(
        half(rome, 0.34),
        [
            (-1.9, -0.7, 80),
            (-1.0, -0.85, 75),
            (-1.55, 0.05, 82),
            (-0.55, 0.1, 80),
            (-1.2, 0.85, 78),
            (-2.3, 0.55, 80),
        ],
        seed=5,
    )
    return (
        s
        + crowd(
            carth,
            [
                (1.35, -0.75, -80),
                (1.7, 0.05, -84),
                (1.4, 0.85, -80),
                (2.5, -0.4, -84),
                (2.55, 0.55, -80),
            ],
            seed=6,
        )
        + reeds([(0.75, -1.3), (0.5, 1.35), (3.0, 1.1)])
    )


def trasimene():
    s = (
        ground(3.75, "#b9be7e", 0.56, y=0.002, seed=8)
        + ground(2.2, W_, 0.60, seed=3, y=0.03, k=4).at((-1.35, 0, 0.85))
        + rock((1.7, 0, -0.95), (1.9, 0.95, 0.85), "#8ea562", 3)
    )
    col = [(-2.5 + i * 0.78, -0.55 - 0.10 * math.sin(i), 90) for i in range(4)]
    return (
        s
        + crowd(rome, col, seed=7)
        + crowd(
            carth, [(1.15, -0.95, -60), (1.95, -0.85, -65), (2.75, -0.75, -65)], seed=8
        ).at((0, 0.92, 0))
        + crowd(carth, [(1.35, 0.35, -75), (2.15, 0.55, -80)], seed=9)
        + reeds([(0.35, 1.35), (-0.2, 1.75)])
    )


def cannae():
    o = [
        (math.cos(a) * 2.75, math.sin(a) * 1.55, 0)
        for a in np.linspace(math.radians(-62), math.radians(242), 15)
    ]
    o = [(x, z, math.degrees(math.atan2(-x, -z))) for x, z, _ in o]
    b = [(-0.95 + 0.64 * i, -0.55 + 0.62 * j, 0) for i in range(4) for j in range(3)]
    b = [(x, z, math.degrees(math.atan2(x + 0.01, z + 0.01))) for x, z, _ in b]
    return (
        ground(3.35, "#dcc48a", 0.66, seed=9, wob=0.06)
        + crowd(rome0, b, 0.06, 10)
        + crowd(carth, o, 0.06, 11)
    )


def capua():
    def t(n, k, x, z, a=0):
        return tri(n, dens=D * k * k * 0.9).at((x, 0, z), k, rot("y", a))

    return (
        ground(3.2, "#cfc185", 0.62, seed=12, wob=0.07)
        + t("carthage_defense_tower", 0.30, -2.05, 0)
        + t("carthage_defense_tower", 0.30, 2.05, 0)
        + slab((-1.65, 0, -0.2), (-0.55, 1.15, 0.2), "#efe2c8", D)
        + slab((0.55, 0, -0.2), (1.65, 1.15, 0.2), "#efe2c8", D)
        + slab((-1.65, 0.28, 0.2), (-0.55, 0.50, 0.23), "#8a2f77", D)
        + slab((0.55, 0.28, 0.2), (1.65, 0.50, 0.23), "#8a2f77", D)
        + slab((-0.62, 0, -0.26), (-0.42, 1.5, 0.26), "#e3d2b2", D)
        + slab((0.42, 0, -0.26), (0.62, 1.5, 0.26), "#e3d2b2", D)
        + slab((-0.70, 1.35, -0.30), (0.70, 1.62, 0.30), "#efe2c8", D)
        + slab((-0.42, 0, -0.05), (0.42, 1.35, 0.0), "#5a3420", D)
        + t("roman_home", 0.34, -1.0, -1.35, 20)
        + t("roman_temple", 0.22, 0.85, -1.35, -60)
        + crowd(carth, [(-1.1, 0.75, 0), (0, 0.85, 0), (1.1, 0.75, 0)], seed=12)
    )


def zama():
    e = elephant(D)
    s = (
        ground(3.7, "#ead3a4", 0.52, seed=4, wob=0.07)
        + e.at((1.25, 0, -0.85), 0.92, rot("y", 180))
        + e.at((1.75, 0, 0.95), 0.92, rot("y", 176))
    )
    return (
        s
        + crowd(
            rome,
            [
                (-2.75, -1.1, 90),
                (-1.95, -1.1, 90),
                (-2.75, 0.0, 90),
                (-1.95, 0.0, 90),
                (-2.75, 1.1, 90),
                (-1.95, 1.1, 90),
            ],
            seed=13,
        )
        + crowd(carth, [(3.0, 0.05, -90)], seed=14)
    )


SCENES = dict(
    crossing_the_rhone=rhone,
    crossing_the_alps=alps,
    battle_of_ticino=ticinus,
    battle_of_trebia=trebia,
    battle_of_trasimene=trasimene,
    battle_of_cannae=cannae,
    campania_campaign=capua,
    battle_of_zama=zama,
)
W, H = round(8.9 * SC), round(5.2 * SC)


# A battle that is still ahead: the same figures before anybody has painted them.
def bare(path):
    from PIL import Image

    rgba = np.asarray(Image.open(path).convert("RGBA")).astype(float)
    light = (rgba[..., :3] @ (0.344, 0.5, 0.156) / 255) ** 0.62
    shade, lime = np.array([116, 92, 70.0]), np.array([253, 247, 231.0])
    rgba[..., :3] = shade + (lime - shade) * light[..., None]
    Image.fromarray(rgba.round().astype("uint8")).save(
        path.replace(".png", "_bare.png"), optimize=True
    )


for name, f in SCENES.items():
    if ONLY and name not in ONLY:
        continue
    save(render(f(), W, H, SC, (3.76 * SC, H * 0.66)), f"{OUT}/{name}.png")
    bare(f"{OUT}/{name}.png")
    print(name, W, H, flush=True)


# The standard that stands where the next battle is: a Punic crescent and disc on a purple swallowtail, planted in the ground.
def standard():
    s = limb((0, 0, 0), (0, 2.55, 0), 0.045, 0.04, "#7a4a28", D) + ball(
        (0, 2.68, 0), 0.10, "#c98f3f", D
    )
    n = int(1.7 * 0.95 * D * 2.2)
    r = np.random.default_rng(5)
    u, v = r.random(n), r.random(n)
    k = u < 1 - 0.24 * (1 - np.abs(2 * v - 1))
    u, v = u[k], v[k]
    z = 0.13 * np.sin(u * 6.0 + 0.4) * u
    p = np.stack([0.05 + u * 1.55, 1.48 + v * 0.95 - 0.10 * u, z], 1)
    dz = 0.13 * 6.0 * np.cos(u * 6.0 + 0.4) * u / 1.55
    m = np.stack([-dz, 0 * dz + 0.1, np.ones(len(u))], 1)
    m /= np.linalg.norm(m, axis=1)[:, None]
    c = np.tile(hx("#8a2f77"), (len(u), 1))
    e = (v < 0.09) | (v > 0.91)
    c[e] = hx("#efe3cb")
    x, y = (u - 0.40) * 1.55, (v - 0.50) * 0.95
    disc = np.hypot(x, y - 0.13) < 0.115
    moon = (np.hypot(x, y + 0.07) < 0.27) & (np.hypot(x, y - 0.06) > 0.245) & (y < 0.10)
    c[disc | moon] = hx("#efe3cb")
    return s + Cloud(p, m, c) + Cloud(p - (0, 0, 0.02), -m, c)


if not ONLY or "standard" in ONLY:
    save(
        render(standard(), round(H * 1.4), H, SC * 1.55, (H * 0.2, H * 0.94), pitch=20),
        f"{OUT}/standard.png",
    )
    print("standard", H, H)
