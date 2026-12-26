"""Uplands. Run build.py uplands to rebuild the field, trees, surface maps and perimeter.

World metres, X east, Z south. The same pads, tracks and woodland margins drive the
heightfield, paint and plant placement. The service gates face into the enclosure.
"""
from functools import lru_cache
import math
from pathlib import Path

import numpy as np
from PIL import Image
from scipy.ndimage import map_coordinates
from scipy.interpolate import CubicSpline

from place import Site
import uplands_landscape as landscape
import uplands_exits
import uplands_wood as wood

ASSETS = Path(__file__).resolve().parents[2] / "assets"
N, HALF = 1025, 450.
STEP = 2 * HALF / (N - 1)
GATES = [("West Service", -200, -95, -90), ("East Service", 200, -95, 90),
         ("South Trail", 0, 215, 0)]
PADS = [(-105, -60, 53, 45), (105, -60, 44, 40), (-130, 95, 26, 24),
        (130, 95, 26, 24), (0, -155, 26, 24), (0, 175, 10, 10),
        (-200, 56, 10, 10), (80, -202, 12, 12),
        *((x, z, 10, 10) for _, x, z, _ in GATES)]
ROADS = [
    [(-212, -95), (-181, -95), (-137, -71), (-95, -59), (-48, -61),
     (1, -75), (62, -60), (117, -64), (180, -95), (212, -95)],
    [(0, 230), (0, 175), (-12, 143), (-69, 121), (-126, 95), (-112, 25), (-104, -56)],
    [(0, 175), (35, 146), (103, 115), (130, 95), (118, 54), (89, 11), (104, -61)],
    [(-102, -59), (-75, -118), (0, -155), (60, -122), (106, -62)]]
TRAILS = [
    [(-165, 68), (-183, 57), (-200, 56)], [(79, -180), (80, -192), (80, -202)],
    [(0, 175), (3, 130), (24, 97), (9, 43), (-11, 15), (8, -30), (1, -75), (-11, -116), (0, -155)],
    [(-135, 92), (-72, 73), (-31, 45), (9, 43), (53, 70), (99, 68), (130, 95)],
    [(-128, 93), (-165, 68), (-152, 16), (-177, -27), (-181, -95)],
    [(133, 96), (175, 54), (161, 15), (179, -34), (180, -95)],
    [(-181, -95), (-159, -152), (-85, -175), (0, -155), (79, -180), (143, -160), (180, -95)],
    [(-97, -47), (-40, -1), (9, 43), (65, -2), (106, -60)]]


def smooth(t):
    a = np.clip(t, 0, 1)
    return a * a * (3 - 2 * a)


def noise(seed, scale):
    # Cubic interpolation on a coarse lattice keeps the generator inexpensive.
    n = int(np.ceil(2 * HALF / scale)) + 5
    p = np.arange(N) * STEP / scale + 2
    a = np.random.default_rng(seed).uniform(-1, 1, (n, n)).astype("f4")
    return map_coordinates(a, np.meshgrid(p, p, indexing="ij"), order=3)


def distance(paths, X, Z):
    # Evaluate only the strip that can affect the road and verge.
    d = np.full(X.shape, 28., dtype="f4")
    for path in paths:
        t = np.r_[0., np.cumsum(np.hypot(*np.diff(path, axis=0).T))]
        points = CubicSpline(t, path, bc_type="natural")(np.linspace(0, t[-1], int(t[-1] / 3) + 2))
        for (a, b), (c, e) in zip(points, points[1:]):
            i, j = int((a + HALF) / STEP), int((b + HALF) / STEP)
            r = np.s_[j - 40:j + 41, i - 40:i + 41]
            u, v, dx, dz = X[r] - a, Z[r] - b, c - a, e - b
            f = np.clip((u * dx + v * dz) / (dx * dx + dz * dz), 0, 1)
            d[r] = np.minimum(d[r], np.hypot(u - f * dx, v - f * dz))
    return d


