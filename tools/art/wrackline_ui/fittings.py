"""What the menus are built from: ceramic and graphite with depth, wear, and the fittings that are screwed on.

    python3 fittings.py --out ../../../games/wrackline/assets/ui

Needs numpy and Pillow. Each part is a height field that gets lit from above left, so bevels, grooves and bolts agree with
each other. Nine-slices keep their corners and have plain edges; what would show a stretch is a picture of its own that the
game lays over at one size (wear, chart, salt, mist: these can be repeated, see Fittings.cpp).
"""
import argparse, math
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

S = 3  # drawn this much larger
CERAMIC, GRAPHITE, BLACK = (222, 218, 209), (62, 69, 73), (24, 28, 30)


# --- Shapes: distances to an edge in pixels, negative inside ---
def field(w, h):
    y, x = np.mgrid[0:h * S, 0:w * S].astype(np.float32)
    return (x + .5) / S, (y + .5) / S
def cut_box(x, y, x0, y0, x1, y1, c):
    cx, cy, hx, hy = (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) / 2, (y1 - y0) / 2
    ax, ay = abs(x - cx), abs(y - cy)
    return np.maximum(np.maximum(ax - hx, ay - hy), (ax + ay - (hx + hy - c)) * .7071)
def round_box(x, y, x0, y0, x1, y1, r):
    ax, ay = abs(x - (x0 + x1) / 2) - (x1 - x0) / 2 + r, abs(y - (y0 + y1) / 2) - (y1 - y0) / 2 + r
    return np.hypot(np.maximum(ax, 0), np.maximum(ay, 0)) + np.minimum(np.maximum(ax, ay), 0) - r
def disc(x, y, cx, cy, r): return np.hypot(x - cx, y - cy) - r
def hexagon(x, y, cx, cy, r, turn=0.3):
    a = [turn + i * math.pi / 3 for i in range(3)]
    return np.maximum.reduce([abs((x - cx) * math.cos(t) + (y - cy) * math.sin(t)) for t in a]) - r
def inside(d, soft=.35): return np.clip(.5 - d / soft / 2, 0, 1)
def ramp(d, wide): return np.clip(-d / wide, 0, 1)  # 0 at the edge, 1 from `wide` inwards


class Part:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.x, self.y = field(w, h)
        self.z = np.zeros_like(self.x)
        self.rgb = np.zeros((*self.x.shape, 3), np.float32)
        self.a = np.zeros_like(self.x)
        self.shade = np.ones_like(self.x)  # what the light can't reach

    def paint(self, m, colour, alpha=1.0):
        m = m[..., None]
        self.rgb = self.rgb * (1 - m) + np.array(colour, np.float32) * m
        self.a = self.a * (1 - m[..., 0]) + alpha * m[..., 0]
    def raise_(self, d, high, bevel=2.0): self.z += high * ramp(d, bevel)
    def dark(self, d, wide, most):  # a soft shadow around a shape
        self.shade *= 1 - most * np.clip(1 - np.maximum(d, 0) / wide, 0, 1) ** 2 * (d > 0)
    def groove(self, d, wide=1.0, deep=1.2):
        g = np.clip(1 - abs(d) / wide, 0, 1)
        self.z -= deep * g
        self.shade *= 1 - .45 * g
    def bolt(self, cx, cy, r, colour=(150, 146, 136), turn=.3):
        d = disc(self.x, self.y, cx, cy, r)
        self.dark(disc(self.x, self.y, cx + r * .15, cy + r * .35, r), r * .9, .5)
        self.paint(inside(d), colour)
        self.z += r * .5 * np.sqrt(np.clip(1 - (np.maximum(d + r, 0) / r) ** 2, 0, 1)) * (d < 0)
        s = hexagon(self.x, self.y, cx, cy, r * .42, turn)
        self.paint(inside(s), tuple(c * .28 for c in colour))
        self.z -= r * .4 * ramp(s, r * .2)

    def lit(self, contrast=1.0, gloss=.10):
        gy, gx = np.gradient(self.z, 1 / S)
        n = 1 / np.sqrt(gx * gx + gy * gy + 1)
        lx, ly, lz = -.36, -.66, .66
        l = np.clip((-gx * lx - gy * ly + lz) * n, 0, 1.5) / lz
        half = np.clip((-gx * -.2 - gy * -.38 + .90) * n, 0, 1) ** 40
        flat = .90 ** 40
        rgb = self.rgb * (1 + (l - 1) * contrast)[..., None] * self.shade[..., None] + 255 * gloss * np.clip(half - flat, 0, 1)[..., None]
        im = np.dstack([np.clip(rgb, 0, 255), np.clip(self.a, 0, 1) * 255])
        # Smaller with the colour weighted by what can be seen, so no dark rim comes in from outside.
        k = im[..., 3:] / 255
        im[..., :3] *= k
        im = im.reshape(self.h, S, self.w, S, 4).mean(axis=(1, 3))
        k = np.maximum(im[..., 3:] / 255, 1e-4)
        im[..., :3] = np.clip(im[..., :3] / k, 0, 255)
        return Image.fromarray(im.round().astype(np.uint8), "RGBA")


