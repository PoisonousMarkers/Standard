"""What the display draws around the aim: signs for the machines, the wedge that says where you were hurt from, and the dark
that closes in from the edges.

    python3 hud_aim.py --out ../../../games/wrackline/assets/ui [--only signs/robot_lark,...]

White, for a tint in the game, unless it says otherwise. The signs show each machine from the side it is known by; they follow
the models in assets/models/stage-03 and leave out all that is lost at 40 pixels.
"""
import math
import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter
from fittings import Part, cut_box, inside, ramp
from hud import make, panel

S = 8


class Cut:
    """A sign of 128 x 96 field units: what is drawn, and lines cut out of it."""
    def __init__(self, w=128, h=96):
        self.w, self.h = w, h
        self.im = Image.new("L", (w * S, h * S), 0)
        self.d = ImageDraw.Draw(self.im)
    def q(self, pts): return [(x * S, y * S) for x, y in pts]
    def poly(self, *pts, on=255):
        self.d.polygon(self.q(pts), fill=on)
        return self
    def box(self, x0, y0, x1, y1, r=0, on=255):
        self.d.rounded_rectangle((x0 * S, y0 * S, x1 * S, y1 * S), r * S, fill=on)
        return self
    def disc(self, x, y, r, on=255):
        self.d.ellipse(((x - r) * S, (y - r) * S, (x + r) * S, (y + r) * S), fill=on)
        return self
    def oval(self, x, y, rx, ry, on=255):
        self.d.ellipse(((x - rx) * S, (y - ry) * S, (x + rx) * S, (y + ry) * S), fill=on)
        return self
    def bar(self, x0, y0, x1, y1, w, on=255):  # square ends
        n = math.hypot(x1 - x0, y1 - y0)
        ux, uy = -(y1 - y0) / n * w / 2, (x1 - x0) / n * w / 2
        return self.poly((x0 + ux, y0 + uy), (x1 + ux, y1 + uy), (x1 - ux, y1 - uy), (x0 - ux, y0 - uy), on=on)
    def wheel(self, x, y, r, gap=3.2):         # a tyre with a hub, cut free from what is behind it
        self.disc(x, y, r + gap, 0).disc(x, y, r).disc(x, y, r * .46, 0)
        return self.disc(x, y, r * .20)
    def done(self):
        a = self.im.resize((self.w, self.h), Image.BOX)
        white = Image.new("L", a.size, 255)
        return Image.merge("RGBA", (white, white, white, a))


def drover():   # high on four thin legs, a turret with a long gun
    c = Cut()
    c.bar(38, 50, 24, 60, 9).bar(24, 58, 24, 76, 8).bar(84, 50, 98, 60, 9).bar(98, 58, 98, 76, 8)
    c.poly((30, 36), (90, 36), (97, 43), (93, 55), (32, 55), (25, 46))
    c.box(38, 34.5, 86, 37, on=0)
    c.poly((44, 20), (72, 17), (80, 22), (80, 34), (42, 34), (39, 29)).box(80, 23, 122, 28.5).box(112, 21, 122, 30.5)
    c.box(53, 4, 56, 20).box(57, 9, 67, 17)
    return c.wheel(24, 78, 15).wheel(98, 78, 15).done()
def bulwark():  # long and low on six wheels
    c = Cut()
    for x in (24, 62, 100): c.bar(x + 8, 48, x, 66, 10)
    c.poly((8, 40), (22, 34), (106, 34), (116, 42), (112, 57), (12, 57), (6, 50))
    c.box(28, 32.5, 92, 35, on=0)
    c.poly((36, 20), (72, 17), (82, 21), (82, 33), (34, 33)).box(82, 22, 127, 28).box(116, 20, 127, 30)
    c.box(42, 6, 45, 20).box(38, 9, 49, 15)
    for x in (24, 62, 100): c.wheel(x, 77, 14.5)
    return c.done()
def lark():     # two wide ducts with walls, seen from a little under them, two fins and a camera
    c = Cut()
    c.poly((55, 32), (40, 14), (49, 11), (63, 28)).poly((73, 32), (88, 14), (79, 11), (65, 28))
    for x in (31, 97):
        c.oval(x, 43, 30.5, 12).box(x - 30.5, 34, x + 30.5, 43).oval(x, 34, 30.5, 10.5)
        c.oval(x, 34, 24, 6.4, 0).box(x - 24, 32.8, x + 24, 35.2).oval(x, 34, 5.5, 3.6)
        c.oval(x, 45.5, 33, 11.5, 0).oval(x, 43, 30.5, 11.6).box(x - 30.5, 34, x + 30.5, 43).oval(x, 34, 30.5, 10.5).oval(x, 34, 24, 6.4, 0).box(x - 24, 32.8, x + 24, 35.2).oval(x, 34, 5.5, 3.6)
    c.poly((52, 27), (76, 27), (81, 43), (74, 56), (54, 56), (47, 43), on=0)
    c.poly((55, 28), (73, 28), (78, 43), (72, 54), (56, 54), (50, 43))
    c.disc(64, 63, 12, 0).disc(64, 63, 9.5).disc(64, 63, 3.6, 0)
    c.bar(51, 50, 42, 78, 4.4).bar(77, 50, 86, 78, 4.4).box(34, 76, 48, 80.5, 2).box(80, 76, 94, 80.5, 2)
    return c.done()
