"""The flat pictures of the menus: ceramic plate, graphite panel, slot, intake bars, fade, and the white signs.

    python3 plates.py --out ../../../games/wrackline/assets/ui

Only Pillow is needed. Everything is drawn four times as large and made smaller. Plates and panels are nine-slices:
the corners keep their size, see ItemUi.cpp for the borders. Signs are white and get their colour in the game.
"""
import argparse, math, random
from pathlib import Path
from PIL import Image, ImageChops, ImageDraw, ImageFilter

S = 4
CERAMIC, SEAM, RIVET = (222, 218, 209), (186, 181, 168), (170, 165, 153)


def chamfered(w, h, c, inset=0):
    i, c = inset, c - inset * .41
    return [(i + c, i), (w - i - c, i), (w - i, i + c), (w - i, h - i - c), (w - i - c, h - i), (i + c, h - i), (i, h - i - c), (i, i + c)]


def mask(size, points):
    m = Image.new("L", size, 0)
    ImageDraw.Draw(m).polygon(points, fill=255)
    return m


def grain(size, strength, seed=4):
    rng = random.Random(seed)
    n = Image.frombytes("L", size, bytes(rng.randrange(128 - strength, 128 + strength) for _ in range(size[0] * size[1])))
    return n


def ceramic(size, chamfer, rivets, slice_):
    """`slice_` is only where the seam runs; the middle has to stay plain, because it is stretched."""
    w, h = size * S, size * S
    c = chamfer * S
    shape = mask((w, h), chamfered(w, h, c))
    im = Image.new("RGB", (w, h), CERAMIC)
    d = ImageDraw.Draw(im)
    # Light from above: a pale upper edge, a dark lower one.
    e = 3 * S
    for i in range(e):
        t = 1 - i / e
        for k, colour in ((0, (250, 248, 242)), (1, (150, 145, 133))):
            mixed = tuple(round(a + (b - a) * t * (.8 if k == 0 else .75)) for a, b in zip(CERAMIC, colour))
            y = i if k == 0 else h - 1 - i
            p = chamfered(w, h, c, i)
            pts = [p[7], p[0], p[1], p[2]] if k == 0 else [p[3], p[4], p[5], p[6]]
            d.line(pts, fill=mixed, width=2)
            d.line([p[6], p[7]] if k == 0 else [p[2], p[3]], fill=mixed, width=2)
    if rivets:
        r = 5 * S
        at = 21 * S
        for x in (at, w - at):
            for y in (at, h - at):
                d.ellipse((x - r - S, y - r - S, x + r + S, y + r + S), fill=(196, 191, 179))
                d.ellipse((x - r, y - r, x + r, y + r), fill=RIVET)
                d.ellipse((x - r * .7, y - r * .85, x + r * .5, y + r * .2), fill=(205, 201, 190))
    im.putalpha(shape)
    return im.resize((size, size), Image.LANCZOS)


