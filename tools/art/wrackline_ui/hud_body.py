"""The air gauge in the lower left of the display, and the plates of the vest beside it.

    python3 hud_body.py --out ../../../games/wrackline/assets/ui/hud [--only body_gauge]

A pressure gauge as divers read it: a ceramic bezel, a graphite dial under glass, 270 degrees of scale, and the maker's
print in the sector the scale never uses. What moves (the scale's marks, the arc, the number) is drawn by HudBody.cpp.
Twice as large as the game draws it at 1080 lines, so that its smallest lines are averaged and not skipped.
"""
import math
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from fittings import S, Part, cut_box, disc, inside, ramp, CERAMIC
from hud import grain, make

FONT = Path(__file__).resolve().parents[3] / "games/wrackline/assets/fonts/RoutedGothic.ttf"
K = 2                     # pixels for a unit
R = 76                    # the gauge's radius, units: as kRadius in HudBody.cpp
CLAY = (208, 203, 192)


def on_rim(p, text, radius, middle, points, spread=1.0):  # letters that stand on a circle, read from inside; degrees from the top
    n = p.x.shape[0]
    im = Image.new("L", (n, n), 0)
    f = ImageFont.truetype(str(FONT), round(points * K * S))
    c = n / 2
    step = [f.getlength(ch) * spread / (radius * K * S) for ch in text]
    a = math.radians(middle) + sum(step) / 2       # along the lower edge they run against the clock
    for ch, w in zip(text, step):
        b = a - w / 2
        t = Image.new("L", (round(points * K * S * 2),) * 2, 0)
        ImageDraw.Draw(t).text((t.width / 2, t.height / 2), ch, font=f, fill=255, anchor="mm")
        t = t.rotate(-math.degrees(b) + 180, Image.BICUBIC)
        x, y = c + math.sin(b) * radius * K * S, c - math.cos(b) * radius * K * S
        im.paste(255, (round(x - t.width / 2), round(y - t.height / 2)), t)
        a -= w
    return np.asarray(im, np.float32) / 255


def body_gauge():
    n = 2 * R * K
    p = Part(n, n)
    x, y = p.x - n / 2, p.y - n / 2
    r = np.hypot(x, y)
    a = np.arctan2(x, -y)
    out = r - (R * K - .6)
    # The bezel: a turned ring of ceramic, higher in its middle, with a step inside.
    p.paint(inside(out), CLAY)
    t = np.clip((r - 64.5 * K) / (11.0 * K), 0, 1)
    p.z += 9.0 * np.sqrt(np.clip(1 - (2 * t - 1) ** 2, 0, 1)) * (r > 64.5 * K)
    for i in range(24):                            # a grip for a gloved hand: shallow notches all round
        b = i / 24 * 2 * math.pi + math.pi / 24
        if i % 6 == 0: continue
        q = disc(x, y, math.sin(b) * 76.6 * K, -math.cos(b) * 76.6 * K, 2.6 * K)
        p.z -= 3.6 * ramp(q, 2.4)
        p.shade *= 1 - .34 * ramp(q, 2.4)
    p.groove(r - 71.2 * K, 1.0, .8)
    well = r - 66.0 * K                            # down to the dial
    p.paint(inside(well), (30, 35, 37))
    p.z[well < 0] = 0
    p.z += 4.0 * np.clip((r - 64.4 * K) / (1.6 * K), 0, 1) * (well < 0)
    dial = r - 64.6 * K
    p.paint(inside(dial), (17, 21, 23), .97)
    p.shade *= 1 - .55 * np.clip(1 + dial / (4.5 * K), 0, 1) ** 2 * (dial < 0) * np.clip(.62 - .5 * (x * .45 + y * .85) / (64 * K), 0, 1)  # the rim's shadow, from above left
    # The groove the arc runs in, and the ring for the breath.
    use = np.abs(a) < math.radians(135) + .02
    lane = np.maximum(abs(r - 58.8 * K) - 4.8 * K, (np.abs(a) - math.radians(136.5)) * r)
    p.paint(inside(lane), (6, 8, 9), .98)
    p.z -= 1.4 * ramp(lane, 1.8)
    # The print in the sector without a scale.
    ink = on_rim(p, "HIGH STAITHE", 58.4, 180, 8.4, 1.12)
    p.paint(ink * .80, (195, 198, 193), .97)
    for side in (-1, 1):                           # two small screws hold the dial
        b = math.radians(180 + side * 39.0)
        p.bolt(n / 2 + math.sin(b) * 58.8 * K, n / 2 - math.cos(b) * 58.8 * K, 2.3 * K, (120, 121, 116), .5 * side)
    im = p.lit(.62, .10)
    rgb = np.asarray(im).astype(np.float32)
    rgb[..., :3] = np.clip(rgb[..., :3] * (1 + grain(n, n, 5, .10)[..., None]), 0, 255)
    return Image.fromarray(rgb.astype(np.uint8), "RGBA")


