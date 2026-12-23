"""The Long Flats between the sites: the ground of the whole map, what stands on it, the Barrage and the skip pylons.

`python build.py flats` writes the site's file and model like any other site, and also the land itself:
assets/sites/flats.height and flats.layers.png (formats in ENVIRONMENTS.md). `python flats.py` writes only the land.

Plan coordinates (0..900, the bank at z = 0) are used for everything that comes from the plan; `W` turns them into the
file's own, whose zero is the middle of the map. Heights are absolute: the tide's zero is Pumphouse Nine's ground.
"""
import math, sys
from functools import lru_cache
from pathlib import Path
import numpy as np
from scipy.ndimage import gaussian_filter, map_coordinates

GAME = Path(__file__).resolve().parents[2]
SIZE, N = 900.0, 1025
STEP = SIZE / (N - 1)

# --- The plan ---------------------------------------------------------------------------------------------------------
SITES = dict(causeway=(450, 75, 5), marigold=(690, 215, 3), pumphouse=(215, 290, 0), ponds=(520, 385, -2), cable_halls=(280, 520, -4), keelyard=(660, 590, -6), outfall=(430, 775, -8))
BOUNDS = dict(causeway=(-60, 60, -30, 30), marigold=(-45, 45, -40, 40), pumphouse=(-45, 45, -40, 40), ponds=(-70, 70, -50, 50), cable_halls=(-60, 60, -48, 48), keelyard=(-70, 106, -50, 50), outfall=(-80, 80, -45, 45))
SKIPS = [(350, 200), (600, 310), (420, 610)]
BELLS = [(590, 650), (200, 560), (140, 330)]
CREEKS = [[(330, 262), (395, 330), (430, 420), (408, 520), (470, 610), (520, 690), (470, 745)],
          [(130, 385), (165, 480), (185, 590), (290, 640), (390, 690), (470, 745)],
          [(800, 320), (835, 450), (800, 560), (790, 670), (640, 700), (520, 690)]]
ROADS = [[(450, 75), (400, 150), (290, 235), (235, 262)], [(235, 312), (270, 400), (345, 468), (352, 560), (400, 690), (430, 735)],
         [(450, 75), (520, 200), (545, 330)], [(560, 430), (600, 500), (600, 530)], [(480, 92), (620, 165), (668, 190)]]
SHIPS = [(120, 170, 20, 70, 11), (760, 400, -35, 90, 16), (330, 740, 60, 60, 13), (560, 545, 15, 45, 9), (120, 680, -20, 75, 14)]     # x, z, turn (clockwise), length, beam


def W(x, z): return x - SIZE / 2, z - SIZE / 2
def smooth(x): x = np.clip(x, 0, 1); return x * x * (3 - 2 * x)


# --- The land ---------------------------------------------------------------------------------------------------------
def dseg(X, Z, pts):
    """Metres to a line through points."""
    D = np.full(X.shape, 1e9)
    for (ax, az), (bx, bz) in zip(pts, pts[1:]):
        t = np.clip(((X - ax) * (bx - ax) + (Z - az) * (bz - az)) / ((bx - ax) ** 2 + (bz - az) ** 2), 0, 1)
        D = np.minimum(D, np.hypot(X - ax - t * (bx - ax), Z - az - t * (bz - az)))
    return D


def noise(seed, metres):
    """Smooth noise, about -1..1, with lumps of this size."""
    s = metres / STEP / 2.6
    k = max(1, int(s / 3)); n = N // k + 8                       # big lumps on a coarse grid: quicker and the same
    a = gaussian_filter(np.random.default_rng(seed).normal(size=(n, n)), s / k, mode="wrap"); a /= a.std() * 2
    g = np.arange(N) / k + 3
    return a if k == 1 and n == N else map_coordinates(a, np.meshgrid(g, g, indexing="ij"), order=3 if k > 1 else 1)


def outside(X, Z, key, grow=0.0):
    """Metres outside a site's bounds, negative inside."""
    x, z, _ = SITES[key]; a, b, c, d = BOUNDS[key]
    dx, dz = np.maximum(x + a - X, X - x - b) - grow, np.maximum(z + c - Z, Z - z - d) - grow
    return np.where((dx > 0) & (dz > 0), np.hypot(np.maximum(dx, 0), np.maximum(dz, 0)), np.maximum(dx, dz))


