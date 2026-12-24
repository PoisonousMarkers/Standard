"""The instruments along the top of a raid: the clock, the compass, the shell plates at the edges, and the mount a map puts its own
instrument in. The Flats' own is the harbour's tide board.

    python3 hud_top.py --out ../../../games/wrackline/assets/ui/hud [--only top_clock]

Twice as large as at 1080 lines, like everything in hud.py. What moves or changes is drawn by the game (HudTop.cpp and
HudTide.cpp), which also have the sizes and the scale of the board: a change here needs one there.
"""
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from fittings import Part, cut_box, inside, ramp, CERAMIC
from hud import DEEP, INKS, fastener, gap, make, recess, slab, slot, vents

FONTS = Path(__file__).resolve().parents[3] / "games/wrackline/assets/fonts"
LOW, HIGH = -9, 7          # metres on the board: the deepest channel and the highest wall


def cuts(p, x0, y0, x1, y1, tl=0, tr=0, br=0, bl=0):      # a box with another chamfer at each corner
    x, y = p.x, p.y
    d = np.maximum(np.maximum(x0 - x, x - x1), np.maximum(y0 - y, y - y1))
    for a, b, c in ((x - x0, y - y0, tl), (x1 - x, y - y0, tr), (x1 - x, y1 - y, br), (x - x0, y1 - y, bl)):
        if c: d = np.maximum(d, (c - a - b) * .7071)
    return d


def shell(p, d, facet=3.4, high=2.8):                     # a ceramic plate on whatever is under it
    p.dark(d, 5, .6)
    p.z *= 1 - inside(d)
    p.shade += (1 - p.shade) * inside(d)
    slab(p, d, CERAMIC, 1.0, facet, high)


def clock():                                             # 320 x 96 units: a window between two shells
    w, h = 640, 192
    p = Part(w, h)
    core = cuts(p, 24, 0, w - 24, h, 8, 8, 36, 36)       # graphite, seen above and below the window
    slab(p, core, (58, 65, 69), .98, 3.0, 2.2)
    g = cuts(p, 54, 7, w - 54, h - 8, 8, 8, 27, 27)
    p.paint(inside(g - 2.2), DEEP, .98)
    p.z -= 3.0 * ramp(g - 2.2, 2.2)
    p.paint(inside(g), INKS, .94)
    p.shade *= 1 - .40 * np.clip(1 + g / 12, 0, 1) * (g < 0) * np.clip(1.6 - p.y / 40, 0, 1)
    for m in (0, 1):                                     # the shells, one the other's mirror
        x = p.x
        if m: p.x = w - x
        s = cuts(p, 0, 0, 52, h, 22, 5, 8, 32)
        shell(p, s, 3.6, 3.0)
        step = np.maximum(np.maximum(abs(p.y - 126) - .8, p.x - 54), -p.x)   # two plates, one over the other
        gap(p, np.where(s < 0, step, 99), 2.4)
        vents(p, 13, 60, 40, 96, 3, 5.2)
        fastener(p, 31, 150, 6.0)
        p.x = x
    return p.lit(.64, .05)


def octagon(rim=0.0):                                    # 40 x 40 units, white: the game gives it its colour. A sign lies on it
    n, s = 80, 4
    y, x = (np.mgrid[0:n * s, 0:n * s] + .5) / s - n / 2
    d = np.maximum(np.maximum(abs(x), abs(y)), (abs(x) + abs(y)) * .7071) - 37.5
    a = np.clip(.5 - d * s, 0, 1)
    if rim: a *= np.clip(.5 + (d + rim) * s, 0, 1)
    a = a.reshape(n, s, n, s).mean(axis=(1, 3))
    return Image.fromarray(np.dstack([np.full((n, n, 3), 255, np.uint8), (a * 255).round().astype(np.uint8)]), "RGBA")


def tab():                                               # 84 x 27 units: the plate the bearing is on
    w, h = 168, 54
    p = Part(w, h)
    d = cuts(p, 0, 0, w, h, 0, 0, 17, 17)
    p.paint(inside(d), DEEP, 1.0)
    slab(p, cuts(p, 4, -6, w - 4, h - 4, 0, 0, 15, 15), CERAMIC, 1.0, 3.2, 2.4)
    return p.lit(.6, .04)