@lru_cache(None)
def land():
    g = np.linspace(-HALF, HALF, N, dtype="f4")
    X, Z = np.meshgrid(g, g)
    road, trail = distance(ROADS, X, Z), distance(TRAILS, X, Z)
    away = np.full_like(X, 900.)
    for x, z, w, d in PADS:
        away = np.minimum(away, np.hypot(np.maximum(abs(X - x) - w, 0), np.maximum(abs(Z - z) - d, 0)))

    wind, gullies, clumps = noise(18, 44), noise(19, 19), noise(20, 6)
    edge = np.maximum(abs(X) - 200, abs(Z) - 215)
    # The main track crosses a saddle. A series of oblique spurs hides the next
    # stretch of each approach, leaving alternate views from the higher shoulder.
    from uplands_relief import relief
    hills, drainage, glade = relief(X, Z, wind, gullies)
    rough = smooth((np.minimum(road - 2, trail) + .5) / 6)
    soil = .92 * wind + .48 * gullies + rough * (.16 * clumps + .035 * noise(21, 2.5))
    horizon = smooth((edge - 5) / 58) * (7 + 3.2 * noise(27, 53))
    h = 4 + (hills - drainage + soil + horizon) * smooth((away - 1) / 23)
    # Cut the road through short rises and fill hollows. Footpaths keep more
    # of the grade. Taper the earthwork to zero at each level foundation.
    from scipy.ndimage import gaussian_filter
    earthwork = smooth((away - 1) / 12)
    cart = 1 - smooth((road - 3) / 9)
    foot = 1 - smooth((trail - 1.2) / 5)
    h += earthwork * (cart * (gaussian_filter(h, 6 / STEP) - h)
                      + (1 - cart) * foot * (gaussian_filter(h, 2.7 / STEP) - h))
    h = np.clip(h, .35, 15.9)
    # Stand edges follow moisture and aspect rather than a circle around the summit.
    wood = smooth(.69 + .51 * wind - .37 * gullies + .21 * clumps + .11 * drainage)
    wood *= smooth((glade - .46 + .19 * gullies) / .61)
    wood *= smooth((away - 1) / 9) * smooth((road - 3) / 3) * smooth((trail - 1) / 2.5)
    slope = np.hypot(*np.gradient(h, STEP))
    stone = smooth((slope + .065 * clumps - .23) / .21)
    stone = np.maximum(stone, .65 * smooth((drainage + .29 * clumps - 1.65) / 1.4))
    verge = noise(128, 2.8)
    tread = 1.47 + .38 * clumps + .22 * verge
    dirt = smooth((tread - trail) / 1.21) * np.clip(.83 + .13 * gullies + .08 * verge, 0, 1)
    track = smooth((3.54 + .38 * clumps + .18 * verge - road) / 1.48)
    track *= .86 + .14 * smooth((road - .45) / .7)
    # Bare loading aprons beside the buildings give way to rough verges.
    yard = (1 - smooth(away / 6)) * smooth(.6 + .63 * clumps + .32 * gullies + .33 * noise(84, 2))
    stone = np.maximum(stone, .79 * yard)
    litter = np.maximum(dirt, np.maximum((.55 + .19 * clumps) * wood, .48 * yard))
    layers = np.stack([(1 - litter) * (1 - stone), litter * (1 - stone), stone, track], axis=-1)
    layers[..., :3] *= (1 - track[..., None])
    return dict(h=h, layers=layers, road=road, trail=trail, away=away, wood=wood, slope=slope)


def height(x, z):
    i, j = np.broadcast_arrays((np.asarray(x) + HALF) / STEP, (np.asarray(z) + HALF) / STEP)
    q = map_coordinates(land()["h"], [j.ravel(), i.ravel()], order=1, mode="nearest")
    return q.reshape(i.shape) if i.ndim else float(q[0])


