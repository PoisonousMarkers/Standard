"""The suit's vitals in the lower left of the display, and the plates of the vest beside them.

    python3 hud_body.py --out ../../../games/wrackline/assets/ui/hud [--only body_shell]

An eight-sided shell of ceramic armour, cut at 45 degrees like the guns are: a plate on each side, a graphite coupling
between them at the top and a chin plate below. Inside runs the track for your health, twenty cells of 5 points. The cells
are so many to a side (1, 4, 3, 4, 3, 4, 1) that a quarter ends exactly at a corner, half at the top. What moves is drawn
by HudBody.cpp. Twice as large as the game draws it at 1080 lines.
"""
import math
from functools import partial
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw
from fittings import Part, cut_box, disc, hexagon, inside, ramp, round_box
from hud import grain, make

K = 2                     # pixels for a unit
R = 76                    # half the shell's size, units: as kReach in HudBody.cpp
CLAY = (222, 218, 209)
LANE, THICK = 53.5, 8.0   # the middle of the track, its width: as kLane, kLaneWide
CELL = LANE / (2 + 3 / math.sqrt(2))
OFF = 2 * LANE - 3 * CELL / math.sqrt(2) - LANE * math.sqrt(2)  # |x| + |y| on a slanted side, less what a regular one has


def level(x, y):          # the eight-sided figure a point lies on, by the distance of its straight sides from the middle
    ax, ay = abs(x), abs(y)
    return np.maximum(np.maximum(ax, ay), (ax + ay - OFF) * .7071)
def segment(x, y, a, b, wide, cap=0.0):            # distance to a bar from a to b
    dx, dy = b[0] - a[0], b[1] - a[1]
    n = math.hypot(dx, dy)
    u, v = ((x - a[0]) * dx + (y - a[1]) * dy) / n, abs((x - a[0]) * dy - (y - a[1]) * dx) / n
    return np.maximum(np.maximum(-u, u - n), v - wide / 2)
def fastener(p, cx, cy, r, turn=.2):               # black, a hexagon in it; all in pixels
    d = disc(p.x, p.y, cx, cy, r)
    p.shade *= 1 - .35 * np.clip(1 - np.maximum(disc(p.x, p.y, cx, cy + r * .25, r), 0) / (r * .6), 0, 1) ** 2 * (d > 0)
    p.paint(inside(d), (44, 48, 50))
    p.z += r * .30 * ramp(d, r * .35) * (d < 0)
    s = hexagon(p.x, p.y, cx, cy, r * .46, turn)
    p.paint(inside(s), (8, 9, 10))
    p.z -= r * .3 * ramp(s, r * .2)
def recess(p, d, deep=2.6, colour=(16, 19, 21)):   # a slot cut through the shell; its lower edge catches light
    p.shade *= 1 - .20 * np.clip(1 - np.maximum(d, 0) / 1.6, 0, 1) * (d > 0)
    p.paint(inside(d), colour)
    p.z -= deep * ramp(d, 1.6)


FOOT = CELL * math.sqrt(2) / 2                     # the first and the last cell lie on a slanted side
def corners():            # of the track, from its start in the lower left to its end in the lower right
    h = 2 * CELL
    return [(FOOT - LANE, h + FOOT), (-LANE, h), (-LANE, -h), (-h, -LANE), (h, -LANE), (LANE, -h), (LANE, h), (LANE - FOOT, h + FOOT)]
def cell(i):              # its two ends, and on which side of the track it lies
    left = i
    for s, many in enumerate((1, 4, 3, 4, 3, 4, 1)):
        if left < many:
            a, b = corners()[s:s + 2]
            f = lambda t: (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)
            return f(left / many), f((left + 1) / many), s, left == 0 and s > 0, left == many - 1 and s < 6
        left -= many
