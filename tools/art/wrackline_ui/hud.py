"""What the display in a raid is made of: the plates, the beds and the key caps all its parts share.

    python3 hud.py --out ../../../games/wrackline/assets/ui/hud [--only a,b]

Drawn like the fittings of the menus, by the same lamp, but quieter: nothing here may be louder than a number that lies on it.
Everything is twice as large as the game draws it at 1080 lines.
"""
import argparse
from pathlib import Path
import numpy as np
from PIL import Image
from fittings import Part, cut_box, disc, inside, ramp, round_box, CERAMIC, GRAPHITE, BLACK

INKS = (15, 19, 21)


def grain(w, h, seed, most):  # cast metal, not noise: soft spots of two sizes
    r = np.random.default_rng(seed)
    out = np.zeros((h, w), np.float32)
    for cell, share in ((3, .6), (17, .4)):
        a = Image.fromarray((r.random((h // cell + 2, w // cell + 2)) * 255).astype(np.uint8)).resize((w, h), Image.BICUBIC)
        out += (np.asarray(a, np.float32) / 255 - .5) * share
    return out * most


def plate():                                       # border 30
    p = Part(128, 128)
    d = cut_box(p.x, p.y, 0, 0, 128, 128, 15)
    p.paint(inside(d), (52, 59, 62), .97)
    p.raise_(d, 1.6, 2.0)
    g = cut_box(p.x, p.y, 3.0, 3.0, 125, 125, 13.6)
    p.z -= 1.5 * ramp(g, 1.6)
    p.paint(inside(g), INKS, .945)
    p.shade *= 1 - .30 * np.clip(1 + g / 9, 0, 1) * (g < 0)
    line = abs(cut_box(p.x, p.y, 8, 8, 120, 120, 11.5)) - .55
    p.paint(inside(line) * .20, (195, 198, 193), .95)
    return p.lit(.7, .05)
def ceramic():                                     # border 30
    p = Part(128, 128)
    d = cut_box(p.x, p.y, 0, 0, 128, 128, 15)
    p.paint(inside(d), CERAMIC)
    p.raise_(d, 2.0, 2.8)
    p.shade *= 1 - .10 * np.clip(1 + d / 16, 0, 1) * (d < 0)
    return p.lit(.55, .04)
def key():                                         # border 24: a cap with a skirt, seen from above
    p = Part(96, 96)
    d = round_box(p.x, p.y, 0, 0, 96, 96, 15)
    p.paint(inside(d), (142, 139, 131))
    p.raise_(d, 2.0, 3.0)
    t = round_box(p.x, p.y, 6, 3.5, 90, 84, 12)
    p.paint(inside(t), (228, 224, 215))
    p.raise_(t, 1.6, 3.0)
    return p.lit(.6, .05)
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