def tape():                                              # 100 x 50 units: ends of 44, between them it is stretched
    w, h = 200, 100
    p = Part(w, h)
    d = cuts(p, 22, 0, w - 22, h, 0, 0, 0, 0)
    p.paint(inside(d), (58, 65, 69), .97)
    p.raise_(np.maximum(-p.y, p.y - h), 2.0, 2.4)
    f = np.maximum(3.4 - p.y, p.y - h + 3.4)
    p.paint(inside(f) * (d < 0), INKS, .93)
    p.shade *= 1 - .4 * np.clip(1 - (p.y - 3.4) / 8, 0, 1) * (f < 0)
    for m in (0, 1):
        x = p.x
        if m: p.x = w - x
        s = cuts(p, 0, 0, 30, h, 17, 4, 4, 17)
        shell(p, s, 3.2, 2.6)
        slot(p, 12, 28, 18, h - 28, 2)
        p.x = x
    return p.lit(.64, .05)


def spine(mirror):                                       # 16 x 80 units: ends of 36, between them it is stretched
    w, h = 32, 160
    p = Part(w, h)
    if mirror: p.x = w - p.x
    s = cuts(p, 0, 0, w, h, 15, 4, 4, 15)
    slab(p, s, CERAMIC, 1.0, 3.2, 2.6)
    fastener(p, 17, 24, 4.8)
    slot(p, 13, h - 58, 20, h - 18, 2.4)
    if mirror: p.x = w - p.x
    return p.lit(.62, .04)


def mount():                                             # 58 x 150 units; the pocket for the instrument: 40 x 116 at (9, 17)
    w, h = 116, 300
    p = Part(w, h)
    slab(p, cuts(p, 4, 8, w - 4, h - 8, 10, 10, 10, 10), (58, 65, 69), 1.0, 3.0, 2.4)
    well = np.maximum(abs(p.x - w / 2) - 43, abs(p.y - h / 2) - 119)
    p.z -= 3 * ramp(well, 2)
    p.paint(inside(well), DEEP)
    for m in (0, 1):                                     # it is held above and below
        y = p.y
        if m: p.y = h - y
        s = cuts(p, 0, 0, w, 31, 16, 16, 7, 7)
        shell(p, s)
        for x in (24, w - 24): fastener(p, x, 16, 5.2)
        if not m: slot(p, 44, 12.5, w - 44, 19.5, 2.4)
        p.y = y
    return p.lit(.64, .05)


def board():                                             # 40 x 116 units; the scale is 104 high and starts 6 from the top
    w, h = 80, 232
    p = Part(w, h)
    d = cut_box(p.x, p.y, 0, 0, w, h, 3)
    p.paint(inside(d), (214, 212, 204))
    p.raise_(d, 1.6, 2.0)
    step = (h - 24) / (HIGH - LOW)
    ink = (27, 31, 33)
    box = lambda x0, y0, x1, y1: np.maximum(np.maximum(x0 - p.x, p.x - x1), np.maximum(y0 - p.y, p.y - y1))
    for m in range(LOW, HIGH):                           # a block for every other metre, as on a quay
        top = 12 + (HIGH - m - 1) * step
        if (m - LOW) % 2 == 0: p.paint(inside(box(8, top, 22, top + step)), ink)
        if m % 5 == 0: p.paint(inside(box(22, top + step - 1.6, 34, top + step + 1.6)), ink)
    im = p.lit(.6, .03)
    f = ImageFont.truetype(str(FONTS / "RoutedGothic-Narrow.ttf"), 35)
    t = ImageDraw.Draw(im)
    for m in (5, 0, -5):
        t.text((57, 12 + (HIGH - m) * step), str(m), font=f, fill=(*ink, 255), anchor="mm", stroke_width=1, stroke_fill=(*ink, 210))
    return im


PARTS = dict(top_clock=clock, top_tab=tab, top_tape=tape, top_spine_l=lambda: spine(False), top_spine_r=lambda: spine(True), top_mount=mount, top_board=board,
             top_badge=octagon, top_badge_rim=lambda: octagon(5.0))

if __name__ == "__main__":
    make(PARTS, __doc__)