def cell_shape(x, y, i, gap=1.7, wide=THICK):      # units; at a corner it is cut along the line both sides share
    a, b, s, turns_in, turns_out = cell(i)
    dx, dy = (b[0] - a[0]) / CELL, (b[1] - a[1]) / CELL
    u, v = (x - a[0]) * dx + (y - a[1]) * dy, (x - a[0]) * dy - (y - a[1]) * dx   # along, and outwards
    t = math.tan(math.pi / 8)
    begin = -u - (v * t if turns_in else 0) + gap / 2
    end = u - CELL - (v * t if turns_out else 0) + gap / 2
    return np.maximum(np.maximum(begin, end), abs(v) - wide / 2)


def body_shell():
    n = 2 * R * K
    p = Part(n, n)
    x, y = (p.x - n / 2) / K, (p.y - n / 2) / K
    q = level(x, y)
    # Under it all: a graphite frame that shows in the gaps, and the dark face.
    p.paint(inside((q - R + 1.0) * K), (27, 31, 33))
    p.z += 2.2 * ramp((q - R + 1.0) * K, 2)
    p.z -= 1.4 * ramp((q - 65.6) * K, 2.4)
    face = (q - 63.2) * K
    p.paint(inside(face), (17, 21, 23), .97)
    p.shade *= 1 - .5 * np.clip(1 + face / (5 * K), 0, 1) ** 2 * (face < 0) * np.clip(.7 - (x * .5 + y * .8) / 60, 0, 1)
    cut = 2 * CELL + 2 * FOOT - LANE                # y - |x| where the track ends and the chin begins
    use = y < abs(x) + cut + 1.0
    lane = np.where(use, abs(q - LANE) - THICK / 2 - 1.5, 9) * K
    p.paint(inside(lane), (7, 9, 10), .98)
    p.z -= 1.6 * ramp(lane, 1.8)
    for i in range(20): p.paint(inside(cell_shape(x, y, i) * K) * .9, (43, 49, 52), .98)

    # The armour: two sides, a coupling at the top, a chin.
    body = np.maximum(q - R + .3, 67.6 - q)
    left = np.maximum.reduce([body, x + 1, (y + x - cut) * .7071 + .9, (x + 13.5 - (y + R) * .55) * .876])
    right = np.maximum.reduce([body, -x + 1, (y - x - cut) * .7071 + .9, (-x + 13.5 - (y + R) * .55) * .876])
    chin = np.maximum.reduce([q - R + .3, 48.0 - q, (abs(x) - y + cut) * .7071 + .9])
    for part, high in ((left, 5.0), (right, 5.0), (chin, 6.0)):
        d = part * K
        p.dark(d, 3.0, .55)
        p.shade = np.where(d < 0, 1, p.shade)
        p.paint(inside(d), CLAY)
        p.z = np.where(d < 0, high * ramp(d, 4.2), p.z)
    key = np.maximum.reduce([q - R + 1.6, 61.8 - q, (abs(x) - 11.2 + (y + R) * .55) * .876]) * K
    p.paint(inside(key), (50, 56, 59))
    p.z = np.where(key < 0, 2.6 * ramp(key, 2.4), p.z)
    # A step along the inside of the side plates, as if they were two layers thick.
    side = np.minimum(left, right) * K
    step = np.maximum(side, (q - 70.2) * K)
    p.shade *= 1 - .10 * inside(step)
    p.z -= 1.2 * ramp(step, 1.2) * (step < 0)
    # What is cut into them.
    recess(p, round_box(x, y, -74.0, -14, -70.4, 14, .8) * K)
    for i in range(4):                             # vents, as on the slides of the pistols
        cx = 17 + i * 4.6
        recess(p, segment(x, y, (cx - 1.8, 66.6), (cx + 1.8, 58.2), 1.9) * K, 2.0)
    for cx, cy in ((-72.0, -24.5), (-37.0, 59.5), (51.6, -51.6), (72.0, 24.0)): fastener(p, n / 2 + cx * K, n / 2 + cy * K, 2.3 * K, cx * .1)
    cross = np.minimum(round_box(x, y, -6, 60.0, 6, 64.4, .6), round_box(x, y, -2.2, 56.2, 2.2, 68.2, .6)) * K
    recess(p, cross, 1.6, (30, 35, 37))
    im = p.lit(.60, .08)
    rgb = np.asarray(im).astype(np.float32)
    rgb[..., :3] = np.clip(rgb[..., :3] * (1 + grain(n, n, 5, .07)[..., None]), 0, 255)
    return Image.fromarray(rgb.astype(np.uint8), "RGBA")