def understory(l):
    """Grass on the hill, low sprawling leaves in the shade, broken drifts along the woodland edge."""
    import growth
    rng = np.random.default_rng(24071)
    plants = {k: np.empty((0, 6)) for k in growth.KINDS}
    # Nearby clumps share vigour and colour. Leave bare seams between the drifts.
    patch = smooth(.43 + .79 * noise(93, 5) + .44 * noise(94, 1.8))
    flush = smooth(.48 + noise(95, 11))
    for kind, spacing in (("marram", .94), ("cordgrass", .97), ("purslane", .99),
                          ("lavender", 1.83), ("cobbles", 1.65)):
        cells = np.mgrid[-198:199:spacing, -213:214:spacing].reshape(2, -1)
        x, z = cells + rng.uniform(-.45, .45, cells.shape) * spacing
        i, j = np.rint((np.array([x, z]) + HALF) / STEP).astype(int)
        ground, litter, stone, _ = l["layers"][j, i].T
        shade, tuft, green = l["wood"][j, i], patch[j, i], flush[j, i]
        edge = 4 * shade * (1 - shade)
        rate = {
            "marram": ground * (.19 + .81 * tuft) * (1 - .65 * edge),
            "cordgrass": (.71 * edge + .24 * shade) * (.12 + .88 * green) * (1 - stone),
            "purslane": litter * (.14 + .86 * tuft) + .36 * edge * (1 - green),
            "lavender": .4 * ground * green * (1 - tuft),
            "cobbles": (.08 + .84 * stone) * (1 - .8 * tuft),
        }[kind]
        keep = ((l["road"][j, i] > 3.3) & (l["trail"][j, i] > .78 + .4 * tuft) &
                (l["away"][j, i] > .5) & (rng.random(x.size) < rate))
        keep[keep] = landscape.margin(x[keep], z[keep]) > .12
        n = keep.sum()
        size = (.66 + .49 * rate[keep]) * rng.uniform(.79, 1.18, n)
        tone = np.clip(.39 + .29 * green[keep] - .18 * shade[keep] + rng.normal(0, .12, n), 0, 1)
        plants[kind] = np.column_stack((x[keep] + HALF, z[keep] + HALF, rng.uniform(0, math.tau, n),
                                        size, tone, rng.integers(3, size=n)))
    growth.write(plants, "uplands")


def write_land(s):
    l = land()
    understory(l)
    out = ASSETS / "sites"
    np.rint((l["h"] + 16) * (65535 / 32)).astype("<u2").tofile(out / "uplands.height")
    # Needle litter follows the actual stems. Leave the road surface intact.
    from scipy.ndimage import distance_transform_edt
    bare = np.ones((N, N), dtype=bool)
    for prop in s.props:
        if "uplands_fir_" in prop["model"]:
            x, _, z = prop["at"]
            bare[round((z + HALF) / STEP), round((x + HALF) / STEP)] = False
    roots = distance_transform_edt(bare) * STEP
    layers = l["layers"].copy()
    duff = layers[..., 0] * .91 * (1 - smooth((roots - .9) / 2.25))
    layers[..., 0] -= duff
    layers[..., 1] += duff
    if not np.isfinite(layers).all() or layers.min() < 0 or layers.max() > 1:
        raise ValueError("Invalid Uplands terrain weights")
    paint = np.rint(layers * 255).astype("u1")
    Image.fromarray(paint).save(out / "uplands.layers.png")
    hard = Image.fromarray(paint[..., 3]).resize((3600, 3600), Image.Resampling.BILINEAR)
    hard.point(lambda c: 255 if c > 127 else 0).save(out / "uplands.hard.png")


