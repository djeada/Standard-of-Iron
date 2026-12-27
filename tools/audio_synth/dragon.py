"""The Iron Sepulcher's dragon. One broken voice across its whole life."""

from __future__ import annotations

import math
import random

import dsp
import instruments as inst
from dsp import apply, at_db, env_perc, env_swell, mix, place, seconds


def _throat(duration: float, start: float, end: float, seed: int, peak: float):
    """Irregular glottal pulses pass through the chest, throat and open skull.

    The folds alternate in strength and slip in and out of step. Grit remains
    on the breath even as the vibration deep in the chest dies away.
    """
    rng = random.Random(dsp.salt(seed))
    length = seconds(duration)
    breath = dsp.pink(length, seed + 1)
    source = []
    phase = 1.0
    pitch = strength = 0.0
    strong = True
    for i, air in enumerate(breath):
        if phase >= 1.0:
            phase -= 1.0
            t = i / length
            bend = 12.0 * math.sin(math.pi * t) + 3.5 * math.sin(19.0 * t)
            pitch = dsp.detune(start + (end - start) * t + bend)
            pitch *= rng.uniform(0.86, 1.16)
            strength = rng.uniform(0.68, 1.0) if strong else rng.uniform(0.15, 0.58)
            strong = not strong
        opening = math.sin(math.pi * phase) ** 2
        pulse = math.exp(-phase * 16.0) * math.sin(phase * 26.0)
        source.append(strength * (pulse + (0.32 + opening) * air))
        phase += pitch / dsp.SR

    chest = dsp.bandpass(source, 114.0, 1.2)
    throat = dsp.moving_bandpass(source, 540.0, 229.0, 2.7)
    skull = dsp.moving_bandpass(source, 1490.0, 760.0, 3.2)
    rasp = dsp.bandpass(breath, 2400.0, 1.8)
    voice = mix(
        at_db(chest, -3.0),
        at_db(throat, -1.0),
        at_db(skull, -6.0),
        at_db(rasp, -15.0),
    )
    return apply(dsp.softclip(voice, 2.1), env_swell(length, peak, 0.75))


def rouse():
    # The rattle of the grave bindings precedes the bellow.
    iron = at_db(inst.mail(0.36, 932), -12.0)
    throat = at_db(_throat(1.95, 78.0, 31.0, 933, 0.24), -2.0)
    rumble = at_db(inst.whoosh(1.6, 935, 135.0, 58.0), -6.0)
    return dsp.tail(place(mix(iron, rumble), throat, 0.08), 0.19, 0.4)


def wing():
    # Leather pulls tight, then the outer fingers slap the column of air.
    joint = at_db(inst.creak(0.26, 943, 390.0, 216.0, 36.0), -12.0)
    rush = at_db(inst.whoosh(0.66, 944, 241.0, 63.0, 0.85), -1.0)
    sail = at_db(inst.whoosh(0.53, 945, 970.0, 183.0), -9.0)
    snap = at_db(inst.shield(104.0, 0.14, 946), -11.0)
    out = place(mix(joint, rush), sail, 0.07)
    return place(out, snap, 0.19 + dsp.variant() * 0.018)


def inhale():
    # End before projectile release so an interrupted wind-up stays quiet.
    draw = at_db(inst.breath(0.88, 952, inhale=True, pitch=0.56), -2.0)
    rattle = at_db(_throat(0.83, 34.0, 76.0, 953, 0.77), -5.0)
    whistle = at_db(inst.whoosh(0.35, 955, 820.0, 2300.0), -12.0)
    return place(mix(draw, rattle), whistle, 0.53)


def fire():
    n = seconds(0.91)
    jet = dsp.moving_bandpass(dsp.pink(n, 964), 980.0, 115.0, 0.71)
    pressure = dsp.sweep(140.0, 48.0, seconds(0.28), 0.52)
    sparks = dsp.grains(n, 965, 132, 0.85, (3.0, 11.0), (1500.0, 6400.0), 1.3)
    blast = mix(
        at_db(apply(pressure, env_perc(len(pressure), 0.006, 1.8)), -4.0),
        at_db(apply(jet, env_perc(n, 0.018, 1.4)), 0.0),
        at_db(apply(sparks, env_swell(n, 0.33)), -9.0),
        at_db(_throat(0.78, 89.0, 36.0, 966, 0.17), -3.5),
    )
    return dsp.softclip(blast, 1.6)


def fall():
    rattle = at_db(_throat(1.05, 93.0, 24.0, 972, 0.12), -2.0)
    tumble = at_db(inst.whoosh(0.93, 974, 1430.0, 92.0), -8.0)
    out = place(rattle, tumble, 0.08)
    impact = at_db(inst.shield(75.0, 0.38, 975), -1.0)
    out = place(out, impact, 0.89)
    out = place(out, at_db(inst.bronze(241.0, 0.48, 977), -10.0), 0.95)
    bones = dsp.grains(seconds(0.79), 978, 57, 0.9, (9.0, 41.0), (400.0, 2900.0), 1.8)
    return place(out, at_db(apply(bones, env_perc(len(bones))), -4.0), 0.9)