@lru_cache(None)
def land():
    """Everything about the ground on the 1025 x 1025 grid, [z, x]: height and the amounts of sand, silt, deep and road."""
    g = np.linspace(0, SIZE, N); X, Z = np.meshgrid(g, g)
    warp = noise(11, 60) * 9 + noise(12, 22) * 2.5, noise(13, 60) * 9 + noise(14, 22) * 2.5
    h = np.interp(Z + 14 * np.sin(X / 95) + 9 * np.sin(X / 41 + 1), [0, 30, 75, 150, 215, 310, 385, 464, 520, 590, 656, 775, 880], [9, 7.6, 5, 3, 1.9, 0, -1.8, -3.4, -4.3, -5.6, -6.8, -7.8, -8.4])
    h = h + .22 * np.sin(X / 23 + Z / 61) * np.sin(Z / 19 - X / 77) + .16 * noise(1, 34) + .05 * noise(2, 9)
    away = np.min([outside(X, Z, k, 4) for k in SITES], 0)          # from the level ground of the nearest site
    road = np.min([dseg(X + noise(15, 40) * 1.5, Z + noise(16, 40) * 1.5, p) for p in ROADS], 0)
    onroad = smooth((8 - road) / 5)
    quiet = smooth(away / 14) * (1 - onroad)                        # where the ground may be rough

    # creeks: the plan's three, wandering, and the small gullies that feed them
    creek = np.full(X.shape, 1e9); wide = 1 + .25 * noise(17, 70)
    for p in CREEKS: creek = np.minimum(creek, dseg(X + warp[0], Z + warp[1], p))
    c = smooth(1.35 - creek / wide / 8) * smooth((away + 2) / 12)
    c *= 1 - .55 * onroad
    near = smooth(1.5 - creek / 60)
    vein = np.abs(noise(18, 42) + .35 * noise(19, 15)); g1 = smooth(1 - vein / .10) * near * quiet * smooth(creek / 14)
    vein2 = np.abs(noise(20, 26)); g2 = smooth(1 - vein2 / .10) * smooth(1.2 - creek / 26) * quiet

    # sand ribs: long crests across the way the water runs, only where the ground is high and free
    sandy = smooth(.5 + .9 * noise(21, 70) + smooth(creek / 50) * .5 - .15)
    phase = (Z + 7 * noise(22, 34) + 2 * noise(23, 13)) * math.tau / 5.2
    ribs = (np.sin(phase) + .3 * np.sin(2 * phase + 1)) * .075 * (.4 + .6 * smooth(noise(24, 40) + .6)) * sandy * quiet * (1 - c)
    bars = .28 * smooth(noise(25, 28) * 1.6 - .25) * sandy * quiet * (1 - c)      # low sandbanks

    h = h + ribs + bars + .6 * onroad * smooth((away + 6) / 10)
    h = np.maximum(h - 1.7 * c - .38 * g1 - .28 * g2, -9 + .1 * (c < .1) + .04 * noise(26, 12))

    # the sea digs round what stands in its way, and leaves the sand behind it
    scour = np.zeros_like(h)
    for x, z, a, L, b in SHIPS:
        ca, sa = math.cos(math.radians(a)), math.sin(math.radians(a)); u, v = (X - x) * ca + (Z - z) * sa, -(X - x) * sa + (Z - z) * ca
        d = np.hypot(np.maximum(np.abs(u) - b * .42, 0), np.maximum(np.abs(v) - L * .42, 0)); inside = d <= 0
        scour = np.maximum(scour, np.where(inside, .1, np.exp(-((d - 2.5) / 2.6) ** 2)) * smooth(away / 10) * (1 - onroad))
        lee = np.exp(-((u - b * 1.15) / (b * .55)) ** 2 - (v / (L * .36)) ** 2); h += .7 * lee * smooth(away / 10) * (1 - onroad) * (1 - c)
    h -= .5 * scour * (1 - .7 * c)

    for i, (x, z) in enumerate(SKIPS):                              # level ground to board from
        d = np.maximum(np.abs(X - x), np.abs(Z - z)); y = float(h[(np.abs(X - x) < 4) & (np.abs(Z - z) < 4)].mean()); w = smooth(1 - (d - 5.5) / 9); h = h * (1 - w) + y * w
    for key, (x, z, y) in SITES.items():
        w = smooth(1 - outside(X, Z, key, 4) / 28); ok = 1 - smooth(c * 1.2) * (outside(X, Z, key, 4) > 0) * .85
        h = h * (1 - w * ok) + y * w * ok
    for key, (x, z, y) in SITES.items(): h[outside(X, Z, key, 4) <= 0] = y
    # the far mud: the outer strip of the map sinks away from the training walls' feet
    slope = np.hypot(*np.gradient(h, STEP))

    deep = smooth((c - .45) / .3); silt = np.clip(smooth((c - .05) / .3) + .8 * g1 + .6 * g2 + .7 * scour + smooth(1 - sandy * 1.6), 0, 1)
    silt = np.maximum(silt, .85 * smooth(1 - away / 12))
    r = smooth((5.2 - road + .8 * noise(27, 5)) / 2) * smooth((away + 1) / 5) * (1 - .8 * deep)
    layers = np.zeros((N, N, 4)); left = np.ones_like(h)
    for i, a in ((3, r), (2, deep), (1, silt)): layers[..., i] = left * a; left = left * (1 - a)
    layers[..., 0] = left
    return dict(h=h, layers=layers, creek=creek, c=c, road=road, away=away, slope=slope, sandy=sandy)


def height(x, z):
    """The ground at places in the file's own coordinates, as the game draws it."""
    h = land()["h"]; f = np.clip((np.asarray(x, float) + SIZE / 2) / STEP, 0, N - 1.001), np.clip((np.asarray(z, float) + SIZE / 2) / STEP, 0, N - 1.001)
    i, j = f[0].astype(int), f[1].astype(int); u, v = f[0] - i, f[1] - j
    return (h[j, i] * (1 - u) + h[j, i + 1] * u) * (1 - v) + (h[j + 1, i] * (1 - u) + h[j + 1, i + 1] * u) * v


def write_land():
    from PIL import Image
    L = land(); out = GAME / "assets/sites"
    np.clip(np.round((L["h"] + 16) / 32 * 65535), 0, 65535).astype("<u2").tofile(out / "flats.height")
    a = np.round(L["layers"] * 255).astype(np.uint8); Image.fromarray(a, "RGBA").save(out / "flats.layers.png", optimize=True)
    return L


if __name__ == "__main__":
    L = write_land(); print("height", L["h"].min().round(2), L["h"].max().round(2), "steepest", L["slope"].max().round(2), "over .4:", f"{(L['slope'] > .4).mean():.2%}")