# --- Nine-slices ---
def plate():                                       # border 36: a groove and a bolt in each corner
    p = Part(192, 192)
    d = cut_box(p.x, p.y, 0, 0, 192, 192, 24)
    p.paint(inside(d), CERAMIC)
    p.raise_(d, 2.4, 3.2)
    p.groove(cut_box(p.x, p.y, 8, 8, 184, 184, 20), 1.1, 1.0)
    for x in (27, 165):
        for y in (27, 165): p.bolt(x, y, 5.4, turn=.2 + x * .01 + y * .023)
    return p.lit(.62)
def chip():                                        # border 16: a button that is chosen, a small head
    p = Part(96, 96)
    d = cut_box(p.x, p.y, 0, 0, 96, 96, 11)
    p.paint(inside(d), CERAMIC)
    p.raise_(d, 2.2, 2.8)
    p.groove(cut_box(p.x, p.y, 5.5, 5.5, 90.5, 90.5, 9.5), .8, .7)
    return p.lit(.62)
def button():                                      # border 16: graphite, tinted darker until you point at it
    p = Part(96, 96)
    d = cut_box(p.x, p.y, 0, 0, 96, 96, 9)
    p.paint(inside(d), (20, 24, 26), .96)
    e = cut_box(p.x, p.y, 1.6, 1.6, 94.4, 94.4, 8.4)
    p.paint(inside(e), (66, 74, 78), .94)
    p.raise_(e, 1.8, 2.4)
    return p.lit(.95, .2)
def panel():                                       # border 52: dark glass in a graphite frame, ceramic caps on the corners
    n = 192
    p = Part(n, n)
    d = cut_box(p.x, p.y, 0, 0, n, n, 26)
    p.paint(inside(d), GRAPHITE, 1.0)
    p.raise_(d, 2.0, 2.4)
    glass = cut_box(p.x, p.y, 7, 7, n - 7, n - 7, 23)
    p.z -= 2.4 * ramp(glass, 1.6)
    p.paint(inside(glass), (17, 21, 23), .92)
    p.shade *= 1 - .45 * np.clip(1 + glass / 12, 0, 1) * (glass < 0)
    # Caps: the frame of a larger cut box, kept only near the corners.
    ring = np.maximum(cut_box(p.x, p.y, 0, 0, n, n, 26), -cut_box(p.x, p.y, 11, 11, n - 11, n - 11, 21))
    near = np.maximum(np.minimum(p.x, n - p.x) - 47, np.minimum(p.y, n - p.y) - 47)
    slant = np.minimum(p.x, n - p.x) + np.minimum(p.y, n - p.y)
    cap = np.minimum(np.maximum(ring, near), np.maximum(np.maximum(d, (slant - 50) * .7071), near))
    p.dark(cap, 4, .6)
    p.paint(inside(cap), CERAMIC)
    p.z += 2.2 * ramp(cap, 2.2)
    for x in (18.5, n - 18.5):
        for y in (18.5, n - 18.5): p.bolt(x, y, 3.9, turn=x * .02 + y * .013)
    return p.lit(.7)
def strip():                                       # border 16: the same without caps, for one line of text
    p = Part(96, 96)
    d = cut_box(p.x, p.y, 0, 0, 96, 96, 13)
    p.paint(inside(d), GRAPHITE)
    p.raise_(d, 1.8, 2.2)
    g = cut_box(p.x, p.y, 4.5, 4.5, 91.5, 91.5, 11.5)
    p.z -= 2.0 * ramp(g, 1.4)
    p.paint(inside(g), (17, 21, 23), .93)
    p.shade *= 1 - .4 * np.clip(1 + g / 8, 0, 1) * (g < 0)
    return p.lit(.8)
