"""The instruments along the top of a raid: the tide, the tab with the bearing, and the harbour's tide board.

    python3 hud_top.py --out ../../../games/wrackline/assets/ui/hud [--only top_tide]

Twice as large as at 1080 lines, like everything in hud.py. What moves or changes is drawn by the game (HudTop.cpp), which
also has the sizes and the scale of the board: a change here needs one there.
"""
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from fittings import S, Part, cut_box, inside, ramp, round_box, CERAMIC
from hud import INKS, make

FONTS = Path(__file__).resolve().parents[3] / "games/wrackline/assets/fonts"
LOW, HIGH = -9, 7          # metres on the board: the deepest channel and the highest wall


def screw(p, cx, cy, r, turn, colour=(156, 152, 142)):  # one slot, turned as somebody left it
    d = np.hypot(p.x - cx, p.y - cy) - r
    p.dark(np.hypot(p.x - cx - r * .1, p.y - cy - r * .3) - r, r * .8, .5)
    p.paint(inside(d), colour)
    p.z += r * .35 * np.sqrt(np.clip(1 - (np.maximum(d + r, 0) / r) ** 2, 0, 1)) * (d < 0)
    c, s = np.cos(turn), np.sin(turn)
    u, v = (p.x - cx) * c + (p.y - cy) * s, -(p.x - cx) * s + (p.y - cy) * c
    slot = np.maximum(abs(v) - r * .15, abs(u) - r * .82)
    p.paint(inside(slot), (52, 52, 50))
    p.z -= r * .3 * ramp(slot, r * .1)


def hung(x, y, x0, y0, x1, y1, top, bottom):             # a box with small cuts above and deep ones below
    a = cut_box(x, y, x0, y0, x1, y1, top)
    cx = (x0 + x1) / 2
    return np.maximum(a, (abs(x - cx) - (x1 - x0) / 2 + (y - y1) + bottom) * .7071)


def tide():                                              # 324 x 108 units
    w, h = 648, 216
    p = Part(w, h)
    d = hung(p.x, p.y, 0, 0, w, h, 10, 58)
    p.paint(inside(d), CERAMIC)
    p.raise_(d, 2.2, 3.0)
    p.shade *= 1 - .12 * np.clip(1 + d / 14, 0, 1) * (d < 0)
    g = hung(p.x, p.y, 34, 9, w - 34, h - 9, 12, 45)     # the window: the ceramic is its cheeks and a thin lip
    p.dark(g, 3, .5)
    p.z -= 3.2 * ramp(g, 2.2)
    p.paint(inside(g), INKS, .965)
    p.shade *= 1 - .45 * np.clip(1 + g / 13, 0, 1) * (g < 0)
    for x, t in ((17, .5), (w - 17, 2.1)):
        p.groove(np.maximum(abs(p.x - x) - 11, abs(abs(p.y - 74) - 38)), 1.0, .7)
        screw(p, x, 74, 8.2, t)
    return p.lit(.62, .05)


def tab():                                               # 80 x 25 units, narrower at its foot
    w, h = 160, 50
    p = Part(w, h)
    slant = (abs(p.x - w / 2) - w / 2 + 2 + p.y * .20) * .98
    d = np.maximum(np.maximum(slant, -p.y + .5), p.y - h + .5)
    p.paint(inside(d), CERAMIC)
    p.raise_(d, 2.0, 2.6)
    return p.lit(.6, .04)


def board():                                             # 42 x 144 units; the scale is 128 high and starts 8 from the top
    w, h = 84, 288
    p = Part(w, h)
    d = cut_box(p.x, p.y, 0, 0, w, h, 8)
    p.paint(inside(d), CERAMIC)
    p.raise_(d, 2.4, 3.0)
    step = (h - 32) / (HIGH - LOW)
    ink = (31, 35, 37)
    for m in range(LOW, HIGH):                           # each metre: one of blocks, one bare, as on a quay
        top, half = 16 + (HIGH - m - 1) * step, step / 2
        if (m - LOW) % 2 == 0:
            for a, b, x1 in ((0, 1, 26), (0, .27, 40), (.73, 1, 40)):
                p.paint(inside(np.maximum(np.maximum(6 - p.x, p.x - x1), np.maximum(top + a * step - p.y, p.y - top - b * step))), ink)
        else:
            p.paint(inside(np.maximum(np.maximum(28 - p.x, p.x - 40), np.maximum(top + half - 1.6 - p.y, p.y - top - half - 1.6))), ink)
    r = np.random.default_rng(5)                         # paint that has gone, and the green line the sea leaves
    for cell, most in ((5, .16), (23, .13)):
        n = Image.fromarray((r.random((h * S // cell // S + 3, w * S // cell // S + 3)) * 255).astype(np.uint8)).resize((w * S, h * S), Image.BICUBIC)
        p.shade *= 1 - most * np.clip(np.asarray(n, np.float32) / 255 * 1.6 - .8, 0, 1)
    low = np.clip((p.y - 150) / 130, 0, 1)[..., None] * .30
    p.rgb = p.rgb * (1 - low) + p.rgb * np.array((.78, .86, .76), np.float32) * low
    im = p.lit(.6, .03)
    f = ImageFont.truetype(str(FONTS / "RoutedGothic-Narrow.ttf"), 31)
    t = ImageDraw.Draw(im)
    for m in (5, 0, -5):
        s = str(m)
        y = 16 + (HIGH - m) * step
        t.text((62, y), s, font=f, fill=(*ink, 255), anchor="mm", stroke_width=1, stroke_fill=(*ink, 150))
    return im


PARTS = dict(top_tide=tide, top_tab=tab, top_board=board)

if __name__ == "__main__":
    make(PARTS, __doc__)