def picker():   # small, all launcher
    c = Cut()
    c.poly((26, 24), (84, 24), (84, 50), (26, 50), (20, 44), (20, 30)).box(20, 35, 84, 37.5, on=0)
    c.box(86, 22, 104, 30.5).box(86, 33, 104, 41.5).box(86, 44, 104, 52)
    c.poly((14, 53), (88, 53), (96, 61), (88, 70), (18, 70), (10, 62))
    return c.wheel(27, 74, 16.5).wheel(83, 74, 16.5).done()
def locker():   # two boxes of rockets, tipped back
    c = Cut()
    a = math.radians(-24)
    at = lambda x, y: (62 + x * math.cos(a) - y * math.sin(a), 40 + x * math.sin(a) + y * math.cos(a))
    c.poly(at(-32, -24), at(20, -24), at(20, 24), at(-32, 24), at(-38, 18), at(-38, -18))
    for y in (-24, -7, 10): c.poly(at(23, y), at(34, y), at(34, y + 14), at(23, y + 14))
    c.poly(at(-26, -13), at(8, -13), at(8, -9.5), at(-26, -9.5), on=0)
    c.poly((12, 63), (110, 63), (114, 69), (108, 77), (18, 77), (10, 70), on=0)
    c.poly((14, 66), (110, 66), (114, 71), (106, 79), (20, 79), (10, 72))
    return c.wheel(32, 79, 14.5).wheel(92, 79, 14.5).done()
def gantry():   # legs, twelve metres of them
    c = Cut()
    for m in (1, -1):
        x = lambda v: 64 + m * v
        c.poly((x(8), 13), (x(35), 11), (x(41), 17), (x(39), 25), (x(8), 26))
        c.bar(x(37), 20, x(43), 50, 11).disc(x(37), 18, 8.6, 0).disc(x(37), 18, 6.6)
        c.bar(x(43), 52, x(44), 78, 8).disc(x(43.5), 51, 7.4, 0).disc(x(43.5), 51, 5.4)
        c.poly((x(35), 76), (x(53), 76), (x(55), 83), (x(33), 83)).disc(x(38.5), 88, 5.6).disc(x(50), 88, 5.6)
    c.box(54, 2, 74, 11).box(50, 9, 78, 27).box(47, 30, 81, 33)
    for i in (50, 60.5, 71): c.box(i, 35, i + 7, 52)
    return c.done()


# --- From where you were hurt -------------------------------------------------------------------
# A piece of a ring of radius 250, thicker in the middle, and a point under it that looks inward. 420 x 120, the middle of the
# ring is 290 under the upper edge. The game draws it at about .8.
def hurt(half, what):
    s = 4
    w, h = 420, 120
    y, x = np.mgrid[0:h * s, 0:w * s].astype(np.float32)
    x, y = (x + .5) / s - w / 2, 290 - (y + .5) / s
    r, a = np.hypot(x, y), np.degrees(np.arctan2(np.abs(x), y))
    inner = 250 - 10 - .35 * half * np.clip(1 - (a / half) ** 2, 0, 1)
    band = (r < 250) & (r > inner) & (a < half)
    tip = (np.abs(x) < 15 * (y - 210) / 17) & (y < 227)  # apart from it: which way it came
    cut = np.abs(np.abs(x) - .42 * 250 * math.sin(math.radians(half)) - .5 * (y - 236)) < (1.5 if half > 12 else 0)  # its armour is in three pieces
    shape = (band & ~cut) | tip
    if what == "fill": m = shape.astype(np.float32)
    else:
        im = Image.fromarray(np.pad(shape, 40 * s).astype(np.uint8) * 255)
        if what == "rim":  # what a round pen drawn along the inside of the edge covers
            out = Image.fromarray((~np.pad(shape, 40 * s)).astype(np.uint8) * 255)
            ring = Image.new("L", out.size, 0)
            for k in range(48):
                t = k / 48 * 2 * math.pi
                ring = ImageChops.lighter(ring, ImageChops.offset(out, round(3.4 * s * math.cos(t)), round(3.4 * s * math.sin(t))))
            m = (np.asarray(ring)[40 * s:-40 * s, 40 * s:-40 * s] > 127) & shape
            m = m.astype(np.float32)
        else: m = np.clip(np.asarray(im.filter(ImageFilter.GaussianBlur(3.4 * s)), np.float32)[40 * s:-40 * s, 40 * s:-40 * s] / 255 * 2.1, 0, 1)
    m = m.reshape(h, s, w, s).mean(axis=(1, 3))
    return Image.fromarray(np.dstack([np.full((h, w, 3), 255, np.uint8), (m * 255).round().astype(np.uint8)]), "RGBA")


