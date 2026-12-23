#!/usr/bin/env python3
"""Draws the effect pictures that nobody painted, into assets/fx: python3 fx_make.py

fx_flashes.png   4 x 4: muzzle flashes seen from the front, four versions a row. Halyard: a tight star. Scupper: wide and
                 ragged. Bodkin: small. The last row is a plain burst, for blasts and hits.
fx_tongues.png   2 x 2: the flash along the barrel, standing up with the muzzle at the bottom.
fx_ring.png      a ring on water, or of dust on the ground.
fx_case.png      an empty case lying along the picture.
White or grey, for the game to tint. The same every time.
"""
import pathlib

import numpy as np
from PIL import Image

OUT = pathlib.Path(__file__).resolve().parent.parent / "assets" / "fx"
N = 256


def place(n=N):
    u = (np.arange(n) + 0.5) / n * 2 - 1
    x, y = np.meshgrid(u, -u)
    return x, y, np.hypot(x, y), np.arctan2(y, x)


def smooth(a, b, v):
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def noise(rng, around, cells):
    """Smooth random numbers, 0 to 1, round a circle: `around` is the angle."""
    v = rng.random(cells)
    at = (around / (2 * np.pi) + 1) * cells
    i = np.floor(at).astype(int)
    f = at - i
    f = f * f * (3 - 2 * f)
    return v[i % cells] * (1 - f) + v[(i + 1) % cells] * f


def star(rng, rays, length, thin, core, ragged, evenly):
    x, y, r, a = place()
    out = 1.3 * np.exp(-((r / core) ** 2)) + 0.35 * np.exp(-((r / (2.4 * core)) ** 2))
    start = rng.random() * 2 * np.pi
    for k in range(rays):
        way = start + 2 * np.pi * (k + (1 - evenly) * (rng.random() - 0.5)) / rays
        far = length * (1 - ragged + ragged * rng.random() * 1.15)
        along = x * np.cos(way) + y * np.sin(way)
        beside = -x * np.sin(way) + y * np.cos(way)
        t = np.clip(along / far, 0, 1)
        wide = thin * (0.35 + 1.5 * t * (1 - t) * 2) * (0.7 + 0.6 * rng.random())
        out += (along > 0) * (1 - t) ** 1.2 * np.exp(-((beside / np.maximum(wide, 1e-3)) ** 2)) * (0.7 + 0.5 * rng.random())
    out *= 0.70 + 0.6 * noise(rng, a + 1.4 * r, 23) * (0.5 + noise(rng, a - 2.2 * r, 9))
    return (1 - np.exp(-1.25 * out)) * (1 - smooth(0.35, 0.96, r)) ** 0.8


def tongue(rng):
    """Bottom to top: narrow at the muzzle, widest a third up, torn at the end."""
    x, y, _, _ = place()
    t = np.clip((y + 0.94) / 1.8, 0, 1.05)
    bend = 0.05 * np.sin(5 * t + rng.random() * 6) * t
    wide = 0.10 + 0.30 * np.sin(np.pi * np.clip(t, 0, 1) ** 0.6) * (0.85 + 0.3 * rng.random())
    torn = np.interp(x[0], np.linspace(-1, 1, 24), rng.random(24))[None, :]
    body = 0.75 * np.exp(-(((x - bend) / wide) ** 2) * 1.6) * (1 - smooth(0.35 + 0.35 * torn, 0.72 + 0.28 * torn, t)) * smooth(-0.96, -0.88, y)
    hot = 1.1 * np.exp(-(((x - bend) / (0.45 * wide)) ** 2)) * (1 - smooth(0.2, 0.62, t)) * smooth(-0.96, -0.86, y)
    return 1 - np.exp(-1.2 * (body + hot))


def save(name, light, grey=None):
    a = np.clip(light, 0, 1)
    rgb = np.full(a.shape + (3,), 255.0) if grey is None else np.repeat((255 * np.clip(grey, 0, 1))[..., None], 3, 2)
    Image.fromarray(np.concatenate([rgb, 255 * a[..., None]], 2).round().astype(np.uint8), "RGBA").save(OUT / name, optimize=True)


def tile(pictures, across):
    rows = [np.concatenate(pictures[i:i + across], 1) for i in range(0, len(pictures), across)]
    return np.concatenate(rows, 0)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    rng = np.random.default_rng(20)
    flashes = [star(rng, 6, 0.95, 0.050, 0.15, 0.30, 0.75) for _ in range(4)]
    flashes += [star(rng, 15, 1.05, 0.075, 0.17, 0.80, 0.25) for _ in range(4)]
    flashes += [star(rng, 4, 0.72, 0.06, 0.15, 0.35, 0.6) for _ in range(4)]
    flashes += [star(rng, 21, 1.0, 0.11, 0.24, 0.65, 0.2) for _ in range(4)]
    save("fx_flashes.png", tile(flashes, 4))
    save("fx_tongues.png", tile([tongue(rng) for _ in range(4)], 2))

    _, _, r, a = place()
    lumps = 0.55 + 0.75 * noise(rng, a, 19) * (0.6 + 0.8 * noise(rng, a, 7))
    ring = np.exp(-(((r - 0.80) / 0.055) ** 2)) * lumps + 0.45 * np.exp(-(((r - 0.62) / 0.05) ** 2)) * noise(rng, a, 13)
    save("fx_ring.png", ring * (1 - smooth(0.93, 0.98, r)))

    x, y, _, _ = place(64)
    case = (np.abs(y) < 0.86) & (np.abs(x) < np.where(y > 0.55, 0.24, np.where(np.abs(y + 0.70) < 0.05, 0.26, 0.34)))
    shine = 0.45 + 0.5 * np.exp(-(((x + 0.10) / 0.10) ** 2)) - 0.22 * (x > 0.18)
    save("fx_case.png", np.asarray(Image.fromarray((case * 255).astype(np.uint8)).resize((64, 64), Image.BILINEAR)) / 255, shine)


if __name__ == "__main__":
    main()