def slot():                                        # border 28: a tray pressed into the panel, with corner marks
    n = 128
    p = Part(n, n)
    d = cut_box(p.x, p.y, 0, 0, n, n, 12)
    p.paint(inside(d), (78, 86, 90))
    p.raise_(d, 1.6, 2.0)
    t = cut_box(p.x, p.y, 4, 4, n - 4, n - 4, 10)
    glow = np.clip(1 - np.hypot((p.x - 64) / 66, (p.y - 56) / 62), 0, 1) ** 1.1
    p.paint(inside(t), (32, 37, 40))
    p.rgb += (inside(t) * glow * 34)[..., None]
    p.z -= 3.4 * ramp(t, 3.0)
    p.shade *= 1 - .55 * np.clip(1 - (p.y - 4) / 16, 0, 1) * inside(t)
    for sx in (0, 1):
        for sy in (0, 1):
            x, y = (n - p.x if sx else p.x), (n - p.y if sy else p.y)
            mark = np.minimum(round_box(x, y, 11, 11, 23, 13, 0), round_box(x, y, 11, 11, 13, 23, 0))
            p.rgb += (inside(mark, .8) * 58)[..., None]
    return p.lit(.75, .15)
def tray():                                        # border 26: a moulded tray that things lie in: a rim, a wall, a soft floor
    n = 160
    p = Part(n, n)
    d = cut_box(p.x, p.y, 0, 0, n, n, 13)
    p.paint(inside(d), (92, 101, 105))
    p.raise_(d, 2.2, 2.4)
    well_ = cut_box(p.x, p.y, 5, 5, n - 5, n - 5, 11)
    floor = cut_box(p.x, p.y, 13, 13, n - 13, n - 13, 8)
    p.paint(inside(well_), (46, 53, 57))
    p.z -= 9.0 * ramp(well_, 8.0)                      # a wall that falls away, light on the lower and dark on the upper side
    p.rgb += (inside(floor) * np.clip(1 - np.hypot((p.x - 80) / 92, (p.y - 92) / 84), 0, 1) * 30)[..., None]
    grain = np.random.default_rng(4).normal(0, 1, (n // 2, n // 2)).repeat(2 * S, 0).repeat(2 * S, 1)
    p.rgb += (inside(floor) * grain * 1.1)[..., None]
    p.shade *= 1 - .50 * np.clip(1 - (p.y - 5) / 30, 0, 1) ** 1.5 * inside(well_)   # the upper wall throws its shadow on the floor
    p.shade *= 1 - .26 * np.clip(1 - (p.x - 5) / 20, 0, 1) ** 1.5 * inside(well_)
    return p.lit(.62, .12)
def tag():                                         # left 34, else 12: a price tag of ceramic with a hole for its wire
    w, h = 112, 48
    p = Part(w, h)
    d = np.maximum(cut_box(p.x, p.y, 0, 0, w, h, 5), (13 - p.x - np.minimum(p.y, h - p.y)) * .7071)
    p.paint(inside(d), CERAMIC)
    p.raise_(d, 1.8, 2.2)
    hole = disc(p.x, p.y, 14, h / 2, 4.6)
    p.dark(hole, 3, .35)
    p.paint(inside(hole), (26, 30, 32))
    p.z -= 2 * ramp(hole, 1.2)
    p.groove(p.x - 26, 1.0, .7)
    return p.lit(.62)
def bench():                                       # 256, repeats: the mat of a counter, ruled in squares
    n = 256
    p = Part(n, n)
    p.paint(np.ones_like(p.x), (44, 51, 54))
    grain = np.random.default_rng(9).normal(0, 1, (n, n)).repeat(S, 0).repeat(S, 1)
    p.rgb += (grain * 1.7)[..., None]
    for step, wide, deep in ((16, .55, .30), (64, .8, .75)):
        for a in (p.x, p.y): p.rgb += (np.clip(1 - np.minimum(a % step, step - a % step) / wide, 0, 1) * deep * 22)[..., None]
    return p.lit(1, 0)
def chit():                                        # 96 x 66: one token lying on its side of a pile: hexagonal ceramic, a dark core
    w, h, rim = 96, 66, 13
    p = Part(w, h)
    def six(y0, r):                                # a hexagon seen from above and in front
        x, y = (p.x - w / 2), (p.y - y0) / .50
        return np.maximum(abs(x) - r, abs(x) * .5 + abs(y) * .866 - r) * .8
    top, r = 27, 45
    body = np.minimum.reduce([six(top + k, r) for k in np.linspace(0, rim, 9)])
    p.paint(inside(body), (150, 147, 138))
    p.rgb *= (1 - .42 * np.clip((p.y - top - 8) / 24, 0, 1))[..., None]
    band = np.minimum.reduce([six(top + k, r + .3) for k in np.linspace(rim * .40, rim * .62, 4)])
    p.paint(inside(np.maximum(band, -six(top + rim * .36, r + .3))) * inside(body), (70, 78, 82))
    face = six(top, r)
    p.paint(inside(face), CERAMIC)
    p.z += 1.6 * ramp(face, 3.0)
    p.groove(six(top, r - 9), 1.2, 1.1)
    p.paint(inside(six(top, 17)), (52, 60, 64))
    p.paint(inside(np.maximum(six(top, 9), -six(top, 5.5))), (150, 190, 225))
    return p.lit(.55, .1)
def frame():                                       # border 40: over a picture, which shows through the middle
    n = 128
    p = Part(n, n)
    d = cut_box(p.x, p.y, 0, 0, n, n, 14)
    hole = cut_box(p.x, p.y, 6, 6, n - 6, n - 6, 12)
    p.paint(inside(np.maximum(d, -hole)), GRAPHITE)
    p.z += 2.2 * ramp(np.maximum(d, -hole), 1.8)
    corner = np.maximum(d, (np.minimum(p.x, n - p.x) + np.minimum(p.y, n - p.y) - 38) * .7071)
    p.paint(inside(corner), GRAPHITE)
    p.z = np.where(corner < 0, 2.4 * ramp(corner, 2.0), p.z)
    for x in (13, n - 13):
        for y in (13, n - 13): p.bolt(x, y, 3.8, (128, 134, 136), turn=x * .03 + y * .017)
    shadow = np.clip(1 + hole / 16, 0, 1) ** 2 * .55 * (hole < 0) * (corner > 0)
    im = p.lit(.9)
    under = Image.fromarray((np.clip(shadow, 0, 1) * 255).astype(np.uint8), "L").resize((n, n), Image.LANCZOS)
    back = Image.new("RGBA", (n, n), (8, 10, 12, 0))
    back.putalpha(under)
    return Image.alpha_composite(back, im)
def well():                                        # border 14: the small dark place for a picture on a row or a plate
    p = Part(64, 64)
    d = cut_box(p.x, p.y, 0, 0, 64, 64, 7)
    p.paint(inside(d), (36, 42, 45))
    p.z -= 2.2 * ramp(d, 2.4)
    p.rgb += (np.clip(1 - np.hypot((p.x - 32) / 34, (p.y - 30) / 34), 0, 1) * 22 * inside(d))[..., None]
    p.shade *= 1 - .5 * np.clip(1 - p.y / 9, 0, 1)
    return p.lit(.8, 0)


# --- Single fittings ---
def roundel():                                     # a ceramic disc with six bolts, for a sign
    p = Part(192, 192)
    d = disc(p.x, p.y, 96, 96, 94)
    p.paint(inside(d), CERAMIC)
    p.raise_(d, 4, 5)
    p.groove(disc(p.x, p.y, 96, 96, 66), 1.4, 1.4)
    for i in range(6): p.bolt(96 + 79 * math.sin(i * math.pi / 3 + .52), 96 - 79 * math.cos(i * math.pi / 3 + .52), 6, turn=i)
    return p.lit(.62)
def bolt():
    p = Part(48, 48)
    p.bolt(22, 21, 14)
    p.a = np.maximum(p.a, .5 * np.clip(1 - np.maximum(disc(p.x, p.y, 25, 26, 14), 0) / 7, 0, 1) ** 2)
    return p.lit(.62)
def hose():                                        # a ribbed hose, lying; repeats after 48
    p = Part(48, 40)
    across = (p.y - 20) / 13
    rib = .5 + .5 * np.cos(p.x / 8 * 2 * math.pi)
    r = 13 + 2.2 * np.clip(rib * 1.6 - .3, 0, 1)
    d = abs(p.y - 20) - r
    p.paint(inside(d), (44, 49, 52))
    p.z = r * np.sqrt(np.clip(1 - ((p.y - 20) / r) ** 2, 0.02, 1)) * (d < 0)
    p.shade *= (.45 + .55 * np.clip(rib * 1.7, 0, 1)) * (1 - .35 * np.clip(across, 0, 1))
    return p.lit(.9, .35)
def hose_down():                                   # and hanging; repeats after 48 downwards
    p = Part(40, 48)
    rib = .5 + .5 * np.cos(p.y / 8 * 2 * math.pi)
    r = 13 + 2.2 * np.clip(rib * 1.6 - .3, 0, 1)
    d = abs(p.x - 20) - r
    p.paint(inside(d), (44, 49, 52))
    p.z = r * np.sqrt(np.clip(1 - ((p.x - 20) / r) ** 2, 0.02, 1)) * (d < 0)
    p.shade *= (.45 + .55 * np.clip(rib * 1.7, 0, 1)) * (1 - .35 * np.clip((p.x - 20) / 13, 0, 1))
    return p.lit(.9, .35)
def clamp():                                       # holds the end of one
    p = Part(44, 64)
    d = cut_box(p.x, p.y, 1, 1, 43, 63, 9)
    p.paint(inside(d), CERAMIC)
    p.raise_(d, 3, 4)
    for x in (14, 30): p.groove(abs(p.x - x), 1.2, 1.4)
    p.bolt(22, 13, 4.2); p.bolt(22, 51, 4.2, turn=.9)
    return p.lit(.7)
def edge():                                        # border 16: only a line, white, around what has the focus
    p = Part(96, 96)
    d = cut_box(p.x, p.y, 0, 0, 96, 96, 9)
    p.rgb[:] = 255
    p.a = inside(np.maximum(d, -(d + 4.2)))
    return p.lit(0, 0)
def lamp(on):                                      # small, white: a machine that is calm; dark when off
    p = Part(64, 64)
    d = disc(p.x, p.y, 32, 32, 15)
    p.paint(inside(d), GRAPHITE)
    p.raise_(d, 2.6, 3.2)
    g = disc(p.x, p.y, 32, 32, 10)
    p.paint(inside(g), (244, 246, 244) if on else (30, 35, 37))
    p.z = np.where(g < 0, 2 * np.sqrt(np.clip(-g / 10, 0, 1)), p.z)
    return p.lit(.3 if on else .9, .3)
def glow():
    y, x = np.mgrid[0:128, 0:128]
    a = np.clip(1 - np.hypot(x - 63.5, y - 63.5) / 63, 0, 1) ** 2.6
    return Image.fromarray(np.dstack([np.full((128, 128, 3), 255), a * 255]).astype(np.uint8), "RGBA")
def seam():                                        # stands between two plates, bolted beside it; stretched only in its middle
    p = Part(40, 160)
    p.groove(abs(p.x - 20), 1.8, 1.8)
    line = np.clip(1 - abs(p.x - 20) / 1.6, 0, 1)
    p.paint(line, (62, 58, 50), .9)
    for x in (9, 31):
        for y in (20, 140): p.a = np.maximum(p.a, .35 * np.clip(1 - disc(p.x, p.y, x + 1, y + 2, 5) / 4, 0, 1)); p.bolt(x, y, 4.6, turn=x + y)
    p.a = np.maximum(p.a, .55 * np.clip(1 - abs(p.x - 22.6) / 1.2, 0, 1)); p.rgb[abs(p.x - 22.6) < 1.1] = (250, 248, 242)
    return p.lit(.5)


# --- Laid over surfaces at one size; these repeat ---
def noise(w, h, size, seed, stretch=(1, 1), rough=1.6):
    """Smooth noise that repeats, 0 to 1, evenly spread. `size`: of its largest shapes, pixels."""
    r = np.random.default_rng(seed)
    fy, fx = np.fft.fftfreq(h)[:, None] * stretch[1], np.fft.rfftfreq(w)[None] * stretch[0]
    f = np.hypot(fx, fy)
    spectrum = 1 / (1 + (f * size) ** 2) ** rough
    n = np.fft.irfft2(np.fft.rfft2(r.standard_normal((h, w))) * spectrum, s=(h, w))
    order = np.empty(n.size, np.float32)
    order[np.argsort(n, axis=None)] = np.linspace(0, 1, n.size)
    return order.reshape(h, w)
def smooth(a, lo, hi):
    t = np.clip((a - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)
def layer(rgb, alpha): return Image.fromarray(np.dstack([np.broadcast_to(np.array(rgb, np.float32), (*alpha.shape, 3)), np.clip(alpha, 0, 1) * 255]).round().astype(np.uint8), "RGBA")
def crack_lines(w, h, starts, seed, length, step=5, branch=.045):
    r = np.random.default_rng(seed)
    im = Image.new("L", (w * 2, h * 2), 0); d = ImageDraw.Draw(im)
    def run(x, y, a, n, wide):
        while n > 0 and wide > .5:
            b = a + r.normal(0, .42)
            nx, ny = x + math.cos(b) * step, y + math.sin(b) * step
            for ox in (-w, 0, w):
                for oy in (-h, 0, h): d.line([((x + ox) * 2, (y + oy) * 2), ((nx + ox) * 2, (ny + oy) * 2)], fill=round(min(1, wide / 1.4) * 255), width=max(1, round(wide * 2)))
            x, y, n = nx, ny, n - 1
            a += r.normal(0, .06)
            wide *= .988
            if r.random() < branch: run(x, y, a + r.choice((-1, 1)) * r.uniform(.5, 1.1), n * r.uniform(.3, .6), wide * .75)
    for x, y, a, wide in starts: run(x, y, a, length, wide)
    return np.asarray(im.resize((w, h), Image.LANCZOS), np.float32) / 255
def wear():
    """What years in the tide leave on ceramic: stains, streaks that run down, scratches and hairline cracks."""
    w, h = 1024, 512
    cloud = smooth(noise(w, h, 150, 1), .45, 1.05) * .10
    streak = smooth(noise(w, h, 44, 2, (.22, 5)), .72, 1.02) * smooth(noise(w, h, 140, 3), .3, .9) * .17
    speck = smooth(noise(w, h, 3.0, 4, rough=1.2), .988, 1) * .30
    r = np.random.default_rng(5)
    im = Image.new("L", (w * 2, h * 2), 0); d = ImageDraw.Draw(im)
    for _ in range(46):
        x, y, a, n = r.uniform(0, w), r.uniform(0, h), r.normal(.25, .3), r.uniform(20, 110)
        for ox in (-w, 0): d.line([((x + ox) * 2, y * 2), ((x + ox + math.cos(a) * n) * 2, (y + math.sin(a) * n) * 2)], fill=int(r.uniform(25, 75)), width=1)
    scratch = np.asarray(im.resize((w, h), Image.LANCZOS), np.float32) / 255
    crack = crack_lines(w, h, [(180, 40, 1.2, 1.3), (640, 330, .4, 1.2), (900, 120, 2.2, 1.0)], 8, 42)
    dirt, dark = 1 - (1 - cloud) * (1 - streak) * (1 - speck), np.maximum(scratch, crack * .72)
    a = 1 - (1 - dirt) * (1 - dark)
    k = (dark / np.maximum(dark + dirt, 1e-4))[..., None]
    rgb = np.array((104, 82, 56)) * (1 - k) + np.array((44, 40, 36)) * k
    return Image.fromarray(np.dstack([rgb, a * 255]).round().astype(np.uint8), "RGBA")
def crack():
    """One large break in a plate, from the left edge inwards."""
    n = 640
    c = crack_lines(n, n, [(n - 1, 200, math.pi - .25, 2.6), (n - 90, 226, 2.0, 1.9), (n - 210, 250, -2.4, 1.7)], 21, 62, 6, .07)
    x = np.linspace(0, 1, n)[None]
    c[:, :8] = 0
    light = np.roll(c, (2, 2), (0, 1)) * (1 - c)
    a = np.maximum(c * .85, light * .7) * smooth(x, 0, .2)
    rgb = np.array((52, 47, 41)) * (c >= light * .8)[..., None] + np.array((252, 250, 244)) * (c < light * .8)[..., None]
    return Image.fromarray(np.dstack([rgb, a * 255]).round().astype(np.uint8), "RGBA")
def chart(font):
    """A chart of the seabed for the dark glass: depth lines, soundings, and the crosses of its grid."""
    n = 1024
    f = noise(n, n, 330, 12, rough=2.6)
    gy, gx = np.gradient(np.pad(f, 1, mode="wrap"))
    g = np.maximum(np.hypot(gx, gy)[1:-1, 1:-1], 1e-6)
    a = np.zeros_like(f)
    for i in range(1, 15):
        far = abs(f - i / 15) / g
        a = np.maximum(a, np.clip(1.15 - far, 0, 1) * (1.0 if i % 5 == 0 else .5))
    im = Image.new("L", (n, n), 0); d = ImageDraw.Draw(im)
    r = np.random.default_rng(3)
    face = ImageFont.truetype(font, 17)
    for i in range(6):
        for k in range(6):
            x, y = int((i + r.uniform(.2, .8)) * n / 6), int((k + r.uniform(.2, .8)) * n / 6)
            if min(x, y) < 30 or max(x, y) > n - 40: continue
            d.text((x, y), str(int(2 + 24 * (1 - f[y, x]))), font=face, fill=235)
    for x in range(128, n, 256):
        for y in range(128, n, 256): d.line((x - 9, y, x + 9, y), fill=255); d.line((x, y - 9, x, y + 9), fill=255)
    return layer((255, 255, 255), np.maximum(a * .8, np.asarray(im, np.float32) / 255))
def salt():
    """The lines the last tides dried in, along the foot of a panel. Repeats to the side."""
    w, h = 1024, 160
    y = np.arange(h)[:, None]
    a = np.zeros((h, w), np.float32)
    for i, (at, most) in enumerate(((52, .55), (84, .75), (116, 1.0))):
        line = at + 26 * (noise(w, 1, 230, 30 + i, rough=1.4)[0] - .5) + 7 * (noise(w, 1, 22, 40 + i, rough=1.2)[0] - .5)
        far = y - line[None]
        a = np.maximum(a, most * (np.clip(1 - abs(far) / 1.5, 0, 1) * .9 + .30 * np.exp(-np.maximum(far, 0) / 16) * (far > 0)))
    a *= .45 + .55 * noise(w, h, 40, 50)
    a += smooth(noise(w, h, 2.4, 51, rough=1.1), .985, 1) * .8 * smooth(y / h, .3, .8)
    a *= smooth(1 - y / h, 0, .12)
    return layer((226, 236, 236), a)
def mist():
    w, h = 1024, 256
    y = np.arange(h)[:, None] / h
    a = noise(w, h, 260, 60, (1, 2.6)) ** 1.6 * smooth(y, 0, .45) * smooth(1 - y, 0, .5)
    return layer((214, 220, 222), a * .9)
def grille():                                      # the black intake bars of the cover, with depth
    p = Part(144, 96)
    for i in range(5):
        d = round_box(p.x, p.y, 2, 4 + i * 18.5, 142, 14.5 + i * 18.5, 3.5)
        p.a = np.maximum(p.a, .7 * np.clip(1 - np.maximum(disc(p.x * 0, p.y, 0, 15.6 + i * 18.5, 0), 0) / 1.4, 0, 1) * (p.x > 6) * (p.x < 138))
        p.rgb[p.a > 0] = np.where(p.rgb[p.a > 0].sum(-1, keepdims=True) == 0, 252, p.rgb[p.a > 0])
        p.paint(inside(d), (18, 21, 23))
        p.shade *= 1 - .6 * inside(d) * np.clip(1 - (p.y - 4 - i * 18.5) / 5, 0, 1)
    return p.lit(0)


PARTS = {f.__name__: f for f in (plate, chip, button, panel, strip, slot, tray, tag, bench, chit, frame, well, roundel, bolt, hose, hose_down, clamp, edge, glow, seam, wear, crack, salt, mist)}


def main():
    a = argparse.ArgumentParser()
    a.add_argument("--out", required=True)
    a.add_argument("--only", default="")
    a = a.parse_args()
    out = Path(a.out)
    todo = {k: f for k, f in PARTS.items()}
    todo["vents"] = grille
    todo["lamp_on"], todo["lamp_off"] = (lambda: lamp(True)), (lambda: lamp(False))
    todo["chart"] = lambda: chart(str(out.parent / "fonts" / "Barlow-Medium.ttf"))
    for name, f in todo.items():
        if not a.only or name in a.only.split(","): f().save(out / f"{name}.png")
    print(len(todo), "parts")


if __name__ == "__main__":
    main()
