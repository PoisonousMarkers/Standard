#!/usr/bin/env python3
"""Paints the mouth of the Gantry's beam: assets/fx/fx_beam_mouth.png (what it is made of) and
fx_beam_mouth_glow.png (where light comes out of it). Rings of a lens, twelve shutter blades, a hot middle."""
import os
import numpy as np
from PIL import Image, ImageFilter

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../assets/fx")
N = 1024
y, x = np.mgrid[0:N * 2, 0:N * 2]
x, y = (x + .5) / N - 1, (y + .5) / N - 1
r, a = np.hypot(x, y), np.arctan2(y, x)
band = lambda lo, hi: (r >= lo) & (r < hi)  # noqa: E731
rng = np.random.default_rng(4)

grey = np.full(r.shape, .07)
grey[band(.93, 1.01)] = .20                                      # the outer rim, with its bolts
for k in range(24):
    b = k / 24 * 2 * np.pi
    d = np.hypot(x - .965 * np.cos(b), y - .965 * np.sin(b))
    grey[d < .019] = .38
    grey[(d >= .019) & (d < .025)] = .06
blade = (a / (2 * np.pi) * 12 + 1.15 * r) % 1                    # blades lie over each other in a swirl
on = band(.34, .90)
grey[on] = (.13 + .10 * blade)[on]
slit = np.minimum(blade, 1 - blade) * (2 * np.pi * r / 12)        # metres from the edge of the nearest blade
grey[on & (slit < .008)] = .02
grey[band(.90, .93)] = .03
grey[band(.30, .34)] = .34                                       # a bright ring round the middle
grey[band(.0, .30)] = .05
for ring in (.10, .18, .25):
    grey[band(ring, ring + .008)] = .12
noise = np.asarray(Image.fromarray((rng.random((128, 128)) * 255).astype(np.uint8)).resize((2 * N, 2 * N), Image.BICUBIC), np.float32) / 255
grey = grey * (.80 + .40 * noise)
rgb = np.stack([grey * 1.02, grey, grey * .98], -1)
Image.fromarray((np.clip(rgb, 0, 1) * 255).astype(np.uint8)).resize((N, N), Image.LANCZOS).save(os.path.join(OUT, "fx_beam_mouth.png"))

glow = np.where(r < .30, .35 + .65 * np.exp(-(r / .16) ** 2), 0)
glow = np.maximum(glow, on * np.clip(1 - slit / .011, 0, 1) * np.clip((.92 - r) / .5, .15, 1))
glow = np.maximum(glow, band(.90, .93) * .45)
im = Image.fromarray((np.clip(glow, 0, 1) * 255).astype(np.uint8)).resize((N, N), Image.LANCZOS)
soft = np.asarray(im.filter(ImageFilter.GaussianBlur(14)), np.float32)
g = np.clip(np.maximum(np.asarray(im, np.float32), soft * .55), 0, 255).astype(np.uint8)
Image.fromarray(np.stack([g] * 3, -1)).save(os.path.join(OUT, "fx_beam_mouth_glow.png"))