def panel(size, chamfer):
    w = size * S
    im = Image.new("RGBA", (w, w), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    c = chamfer * S
    d.polygon(chamfered(w, w, c), fill=(236, 233, 226, 46))              # a thin pale edge
    d.polygon(chamfered(w, w, c, 2 * S), fill=(17, 21, 23, 232))
    return im.resize((size, size), Image.LANCZOS)


def slot(size):
    # A shallow tray: darker at the top edge, a little light in the middle for the thing to stand on.
    w = size * S
    im = Image.new("RGBA", (w, w), (0, 0, 0, 0))
    shape = Image.new("L", (w, w), 0)
    ImageDraw.Draw(shape).rounded_rectangle((0, 0, w - 1, w - 1), 10 * S, fill=255)
    face = Image.new("L", (w, w), 34)
    glow = Image.new("L", (64, 64))
    glow.putdata([round(30 * max(0, 1 - math.hypot((x - 31.5) / 34, (y - 27) / 32)) ** 1.2) for y in range(64) for x in range(64)])
    face = ImageChops.add(face, glow.resize((w, w), Image.BICUBIC))
    im = Image.merge("RGBA", (face, face.point(lambda v: min(255, v + 3)), face.point(lambda v: min(255, v + 5)), shape))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((0, 0, w - 1, w - 1), 10 * S, outline=(92, 98, 100, 255), width=2 * S)
    return im.resize((size, size), Image.LANCZOS)


def vents():
    # The stacked black intake bars of the cover.
    w, h = 128 * S, 88 * S
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    for i in range(4):
        y = (6 + i * 21) * S
        d.rounded_rectangle((2 * S, y, w - 2 * S, y + 12 * S), 4 * S, fill=(22, 26, 28, 255))
        d.line((8 * S, y + 13 * S, w - 8 * S, y + 13 * S), fill=(250, 248, 242, 160), width=S)
    return im.resize((128, 88), Image.LANCZOS)


def fade():
    # Clear at the top or left, full at the other end.
    im = Image.new("RGBA", (4, 128))
    im.putdata([(255, 255, 255, round(255 * (y / 127) ** 1.5)) for y in range(128) for _ in range(4)])
    return im


def fade_side():
    im = Image.new("RGBA", (256, 4))
    im.putdata([(255, 255, 255, round(255 * (1 - x / 255) ** 1.3)) for _ in range(4) for x in range(256)])
    return im


# --- Signs --------------------------------------------------------------------------------------
# Each draws on a 100 x 100 field with a pen that takes field units.
class Pen:
    def __init__(self):
        self.k = 4 * S * .96
        self.im = Image.new("L", (96 * 4 * S // 1, 96 * 4 * S // 1), 0)
        self.d = ImageDraw.Draw(self.im)

    def p(self, pts): return [(x * self.k, y * self.k) for x, y in pts]

    def line(self, pts, w=7, on=255, closed=False):
        q = self.p(pts + ([pts[0]] if closed else []))
        self.d.line(q, fill=on, width=round(w * self.k), joint="curve")
        r = w * self.k / 2
        for x, y in q: self.d.ellipse((x - r, y - r, x + r, y + r), fill=on)

    def fill(self, pts, on=255): self.d.polygon(self.p(pts), fill=on)

    def box(self, x0, y0, x1, y1, r=0, on=255): self.d.rounded_rectangle(self.p([(x0, y0)])[0] + self.p([(x1, y1)])[0], r * self.k, fill=on)

    def ring(self, x, y, r, w=7, on=255): self.d.ellipse(self.p([(x - r, y - r)])[0] + self.p([(x + r, y + r)])[0], outline=on, width=round(w * self.k))

    def disc(self, x, y, r, on=255): self.d.ellipse(self.p([(x - r, y - r)])[0] + self.p([(x + r, y + r)])[0], fill=on)

    def arc(self, x, y, r, a, b, w=7, on=255):
        n = 40
        self.line([(x + r * math.cos(math.radians(a + (b - a) * i / n)), y + r * math.sin(math.radians(a + (b - a) * i / n))) for i in range(n + 1)], w, on)

    def wave(self, y, x0=10, x1=90, high=6, n=2.5, w=7):
        self.line([(x0 + (x1 - x0) * i / 60, y + high * math.sin(i / 60 * n * 2 * math.pi)) for i in range(61)], w)


SIGNS = {}
def sign(f):
    SIGNS[f.__name__.rstrip("_")] = f
    return f


@sign
def storage(p):                                  # a crate
    p.box(12, 26, 88, 84, 5); p.box(20, 34, 80, 76, 2, 0)
    p.line([(22, 74), (78, 36)], 7); p.box(8, 16, 92, 30, 4)
@sign
def trade(p):                                    # there and back
    p.line([(14, 34), (80, 34)], 9); p.line([(62, 16), (82, 34), (62, 52)], 9)
    p.line([(86, 68), (20, 68)], 9); p.line([(38, 50), (18, 68), (38, 86)], 9)
@sign
def contracts(p):                                # a sheet on a clip
    p.box(18, 16, 82, 92, 6); p.box(26, 24, 74, 84, 2, 0); p.box(36, 8, 64, 26, 4)
    for y in (42, 56, 70): p.line([(36, y), (64, y)], 6)
@sign
def workshops(p):                                # spanner
    p.line([(26, 78), (62, 42)], 15); p.disc(68, 34, 22); p.fill([(66, 34), (78, 4), (98, 24)], 0); p.disc(70, 32, 8, 0); p.disc(24, 80, 5, 0)
@sign
def build(p):                                    # a drawing with a part on it
    p.box(8, 16, 92, 84, 4); p.box(16, 24, 84, 76, 0, 0); p.ring(42, 50, 17, 6); p.disc(42, 50, 4)
    p.line([(68, 34), (68, 66)], 5); p.line([(62, 34), (74, 34)], 5); p.line([(62, 66), (74, 66)], 5)
@sign
def chits(p):                                    # stacked tokens
    for i, (x, y) in enumerate(((50, 74), (50, 56), (50, 38))):
        p.d.ellipse(p.p([(x - 36, y - 16)])[0] + p.p([(x + 36, y + 16)])[0], fill=0)
        p.d.ellipse(p.p([(x - 33, y - 13)])[0] + p.p([(x + 33, y + 13)])[0], fill=255)
    p.d.ellipse(p.p([(38, 33)])[0] + p.p([(62, 43)])[0], fill=0)
@sign
def morale(p):                                   # a pennant on the mast
    p.line([(24, 10), (24, 92)], 8); p.fill([(28, 14), (90, 30), (28, 52)])
@sign
def raids(p):                                    # the tide
    for y in (30, 52, 74): p.wave(y, w=8)
@sign
def raid(p):                                     # out over the water: an arrow on the waves
    p.line([(50, 58), (50, 14)], 9); p.line([(32, 32), (50, 12), (68, 32)], 9)
    p.wave(72, w=8); p.wave(90, w=6, high=4)
@sign
def staithe(p):                                  # the ferry on the beach
    p.fill([(6, 56), (94, 56), (82, 80), (20, 80)]); p.box(26, 36, 78, 52, 2); p.box(38, 18, 66, 34, 2)
    p.line([(70, 34), (70, 16)], 6); p.line([(6, 90), (94, 90)], 6)
@sign
def weight(p):
    p.fill([(24, 40), (76, 40), (90, 88), (10, 88)]); p.ring(50, 26, 15, 7)
@sign
def pack(p):
    p.box(20, 26, 80, 90, 10); p.arc(50, 26, 14, 180, 360, 7); p.box(30, 54, 70, 78, 4, 0); p.box(36, 60, 64, 72, 2); p.line([(20, 44), (80, 44)], 4, 0)
@sign
def kit(p):                                      # a vest
    p.fill([(22, 14), (36, 14), (42, 30), (58, 30), (64, 14), (78, 14), (84, 44), (84, 88), (16, 88), (16, 44)])
    p.line([(50, 32), (50, 88)], 4, 0); p.box(24, 58, 42, 76, 2, 0); p.box(58, 58, 76, 76, 2, 0); p.box(28, 62, 38, 72, 1); p.box(62, 62, 72, 72, 1)
@sign
def pouch(p):                                    # stays dry
    p.disc(50, 62, 28); p.fill([(50, 6), (25, 49), (75, 49)]); p.arc(50, 62, 17, 20, 80, 5, 0)
@sign
def case(p):
    p.box(8, 32, 92, 84, 6); p.line([(8, 56), (92, 56)], 5, 0); p.box(42, 48, 58, 64, 2, 0); p.box(46, 52, 54, 60, 1); p.line([(36, 30), (36, 18), (64, 18), (64, 30)], 7)
@sign
def all_(p):
    for x in (14, 54):
        for y in (14, 54): p.box(x, y, x + 32, y + 32, 4)
@sign
def guns(p):
    p.fill([(6, 34), (94, 34), (94, 46), (62, 46), (58, 58), (42, 58), (34, 84), (16, 84), (24, 50), (6, 50)]); p.line([(56, 34), (56, 24), (70, 24)], 5)
@sign
def gear(p):                                     # what you throw and patch with
    p.box(24, 34, 76, 90, 8); p.box(36, 18, 64, 34, 3); p.line([(66, 22), (84, 22), (84, 44)], 6); p.line([(24, 52), (76, 52)], 5, 0); p.line([(24, 72), (76, 72)], 5, 0)
@sign
def salvage(p):                                  # a cog
    for i in range(8):
        a = i * math.pi / 4
        p.line([(50 + 24 * math.cos(a), 50 + 24 * math.sin(a)), (50 + 38 * math.cos(a), 50 + 38 * math.sin(a))], 13)
    p.disc(50, 50, 31); p.disc(50, 50, 13, 0)
@sign
def goods(p):                                    # a tin
    p.box(22, 18, 78, 84, 4); p.d.ellipse(p.p([(22, 8)])[0] + p.p([(78, 28)])[0], fill=255); p.d.ellipse(p.p([(22, 74)])[0] + p.p([(78, 94)])[0], fill=255)
    p.d.ellipse(p.p([(30, 12)])[0] + p.p([(70, 24)])[0], fill=0); p.box(22, 40, 78, 66, 0, 0); p.box(22, 46, 78, 60, 0)
@sign
def papers(p):
    p.fill([(20, 8), (62, 8), (82, 28), (82, 92), (20, 92)]); p.fill([(60, 6), (60, 30), (84, 30)], 0); p.fill([(65, 13), (65, 25), (77, 25)])
    for y in (44, 58, 72): p.line([(33, y), (69, y)], 5, 0)
@sign
def out(p):                                      # through the door
    p.line([(48, 12), (16, 12), (16, 88), (48, 88)], 9); p.line([(38, 50), (84, 50)], 9); p.line([(66, 30), (86, 50), (66, 70)], 9)
@sign
def controls(p):
    p.box(6, 28, 94, 76, 22); p.line([(22, 52), (42, 52)], 7, 0); p.line([(32, 42), (32, 62)], 7, 0); p.disc(64, 58, 5, 0); p.disc(76, 46, 5, 0)
@sign
def settings(p):
    for y, x in ((22, 66), (50, 34), (78, 58)): p.line([(10, y), (90, y)], 7); p.disc(x, y, 13, 0); p.disc(x, y, 9)
@sign
def quit(p): p.arc(50, 54, 33, -58, 238, 9); p.line([(50, 10), (50, 48)], 9)
@sign
def play(p): p.fill([(26, 12), (86, 50), (26, 88)])
@sign
def restart(p): p.arc(50, 52, 32, -30, 260, 9); p.fill([(64, 14), (94, 20), (74, 46)])
@sign
def menu(p):
    for y in (24, 50, 76): p.line([(14, y), (86, y)], 10)
@sign
def course(p):                                   # over things
    p.line([(8, 88), (34, 88), (34, 64), (58, 64), (58, 40), (92, 40)], 9); p.arc(46, 40, 26, 190, 300, 6); p.fill([(54, 8), (72, 20), (54, 30)])
@sign
def firing(p): p.ring(50, 50, 40, 8); p.ring(50, 50, 22, 7); p.disc(50, 50, 8)
@sign
def machine(p):                                  # a machine's sensor and legs
    p.box(20, 20, 80, 56, 8); p.box(32, 32, 68, 42, 3, 0); p.line([(30, 56), (20, 74), (26, 92)], 8); p.line([(70, 56), (80, 74), (74, 92)], 8); p.line([(50, 20), (50, 6)], 6)
@sign
def show(p): 
    for x, y0 in ((16, 60), (42, 34), (68, 48)): p.box(x, y0, x + 18, 88, 3)
    p.line([(8, 94), (92, 94)], 6)
@sign
def clock(p): p.ring(50, 50, 40, 8); p.line([(50, 26), (50, 52), (68, 62)], 7)
@sign
def lock(p): p.box(18, 44, 82, 90, 7); p.arc(50, 44, 21, 180, 360, 9); p.disc(50, 64, 7, 0); p.line([(50, 64), (50, 76)], 5, 0)


def main():
    a = argparse.ArgumentParser()
    a.add_argument("--out", required=True)
    out = Path(a.parse_args().out)
    (out / "signs").mkdir(parents=True, exist_ok=True)
    ceramic(192, 26, True, 60).save(out / "plate.png")
    ceramic(96, 12, False, 20).save(out / "chip.png")
    panel(128, 26).save(out / "panel.png")
    slot(128).save(out / "slot.png")
    vents().save(out / "vents.png")
    fade().save(out / "fade.png")
    fade_side().save(out / "fade_side.png")
    for name, f in SIGNS.items():
        p = Pen()
        f(p)
        alpha = p.im.resize((96, 96), Image.LANCZOS)
        im = Image.new("RGBA", (96, 96), (255, 255, 255, 0))
        im.putalpha(alpha)
        im.save(out / "signs" / f"{name}.png")
    print(len(SIGNS), "signs")


if __name__ == "__main__":
    main()
