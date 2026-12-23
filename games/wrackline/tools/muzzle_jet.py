#!/usr/bin/env python3
"""Paints the flame that stands out of a muzzle, seen from the side: assets/fx/fx_muzzle_jet_1..3.png.
The muzzle is the middle of the lower edge. White, with the shape in the alpha, like the stars seen from the front."""
import os
import numpy as np
from PIL import Image

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../assets/fx")
N = 512


def noise(rng, cells, stretch):
    a = (rng.random((max(2, cells // stretch), cells)) * 255).astype(np.uint8)
    return np.asarray(Image.fromarray(a).resize((N, N), Image.BICUBIC), np.float32) / 255 - .5


y, x = np.mgrid[0:N, 0:N]
t, s = 1 - (y + .5) / N, ((x + .5) / N - .5) * 2            # along it, from the muzzle; across, -1..1
for k in range(3):
    rng = np.random.default_rng(20 + k)
    warp = noise(rng, 7, 1) * .34 * t + noise(rng, 18, 2) * .16 * t
    q = s + warp
    wide = .46 * np.clip(t / .16, 0, 1) ** .5 * np.clip(1 - t, 0, 1) ** .85 + .02
    body = np.clip(1.25 - (np.abs(q) / wide) ** 1.6, 0, 1)
    tongues = np.zeros_like(body)
    for _ in range(5):                                       # thin ones that run ahead and aside
        a, reach, w = rng.uniform(-.62, .62), rng.uniform(.55, .96), rng.uniform(.018, .040)
        off = np.abs(s - a * t ** 1.15 + warp * .6)
        tongues = np.maximum(tongues, np.exp(-(off / (w * (1.15 - t / reach).clip(.08, 1))) ** 2) * np.clip((reach - t) / .3, 0, 1))
    ragged = np.clip(.75 + 1.3 * noise(rng, 26, 2) + (1 - t) * .5, 0, 1)
    glow = .20 * np.exp(-(np.abs(q) / (wide * 2 + .04)) ** 2) * (1 - t) ** 1.2
    a = np.maximum.reduce([body * ragged, tongues * .85, glow]) * np.clip(t / .015, 0, 1) * np.clip((1 - np.abs(s)) / .1, 0, 1)
    im = np.full((N, N, 4), 255, np.uint8)
    im[..., 3] = (np.clip(a, 0, 1) * 255 + .5).astype(np.uint8)
    Image.fromarray(im).save(os.path.join(OUT, f"fx_muzzle_jet_{k + 1}.png"))
