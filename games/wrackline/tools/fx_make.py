#!/usr/bin/env python3
"""Draws the effect pictures that nobody painted, into assets/fx: python3 fx_make.py

fx_flashes.png   4 x 4: muzzle flashes seen from the front, four versions a row. Halyard: a tight star. Scupper: wide and
                 ragged. Bodkin: small. The last row is a plain burst, for blasts and hits.
fx_tongues.png   2 x 2: the flash along the barrel, standing up with the muzzle at the bottom.
fx_rings.png     2 x 2: rings on water, broken and pushed out of round.
fx_gas_mist.png  2 x 2: low mist, lying on its side with the ground to the right, as light and thickness (fx_gas.py).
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


def rings():
    rng = np.random.default_rng(41)
    _, _, r, a = place(192)
    out = []
    for _ in range(4):
        bent = r * (1 + 0.10 * (noise(rng, a, 5) - 0.5) + 0.05 * (noise(rng, a, 11) - 0.5))
        ring = np.zeros_like(r)
        for at, thin, strong in ((0.80, 0.030, 1.0), (0.64, 0.028, 0.55), (0.50, 0.026, 0.30)):
            gaps = smooth(0.30, 0.75, noise(rng, a, 7) * 0.6 + noise(rng, a + 3 * r, 17) * 0.4)  # it does not close
            wide = thin * (0.5 + noise(rng, a, 9))
            ring += strong * gaps * np.exp(-(((bent - at) / wide) ** 2))
        out.append(ring * (1 - smooth(0.90, 0.98, r)))
    save("fx_rings.png", tile(out, 2))


def field(rng, h, w, cells_h, cells_w):
    """Smooth random numbers, 0 to 1, over a picture."""
    v = rng.random((cells_h + 2, cells_w + 2))
    y, x = np.meshgrid(np.linspace(0, cells_h, h, endpoint=False), np.linspace(0, cells_w, w, endpoint=False), indexing="ij")
    i, j = y.astype(int), x.astype(int)
    a, b = y - i, x - j
    a, b = a * a * (3 - 2 * a), b * b * (3 - 2 * b)
    return (v[i, j] * (1 - b) + v[i, j + 1] * b) * (1 - a) + (v[i + 1, j] * (1 - b) + v[i + 1, j + 1] * b) * a


def mist():
    rng = np.random.default_rng(77)
    long, high = 512, 128
    out = []
    for _ in range(4):
        n = sum(field(rng, long, high, c, max(c // 3, 2)) * s for c, s in ((5, 0.42), (11, 0.27), (23, 0.18), (47, 0.13)))
        up = 1 - (np.arange(high) + 0.5) / high  # 0 at the ground
        along = (np.arange(long) + 0.5) / long * 2 - 1
        top = 0.40 + 0.55 * (field(rng, long, 1, 7, 1) * 0.65 + field(rng, long, 1, 19, 1) * 0.35)  # tongues reach up
        body = (1 - smooth(0.15, 1.0, up[None, :] / top)) * smooth(0.0, 0.22, up)[None, :]
        a = np.clip(body * smooth(0.22, 0.75, n + 0.20 * body), 0, 1) * (1 - smooth(0.35, 0.97, np.abs(along)))[:, None]
        light = np.clip(0.62 + 0.38 * up[None, :] + 0.25 * (n - 0.5), 0, 1)
        out.append(np.stack([np.full_like(a, 0.5), np.broadcast_to(light, a.shape), np.zeros_like(a), a], -1))
    Image.fromarray((255 * tile(out, 2)).round().astype(np.uint8), "RGBA").save(OUT / "fx_gas_mist.png", optimize=True)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    rng = np.random.default_rng(20)
    flashes = [star(rng, 6, 0.95, 0.050, 0.15, 0.30, 0.75) for _ in range(4)]
    flashes += [star(rng, 15, 1.05, 0.075, 0.17, 0.80, 0.25) for _ in range(4)]
    flashes += [star(rng, 4, 0.72, 0.06, 0.15, 0.35, 0.6) for _ in range(4)]
    flashes += [star(rng, 21, 1.0, 0.11, 0.24, 0.65, 0.2) for _ in range(4)]
    save("fx_flashes.png", tile(flashes, 4))
    save("fx_tongues.png", tile([tongue(rng) for _ in range(4)], 2))

    rings()
    mist()

    x, y, _, _ = place(64)
    case = (np.abs(y) < 0.86) & (np.abs(x) < np.where(y > 0.55, 0.24, np.where(np.abs(y + 0.70) < 0.05, 0.26, 0.34)))
    shine = 0.45 + 0.5 * np.exp(-(((x + 0.10) / 0.10) ** 2)) - 0.22 * (x > 0.18)
    save("fx_case.png", np.asarray(Image.fromarray((case * 255).astype(np.uint8)).resize((64, 64), Image.BILINEAR)) / 255, shine)


if __name__ == "__main__":
    main()