# --- What a machine that knows of you is named with: a small armour plate, cut at two corners, border 40 ---
def tag_shape(p, i=0.0): return panel(p, i, i, 128 - i, 128 - i, (26 - i * .586, 8 - i * .586, 26 - i * .586, 8 - i * .586))
def tag():
    p = Part(128, 128)
    p.paint(inside(tag_shape(p)), (8, 10, 11), .97)
    p.paint(inside(tag_shape(p, 2.6)), (52, 58, 62), .97)
    p.z += 2.2 * ramp(tag_shape(p, 2.6), 3.0)
    p.paint(inside(tag_shape(p, 7.4)), (6, 8, 9), .97)
    p.paint(inside(tag_shape(p, 9.0)), (21, 25, 28), .95)
    return p.lit(.8, .04)
def dial():     # under what your hands are busy with: eight sides, 96 units wide in the game
    p = Part(192, 192)
    side = lambda i: cut_box(p.x, p.y, i, i, 192 - i, 192 - i, (192 - 2 * i) * .2929)
    p.paint(inside(side(1)), (8, 10, 11), .96)
    p.paint(inside(side(3.6)), (52, 58, 62), .96)
    p.z += 2.2 * ramp(side(3.6), 3.0)
    p.paint(inside(side(8)), (6, 8, 9), .96)
    p.paint(inside(side(9.6)), (17, 21, 23), .94)
    p.paint(inside(abs(side(30)) - .7), (52, 58, 62), .94)
    return p.lit(.8, .04)
def white(m): return Image.fromarray(np.dstack([np.full((*m.shape, 3), 255, np.uint8), (np.clip(m, 0, 1) * 255).round().astype(np.uint8)]), "RGBA")
def masked(draw):  # a mask made on a Part, for a tint
    p = Part(128, 128)
    p.paint(draw(p), (255, 255, 255), 1.0)
    return white(np.asarray(p.lit(0.0, 0.0))[..., 3].astype(np.float32) / 255)
def tag_line(): return masked(lambda p: inside(tag_shape(p, 2.4)) * (1 - inside(tag_shape(p, 6.4))))
def tag_full(): return masked(lambda p: inside(tag_shape(p, 2.4)))


def dart():     # a mark for a weak point: it points at the middle
    s, w, h = 8, 24, 48
    y, x = np.mgrid[0:h * s, 0:w * s].astype(np.float32)
    x, y = np.abs((x + .5) / s - w / 2), (y + .5) / s
    wide = np.where(y < 14, 1.5 + (y / 14) * 7.0, 8.5 * np.clip((h - 1 - y) / (h - 15), 0, 1) ** .9)
    m = (np.clip((wide - x) * s * .5 + .5, 0, 1) * (y > .5)).reshape(h, s, w, s).mean(axis=(1, 3))
    return Image.fromarray(np.dstack([np.full((h, w, 3), 255, np.uint8), (m * 255).round().astype(np.uint8)]), "RGBA")


def edge():     # over the whole picture: clear in the middle, full in the corners. Grain hides the steps
    w, h = 480, 270
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    x, y = np.abs((x + .5) / w * 2 - 1), np.abs((y + .5) / h * 2 - 1)
    d = (x ** 3.2 + y ** 3.2) ** (1 / 3.2)
    m = np.clip((d - .62) / .50, 0, 1)
    m = m * m * (3 - 2 * m)
    m = np.clip(m * 255 + np.random.default_rng(3).random((h, w)) - .5, 0, 255)
    return Image.fromarray(np.dstack([np.full((h, w, 3), 255, np.uint8), m.round().astype(np.uint8)]), "RGBA")


PARTS = {f"signs/robot_{f.__name__}": f for f in (drover, bulwark, lark, picker, locker, gantry)}
for name, half in dict(small=9, medium=15, large=23).items():
    for what in ("fill", "rim", "dark"): PARTS[f"hud/aim_hurt_{name}_{what}"] = lambda h=half, k=what: hurt(h, k)
PARTS |= {"hud/aim_dart": dart, "hud/aim_edge": edge, "hud/aim_tag": tag, "hud/aim_dial": dial, "hud/aim_tag_line": tag_line, "hud/aim_tag_full": tag_full}

if __name__ == "__main__":
    make(PARTS, __doc__)