def perimeter(s):
    # Long precast panels step with the contours. Leave the arches to RaidProps.
    s.panels = []
    for x, z, yaw, low, high in [(-200, 0, -90, -215, -97.7), (-200, 0, -90, -92.3, 53), (-200, 0, -90, 59, 215),
                                (200, 0, 90, -215, 92.3), (200, 0, 90, 97.7, 215),
                                (0, 215, 0, -200, -2.7), (0, 215, 0, 2.7, 200),
                                (0, -215, 180, -200, 200)]:
        edges = np.linspace(low, high, math.ceil((high - low) / 9) + 1)
        for a, b in zip(edges, edges[1:]):
            u, v = round(math.cos(math.radians(yaw))), -round(math.sin(math.radians(yaw)))
            t = np.linspace(a, b, 13)
            h = height(x + t * u, z + t * v)
            px, pz = x + .5 * (a + b) * u, z + .5 * (a + b) * v
            base, top = float(h.min()) - .65, math.ceil(h.max() * 2) / 2 + 6.5
            s.turn("fence", "concrete", px, pz, b - a, .68, top - base, yaw, base, draw=False)
            s.panels.append((px, base, pz, yaw, (b - a) / 2, top - base))

    for name, x, z, yaw in GATES:
        dx, dz = -round(math.sin(math.radians(yaw))), -round(math.cos(math.radians(yaw)))
        s.exit("Gate", name, x, z, y=4, yaw=yaw, board=(x + 1.8 * dx, 4, z + 1.8 * dz))
        s.turn("shutter", "thin", x - .4 * dx, z - .4 * dz, 4.04, .17, 4.2, yaw, 4, draw=False)
        s.turn("header", "concrete", x, z, 5.4, 1.6, 2.4, yaw, 9, draw=False)
        for sign in (-1, 1):
            s.turn("tower", "concrete", x - dz * 3.8 * sign, z + dx * 3.8 * sign,
                   2.2, 3.8, 11.5, yaw, 3.6, draw=False)


def layout():
    s = Site("uplands", "Uplands", 0, -450, 450, -450, 450, own_ground=False)
    s.holds_places, s.chunk = True, 36.
    s.start = dict(at=(0, 4, 175), yaw=0)
    perimeter(s)
    uplands_exits.layout(s)
    landscape.populate(s, height)
    wood.populate(s, land(), height, STEP)
    write_land(s)
    s.shot("trailhead", (0, 5.7, 175), (4, 10, 80))
    s.shot("crown", (9, height(9, 43) + 1.7, 43), (-105, 8, -60))
    s.shot("east wood", (161, height(161, 15) + 1.7, 15), (175, 7, 54))
    s.shot("south gate", (0, 5.7, 201), (0, 9, 215))
    return s


def extras(s, m):
    for x, y, z, yaw, r, h in s.panels:
        m.push(x, y, z, yaw)
        m.box((-r, 0, -.34), (r, h, .34), .035, "cast")
        m.box((-r - .19, 0, -.52), (-r + .19, h + .32, .5), .04, "cast")
        m.box((-r, h - .18, -.44), (r, h + .1, .44), 0, "steel")
        for level in (.58, .91):
            m.tube([(-r, h + level, 0), (0, h + level - .18, 0), (r, h + level, 0)], .021, 4, "steel")
        m.tube([(-r, h, 0), (-r, h + 1, 0)], .058, 5, "steel")
        m.pop()
    for number, (_, x, z, yaw) in enumerate(GATES, 1):
        m.push(x, 4, z, yaw)
        m.box((-2.7, 5, -.8), (2.7, 7.4, .8), .09, "cast", skip="")
        m.box((-2.8, 5.1, -1.4), (2.8, 5.31, 1), .03, "steel", skip="")
        for i in range(number):
            a = (i - .5 * (number - 1)) * .47
            m.box((a - .12, 5.72, -.88), (a + .12, 6.88, -.81), .02, "blue", skip="")
        for sign in (-1, 1):
            m.push(3.8 * sign, 0, 0)
            m.box((-1.1, -.4, -1.9), (1.1, 11.1, 1.9), .1, "cast")
            m.box((-1.24, 11, -2.11), (1.24, 11.4, 2.11), .05, "steel", skip="")
            m.box((-.9, 7.6, -2), (.9, 9.4, -1.86), .04, "seal")
            for j in range(8):
                m.box((-.93, 7.59 + j * .23, -2.16), (.93, 7.68 + j * .23, -1.97), .02, "steel", skip="")
            for u in (-.78, .78):
                m.tube([(u, -.15, -1.96), (u, 6, -1.96), (u, 6.45, -1.7)], .085, 7, "steel")
            m.lathe((0, 11.36, 0), "y", [(0, .16), (4.5, .08), (7, .03)], 8, "steel")
            for j in range(3):
                m.tube([(-1, 15 + j * .6, 0), (1, 15 + j * .6, 0)], .047, 5, "steel")
            m.pop()
        m.pop()
    uplands_exits.draw(s, m)
    landscape.draw(s, m)
    wood.models(ASSETS / "models/env")
