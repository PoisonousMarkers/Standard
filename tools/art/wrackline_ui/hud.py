"""What the display in a raid is made of: the plates, the beds and the key caps all its parts share.

    python3 hud.py --out ../../../games/wrackline/assets/ui/hud [--only a,b]

Drawn like the fittings of the menus, by the same lamp, but quieter: nothing here may be louder than a number that lies on it.
Everything is twice as large as the game draws it at 1080 lines.
"""
import argparse
from pathlib import Path
import numpy as np
from PIL import Image
from fittings import Part, S, cut_box, disc, hexagon, inside, ramp, round_box, CERAMIC, GRAPHITE, BLACK

INKS = (15, 19, 21)      # the face under figures
DEEP = (9, 11, 12)       # what lies in a gap


def grain(w, h, seed, most):  # cast metal, not noise: soft spots of two sizes
    r = np.random.default_rng(seed)
    out = np.zeros((h, w), np.float32)
    for cell, share in ((3, .6), (17, .4)):
        a = Image.fromarray((r.random((h // cell + 2, w // cell + 2)) * 255).astype(np.uint8)).resize((w, h), Image.BICUBIC)
        out += (np.asarray(a, np.float32) / 255 - .5) * share
    return out * most


# --- Armour, as on the guns: flat plates with straight chamfers, a dark gap from one to the next, black screws in wells ---
# All of these draw on a Part `p`; `d` is a distance to an edge (fittings.py: cut_box, round_box, ...), negative inside.
def panel(p, x0, y0, x1, y1, corners):             # a box with its own chamfer at each corner: upper left, upper right, lower right, lower left
    d = cut_box(p.x, p.y, x0, y0, x1, y1, 0)
    for c, x, y in zip(corners, (p.x - x0, x1 - p.x, x1 - p.x, p.x - x0), (p.y - y0, p.y - y0, y1 - p.y, y1 - p.y)):
        d = np.maximum(d, (c - x - y) * .7071)
    return d
def slab(p, d, colour, alpha=1.0, facet=3.2, high=2.4):  # a flat plate; its edge is one straight facet, and a thin dark line holds it apart
    p.paint(inside(d), DEEP, alpha)
    e = d + 1.1
    p.paint(inside(e), colour, alpha)
    p.z += high * ramp(e, facet)
def gap(p, d, wide=1.5):                           # between two plates: black, and the edges to both sides catch the light
    e = abs(d) - wide / 2
    p.z -= 1.5 * np.clip(1 - np.maximum(e, 0) / 1.3, 0, 1)
    p.paint(inside(e) * (p.a > .5), DEEP, 1.0)
def recess(p, d, colour=(33, 38, 41), deep=2.4):   # a pocket with a flat floor; its upper wall throws a shadow on it
    p.z -= deep * ramp(d - 1.2, 2.2)               # the wall begins just outside, so its lower edge shines
    p.paint(inside(d), colour)
    up = np.roll(d, round(3.4 * S), axis=0)
    p.shade *= 1 - .5 * (d < 0) * np.clip((up + 1.5) / 3, 0, 1)
def slot(p, x0, y0, x1, y1, c=2.5, colour=(17, 20, 22)): recess(p, cut_box(p.x, p.y, x0, y0, x1, y1, c), colour)
def vents(p, x0, y0, x1, y1, n, wide=4.0, lean=0.0):  # a row of n upright slots; lean: how far the top is to the right of the foot
    pitch = (x1 - x0 - wide - abs(lean)) / max(n - 1, 1)
    x = p.x - lean * ((y1 - p.y) / (y1 - y0)) - min(lean, 0) * -1
    d = np.minimum.reduce([round_box(x, p.y, x0 + i * pitch, y0, x0 + i * pitch + wide, y1, wide * .3) for i in range(n)])
    recess(p, d, (17, 20, 22), 1.8)
def fastener(p, cx, cy, r=5.0):                    # a black screw with a hexagon in it, sunk in its well
    well = disc(p.x, p.y, cx, cy, r)
    p.z -= 1.6 * ramp(well, 1.0)
    p.paint(inside(well), (11, 13, 14))
    head = disc(p.x, p.y, cx, cy + .25, r * .76)
    p.paint(inside(head), (50, 55, 58))
    p.z += 1.8 * ramp(head, r * .34)
    hole = hexagon(p.x, p.y, cx, cy + .25, r * .34, .2)
    p.paint(inside(hole), (9, 11, 12))
    p.z -= 1.2 * ramp(hole, .8)


def plate():                                       # border 30: a graphite frame, a gap, the dark face
    p = Part(128, 128)
    box = lambda i: cut_box(p.x, p.y, i, i, 128 - i, 128 - i, 15 - i * .586)
    p.paint(inside(box(0)), (13, 16, 18), .97)
    p.paint(inside(box(1.2)), (66, 73, 77), .97)
    p.z += 2.2 * ramp(box(1.2), 2.4)
    p.paint(inside(box(4.4)), (6, 8, 9), .97)
    p.paint(inside(box(6.2)), INKS, .945)
    return p.lit(.8, .04)
def ceramic():                                     # border 30: a shell plate of the guns
    p = Part(128, 128)
    slab(p, cut_box(p.x, p.y, 0, 0, 128, 128, 15), CERAMIC, facet=3.4, high=2.1)
    return p.lit(.62, .03)
def key():                                         # border 24: a cap with a skirt, seen from above
    p = Part(96, 96)
    d = cut_box(p.x, p.y, 0, 0, 96, 96, 13)
    p.paint(inside(d), (20, 23, 25))
    d = cut_box(p.x, p.y, 1.2, 1.2, 94.8, 94.8, 12.3)
    p.paint(inside(d), (140, 137, 130))
    p.raise_(d, 2.4, 2.6)
    t = cut_box(p.x, p.y, 7, 4, 89, 83, 9)
    p.paint(inside(t), (230, 226, 217))
    p.raise_(t, 1.8, 2.4)
    return p.lit(.65, .04)
def bed():                                         # stretched: full in the middle half, gone at the ends
    x = (np.arange(256) + .5) / 256
    a = np.clip(np.minimum(x, 1 - x) / .22, 0, 1)
    a = a * a * (3 - 2 * a)
    y = (np.arange(32) + .5) / 32
    b = np.clip(np.minimum(y, 1 - y) / .16, 0, 1) ** .7
    im = np.zeros((32, 256, 4), np.uint8)
    im[..., :3] = INKS
    im[..., 3] = (a[None] * b[:, None] * 232).round()
    return Image.fromarray(im, "RGBA")
def wedge():                                       # white, for a tint: an arrow head that points up, its back drawn in
    s = 4
    n = 64
    y, x = np.mgrid[0:n * s, 0:n * s].astype(np.float32)
    x, y = (x + .5) / s - n / 2, (y + .5) / s
    e = abs(x) * 2 / n                             # 0 on its middle line, 1 at the sides
    top, back = e * (n - 2) + 1, n - 2 - (1 - e) * n * .24
    a = np.clip(np.minimum(y - top, (back - y)) * .75 + .5, 0, 1)
    a = a.reshape(n, s, n, s).mean(axis=(1, 3))
    return Image.fromarray(np.dstack([np.full((n, n, 3), 255, np.uint8), (a * 255).round().astype(np.uint8)]), "RGBA")


SHARED = dict(plate=plate, ceramic=ceramic, key=key, bed=bed, wedge=wedge)


def make(parts, about):
    a = argparse.ArgumentParser(description=about)
    a.add_argument("--out", type=Path, required=True)
    a.add_argument("--only", default="")
    o = a.parse_args()
    o.out.mkdir(parents=True, exist_ok=True)
    for name, f in parts.items():
        if o.only and name not in o.only.split(","): continue
        f().save(o.out / f"{name}.png")
        print(name)


if __name__ == "__main__":
    make(SHARED, __doc__)