def body_glass():                                  # over the dial: a window, seen once and forgotten
    n = 132 * K // 2 * 2
    y, x = np.mgrid[0:n, 0:n].astype(np.float32) - (n - 1) / 2
    r = np.hypot(x, y) / (n / 2)
    a = np.zeros((n, n), np.float32)
    big = np.hypot(x + n * .10, y + n * .62) / (n / 2)   # the edge of what is mirrored: a wide curve
    a += .085 * np.clip((1.32 - big) * n / 6, 0, 1) * np.clip(1.15 - (y / (n / 2) + 1) * .9, 0, 1)
    a += .16 * np.clip(1 - abs(r - .955) / .035, 0, 1) * np.clip(-(x * .55 + y * .84) / (n / 2) - .35, 0, 1)
    a *= np.clip((1 - r) * n / 3, 0, 1)
    return Image.fromarray(np.dstack([np.full((n, n, 3), (232, 240, 244), np.uint8), (np.clip(a, 0, 1) * 255).round().astype(np.uint8)]).astype(np.uint8), "RGBA")


def body_low():                                    # the plate that comes up behind a number that is low
    n = 70 * K
    p = Part(n, n)
    d = disc(p.x, p.y, n / 2, n / 2, n / 2 - 1)
    p.paint(inside(d), CERAMIC)
    p.raise_(d, 2.6, 4.0)
    p.groove(d + 3.0 * K, .8, .7)
    return p.lit(.55, .04)


def tile(w=58, h=26, c=6):
    p = Part(w * K, h * K)
    return p, cut_box(p.x, p.y, .5, .5, w * K - .5, h * K - .5, c * K)
def body_vest():                                   # one plate of the vest: 25 points
    p, d = tile()
    p.paint(inside(d), CERAMIC)
    p.raise_(d, 3.4, 4.6)
    p.groove(cut_box(p.x, p.y, 3.2 * K, 3.2 * K, p.w - 3.2 * K, p.h - 3.2 * K, 4.6 * K), .9, .7)
    for x in (7.2 * K, p.w - 7.2 * K): p.bolt(x, p.h / 2, 2.0 * K, turn=x * .1)
    return p.lit(.7, .05)
def body_vest_bed():                               # where one sits, seen when it is gone
    p, d = tile()
    p.paint(inside(d), (74, 81, 84), .95)
    g = cut_box(p.x, p.y, 1.1 * K, 1.1 * K, p.w - 1.1 * K, p.h - 1.1 * K, 5.4 * K)
    p.paint(inside(g), (8, 10, 11), .96)
    p.z -= 2.4 * ramp(g, 2.5)
    for x in (7.2 * K, p.w - 7.2 * K):             # the holes of its screws
        q = disc(p.x, p.y, x, p.h / 2, 1.5 * K)
        p.paint(inside(q), (70, 76, 78), .96)
        p.paint(inside(q + 1.6), (3, 4, 4), .98)
    return p.lit(.8, .05)


def cracks(seed, w, h, at, arms):                  # lines that run out from where it was hit
    s = 4
    im = Image.new("L", (w * s, h * s), 0)
    d = ImageDraw.Draw(im)
    r = np.random.default_rng(seed)
    def run(x, y, a, left, wide):
        while left > 0:
            step = r.uniform(4, 8)
            u, v = x + math.cos(a) * step, y + math.sin(a) * step
            d.line([(x * s, y * s), (u * s, v * s)], fill=255, width=max(1, round(wide * s)))
            if r.random() < .30 and wide > 1.0: run(u, v, a + r.choice((-1, 1)) * r.uniform(.5, 1.0), left * .5, wide * .62)
            x, y, a, left, wide = u, v, a + r.normal(0, .34), left - step, max(wide * .90, .8)
    for a in arms: run(*at, a + r.normal(0, .1), r.uniform(40, 80), 1.9)
    return np.asarray(im, np.float32).reshape(h, s, w, s).mean(axis=(1, 3)) / 255
def body_vest_crack():                             # over a plate that has taken a good part of what it can
    w, h = 58 * K, 26 * K
    a = cracks(11, w, h, (w * .30, h * .42), (.2, 1.3, 2.8, 4.3, 5.7))
    p, d = tile()
    y, x = np.mgrid[0:h, 0:w]
    dark = a
    lit = np.clip(np.roll(np.roll(a, 1, 0), 1, 1) - a, 0, 1)
    edge = np.clip(-cut_box(x + .5, y + .5, .5, .5, w - .5, h - .5, 6 * K), 0, 1)
    al = np.clip(dark * .95 + lit * .7, 0, 1) * edge
    rgb = np.where((dark >= lit)[..., None], np.array((28, 30, 30)), np.array((255, 253, 246)))
    return Image.fromarray(np.dstack([rgb, al * 255]).round().astype(np.uint8), "RGBA")


def small(part):                                   # one pixel for a unit, for small screens: the engine makes no mips
    def made():
        a = np.asarray(part(), np.float32)
        a = a[:a.shape[0] // K * K, :a.shape[1] // K * K]
        al = a[..., 3:] / 255
        pre = np.dstack([a[..., :3] * al, al]).reshape(a.shape[0] // K, K, a.shape[1] // K, K, 4).mean(axis=(1, 3))
        return Image.fromarray(np.dstack([pre[..., :3] / np.maximum(pre[..., 3:], 1e-4), pre[..., 3:] * 255]).clip(0, 255).round().astype(np.uint8), "RGBA")
    return made


PARTS = {f.__name__: f for f in (body_gauge, body_glass, body_low, body_vest, body_vest_bed, body_vest_crack)}
PARTS |= {n + "_s": small(f) for n, f in list(PARTS.items())}

if __name__ == "__main__":
    make(PARTS, __doc__)