TILE = 24                 # units: each cell alone in the middle of its place, five to a row
def body_cells():
    w, h = 5 * TILE * K, 4 * TILE * K
    p = Part(w, h)
    d = np.full_like(p.x, 99)
    for i in range(20):
        a, b, *_ = cell(i)
        ox, oy = (i % 5 + .5) * TILE, (i // 5 + .5) * TILE
        x, y = p.x / K - ox, p.y / K - oy
        here = np.maximum(abs(x), abs(y)) < TILE / 2
        d = np.where(here, cell_shape(x + (a[0] + b[0]) / 2, y + (a[1] + b[1]) / 2, i) * K, d)
    p.paint(inside(d), (246, 247, 247))
    p.raise_(d, 1.0, 1.8)
    return p.lit(.35, 0)


def body_you():                                    # you, in a helmet: white, for a tint
    p = Part(24 * K, 24 * K)
    x, y = p.x / K - 12, p.y / K
    ax = abs(x)
    head = np.maximum.reduce([ax - 5, 1 - y, y - 11.2, (ax - y - 1.6) * .7071, (ax + y - 13.6) * .7071])
    body = np.maximum.reduce([ax - 10.2, 13 - y, y - 23, (ax - y + 6.8) * .7071])
    p.paint(inside(np.minimum(head, body) * K), (255, 255, 255))
    return p.lit(0, 0)


# --- The vest: plates that lean and lie one behind the other ---
VH, LEAN = 27, 9          # units; LEAN: how far the top is to the right of the foot, as kLean
WIDTHS = dict(vest=64, vest_short=38)              # the short ones are for a vest of five plates and more
def slab(VW, inset=.4, c=5.5):
    p = Part(VW * K, VH * K)
    x, y = p.x / K, p.y / K
    lean = x - (VH - y) / VH * LEAN                # 0 at its left flank
    n = math.hypot(1, LEAN / VH)
    d = np.maximum.reduce([(inset - lean) / n, (lean - (VW - LEAN) + inset) / n, inset - y, y - VH + inset])
    d = np.maximum(d, ((x - y) - (VW - c) + inset) * .7071)    # its two sharp corners are cut
    d = np.maximum(d, ((y - x) - (VH - c) + inset) * .7071)
    return p, x, y, d * K
def body_vest(VW):                                   # one plate: 25 points
    p, x, y, d = slab(VW)
    p.paint(inside(d), CLAY)
    p.z += 3.0 * ramp(d, 3.4)
    lean = x - (VH - y) / VH * LEAN
    lower = np.maximum(d + 2.6 * K, np.maximum(10.6 - y, (x + y * .55 - (VW - 10.5)) * .876) * K)   # a second layer, set in, its end cut
    p.z -= .20 * np.maximum(y - 3, 0) * K * (d < 0) * .5
    p.shade *= 1 - .16 * inside(lower)
    p.z -= 2.0 * ramp(lower, 1.6)
    fastener(p, 12.6 * K, 17.6 * K, 2.2 * K)
    return p.lit(.62, .10)
def body_vest_bed(VW):                               # where one sits
    p, x, y, d = slab(VW)
    p.paint(inside(d), (150, 156, 156), .95)
    g = d + 1.0 * K
    p.paint(inside(g), (8, 10, 11), .96)
    p.z -= 2.4 * ramp(g, 2.5)
    return p.lit(.8, .05)
def body_vest_rim(VW):                               # white, for a tint: round the one that takes the next hit
    p, x, y, d = slab(VW)
    p.paint(inside(abs(d + .7 * K) - .7 * K), (255, 255, 255))
    p.a *= p.a > 0
    return p.lit(0, 0)


def body_vest_flash(VW):                             # white all over, for a tint: it was hit
    p, x, y, d = slab(VW)
    p.paint(inside(d), (255, 255, 255))
    return p.lit(0, 0)


def body_vest_gone(VW):                              # what is left of one: a splinter at either end, held by the frame
    p, x, y, d = slab(VW)
    def splinter(points):                          # right of a broken line, from the top down
        e = np.full_like(x, -99)
        for (ax, ay), (bx, by) in zip(points, points[1:]):
            here = (y >= ay) & (y <= by)
            e = np.where(here, x - (ax + (bx - ax) * (y - ay) / (by - ay)), e)
        return e
    left = splinter([(9.5, 0), (13.5, 7), (10.5, 11), (17.5, 19), (16, 22.5), (min(22, VW * .5), 27)])
    right = -splinter([(VW - 15, 0), (VW - 9, 6), (VW - 10.5, 10), (VW - 5, 16), (VW - 6, 27)])
    part = np.maximum(np.minimum(left, right) * .85, d / K + .8) * K
    p.paint(inside(part), (92, 95, 94))
    p.z += 2.2 * ramp(part, 2.0)
    fastener(p, 7.6 * K, 21.0 * K, 1.8 * K)
    return p.lit(.8, .03)


def body_vest_shards(VW):                          # what flies off when it breaks: three pieces, one under the other
    im = Image.new("RGBA", (VW * K, 3 * VH * K))
    whole = Image.alpha_composite(body_vest(VW), body_vest_crack(VW))
    a, b = VW * .36, VW * .66
    lines = [[(a + 5, -1), (a + 1, 6), (a + 6, 11), (a - 3, 19), (a - 1, 28)], [(b - 1, -1), (b + 5, 8), (b, 15), (b + 1, 20), (b - 6, 28)]]
    for i in range(3):
        m = Image.new("L", (VW * K * 4, VH * K * 4), 0)
        left = lines[i - 1] if i else [(-1, -1), (-1, 28)]
        right = lines[i] if i < 2 else [(VW + 1, -1), (VW + 1, 28)]
        ImageDraw.Draw(m).polygon([(x * K * 4, y * K * 4) for x, y in left + right[::-1]], fill=255)
        m = np.asarray(m.resize((VW * K, VH * K), Image.LANCZOS), np.float32) / 255
        c = np.asarray(whole, np.float32).copy()
        c[..., 3] *= m
        im.paste(Image.fromarray(c.round().astype(np.uint8), "RGBA"), (0, i * VH * K))
    return im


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
            if r.random() < .16 and wide > 1.0: run(u, v, a + r.choice((-1, 1)) * r.uniform(.5, 1.0), left * .5, wide * .62)
            x, y, a, left, wide = u, v, a + r.normal(0, .34), left - step, max(wide * .90, .8)
    for a in arms: run(*at, a + r.normal(0, .1), r.uniform(44, 80), 3.4)
    return np.asarray(im, np.float32).reshape(h, s, w, s).mean(axis=(1, 3)) / 255
def body_vest_crack(VW):                             # over a plate that has taken a good part of what it can
    w, h = VW * K, VH * K
    a = cracks(11, w, h, (w * .46, h * .40), (.35, 1.9, 3.3, 5.0))
    p, x, y, d = slab(VW)
    s = p.x.shape[0] // h
    edge = np.clip(-d, 0, 1).reshape(h, s, w, s).mean(axis=(1, 3))
    lit = np.clip(np.roll(np.roll(a, 1, 0), 1, 1) - a, 0, 1)
    al = np.clip(a * .95 + lit * .7, 0, 1) * edge
    rgb = np.where((a >= lit)[..., None], np.array((28, 30, 30)), np.array((255, 253, 246)))
    return Image.fromarray(np.dstack([rgb, al * 255]).round().astype(np.uint8), "RGBA")


PARTS = {f.__name__: f for f in (body_shell, body_cells, body_you)}
for size, wide in WIDTHS.items():
    for f in (body_vest, body_vest_bed, body_vest_rim, body_vest_flash, body_vest_gone, body_vest_crack, body_vest_shards): PARTS[f.__name__.replace("vest", size)] = partial(f, wide)

if __name__ == "__main__":
    make(PARTS, __doc__)
