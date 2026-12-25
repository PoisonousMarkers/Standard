#!/usr/bin/env python3
"""Paints the marks the machines put on the ground: assets/fx/fx_warn_ring.png and fx_warn_close.png.

White, with the shape in the alpha; the game gives the colour. The edge of what will be hit is the
outside of the bright line, at 0.96 of the half width: ThreatFx.cpp reckons with it."""
import os
import numpy as np
from PIL import Image

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../assets/fx")
N, EDGE = 1024, .96
y, x = np.mgrid[0:N, 0:N]
x, y = (x + .5) / N * 2 - 1, (y + .5) / N * 2 - 1
r, a = np.hypot(x, y), np.arctan2(y, x)
px = 2 / N


def line(at, wide):  # a band with edges two pixels soft
    return np.clip((wide / 2 - np.abs(r - at)) / (2 * px) + .5, 0, 1)


def glow(at, reach, inside=1.0):
    d = r - at
    return np.exp(-np.abs(d) / reach) * np.where(d < 0, inside, 1.0)


def save(name, alpha):
    im = np.full((N, N, 4), 255, np.uint8)
    im[..., 3] = (np.clip(alpha, 0, 1) * 255 + .5).astype(np.uint8)
    Image.fromarray(im).save(os.path.join(OUT, name))


# The edge: a solid line, light that falls inwards from it, and short ticks that say how far in you are.
wide = .030
ring = line(EDGE - wide / 2, wide)
ticks = (np.abs((a / (2 * np.pi) * 36 + .5) % 1 - .5) < .055) * np.clip((r - .865) / px, 0, 1) * np.clip((.915 - r) / px, 0, 1) * .75
fill = .16 * np.clip(r / EDGE, 0, 1) ** 5 * (r < EDGE)
soft = .42 * glow(EDGE - wide / 2, .035) * np.clip((1 - r) / .035, 0, 1)
save("fx_warn_ring.png", np.maximum.reduce([ring, ticks, soft + fill]))
# The one that closes in on the middle: four arcs, so that it is never taken for the edge.
gap = np.abs((a / (2 * np.pi) * 4) % 1 - .5) < .44
save("fx_warn_close.png", np.maximum(line(EDGE - .02, .040) * gap, .35 * glow(EDGE - .02, .03) * gap * np.clip((1 - r) / .03, 0, 1)))
