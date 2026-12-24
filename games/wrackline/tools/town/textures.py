"""The pictures of High Staithe: python textures.py [name ...]    (NumPy and Pillow; the noise is that of tools/env)

Shell, graphite and cloth, against the wet concrete of the Flats. Everything repeats in both directions. `signs` is the one
picture that does not: a sheet of lit boards, notices and dials, cut up by SIGNS below.
"""
from pathlib import Path
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = Path(__file__).resolve()
sys.path.insert(0, str(HERE.parents[1] / "env"))
import textures as env  # noqa: E402
from textures import Canvas, mix, sat, smooth  # noqa: E402

env.OUT = OUT = HERE.parents[2] / "assets/textures/town"
FONTS = HERE.parents[2] / "assets/fonts"
rgb = lambda h: np.array([int(h[i:i + 2], 16) for i in (1, 3, 5)], "f4") / 255


def plate(name, seed, body, dark, rust, plank=(4.0, 1.3333), low=None):
    """Ship's steel: welded plates that have buckled a little between the frames, many coats of paint, rust at the seams."""
    c = Canvas(seed, 1024, 1024, 4, 4)
    v = c.z / plank[1]; row = np.floor(v).astype(int)
    dv = np.minimum(v % 1, 1 - v % 1) * plank[1]
    u = (c.x + (row % 2) * plank[0] / 2) / plank[0]
    du = np.minimum(u % 1, 1 - u % 1) * plank[0]
    weld = np.maximum(np.exp(-(dv / .010) ** 2), np.exp(-(du / .010) ** 2))
    buckle = np.sin(c.x / .6667 * np.pi) ** 2 * np.sin(v * np.pi) ** 2
    blot, fine = c.noise(1.2), c.noise(.05, 1, 1.2)
    col = mix(rgb(dark), rgb(body), sat(.62 + .14 * blot + .05 * fine + .12 * buckle))
    run = c.runs([.02, 1.35, 2.69], .55, .06, .52)
    chip = smooth(c.noise(.10, 1, 1.1) + 1.2 * weld + .5 * run, 2.35, 2.75)
    col = mix(col, rgb(rust) * .95, run * .42)
    rusty = mix(rgb("#3d2317"), rgb(rust), sat(.5 + .3 * fine))
    col = col * (1 - chip[..., None]) + rusty * chip[..., None]
    grime = sat(c.noise(1.6, .5) * .35)
    col = col * (1 - .20 * grime[..., None])
    env.save(name, col, c.normal(.0035 * weld + .010 * buckle + .00025 * fine - .0010 * chip), sat(.46 + .30 * chip + .10 * grime + .03 * fine), .35 * chip)


def shell():
    """The machines' ceramic: pale, dense, worn to grey where things touch it, dirt in what the hand does not reach."""
    c = Canvas(91, 1024, 1024, 2, 2); blot, fine = c.noise(.9), c.noise(.02, 1, .9)
    col = mix(rgb("#cbc7bb"), rgb("#dfdcd3"), sat(.55 + .16 * blot + .05 * fine))
    scratch = np.zeros((c.h, c.w), "f4"); im = Image.new("L", (c.w, c.h)); d = ImageDraw.Draw(im)
    for _ in range(90):
        x, y, a, l = c.rng.uniform(0, c.w), c.rng.uniform(0, c.h), c.rng.normal(0, .5), c.rng.uniform(15, 130)
        for ox in (-c.w, 0, c.w):
            for oy in (-c.h, 0, c.h): d.line((x + ox, y + oy, x + ox + l * np.cos(a), y + oy + l * np.sin(a)), fill=int(c.rng.uniform(60, 190)), width=1)
    scratch = np.asarray(im, "f4") / 255; chip = smooth(c.noise(.05, 1, 1.0) + .5 * blot, 3.0, 3.3); grime = sat(c.noise(.7, .35) * .5) ; run = c.runs([.4, 1.4], .5, .03, .5)
    col = mix(col, rgb("#8f8f8a"), sat(scratch * .5 + chip * .8)); col = mix(col, rgb("#8a8375"), sat(grime * .22 + run * .22))
    env.save("shell", col, c.normal(-.0007 * chip - .0002 * scratch + .0002 * blot + .00005 * fine), sat(.42 + .05 * blot + .2 * grime + .2 * chip))


def graphite():
    """The frame under the shell: a dark, dense composite, a little polished on the edges by use."""
    c = Canvas(93, 512, 512, 1, 1); blot, fine = c.noise(.5), c.noise(.012, 1, .7)
    env.save("graphite", mix(rgb("#25292b"), rgb("#3b4043"), sat(.45 + .05 * blot + .10 * fine)), c.normal(.00025 * fine + .0004 * blot), sat(.56 + .05 * blot + .04 * fine), .25)


def deck():
    """The car deck: dark tiles laid over the ship's plates, finely grooved; pale where feet go; some still have the ferry's green."""
    c = Canvas(31, 1024, 1024, 4, 4); blot, fine = c.noise(1.4), c.noise(.03, 1, 1.0)
    ix, iz = np.floor(c.x), np.floor(c.z / 2); u, v = c.x % 1, c.z % 2; edge = np.minimum(np.minimum(u, 1 - u), np.minimum(v, 2 - v)); corner = np.minimum(u, 1 - u) + np.minimum(v, 2 - v)
    seam = 1 - smooth(np.minimum(edge, (corner - .09) * .7071), .006, .012); who = c.rng.random((2, 4)).astype("f4")[(iz.astype(int) % 2), (ix.astype(int) % 4)]
    inner = smooth(edge, .10, .105) * smooth(corner, .26, .27); groove = inner * (np.abs(((c.x + (who > .5) * (c.z - c.x)) / .05) % 1 - .5) < .10)
    worn = smooth(blot * .6 + .3 * fine, .6, 1.9); col = mix(rgb("#565a59"), rgb("#6b6e6b"), sat(.5 + .5 * (who - .5) + .12 * blot + .06 * fine))
    col = mix(col, rgb("#4b6a5c"), (who > .82) * .6 * (1 - worn)); col = mix(col, rgb("#8f918b"), worn * .45); col = mix(col, rgb("#6d675a"), sat(.25 + .35 * c.noise(.9)) * .22)
    col = col * (1 - .75 * seam - .35 * groove)[..., None]
    env.save("deck", col, c.normal(-.004 * seam - .0012 * groove + .0002 * fine), sat(.50 - .10 * worn + .25 * seam + .06 * blot), .15 * worn)


def cloth():
    """Plain and pale: whatever is made of it gives the colour."""
    c = Canvas(51, 512, 512, .5, .5)
    v = .80 + .045 * c.noise(.006, 1, .7) + .035 * c.noise(.12) - .05 * sat(c.noise(.2))
    env.save("cloth", sat(np.repeat(v[..., None], 3, -1)), c.normal(.00035 * c.noise(.005, 1, .6) + .0016 * c.noise(.10, 2, 2.2)), sat(.88 + .02 * c.noise(.05)))


# --- The sheet of signs: name, place in 2048 x 2048 pixels ---
SIGNS = {
    "breaker": (0, 0, 1024, 192), "gunsmith": (1024, 0, 1024, 192), "chandler": (0, 192, 1024, 192), "storage": (1024, 192, 1024, 192),
    "gun_bench": (0, 384, 768, 160), "net_loft": (768, 384, 640, 160), "winch_room": (1408, 384, 640, 160),
    "radio_room": (0, 544, 768, 160), "boathouse": (768, 544, 640, 160), "notices": (1408, 544, 640, 160),
    "staithe": (0, 704, 2048, 288),
    "paper0": (0, 992, 256, 352), "paper1": (256, 992, 256, 352), "paper2": (512, 992, 256, 352), "paper3": (768, 992, 256, 352),
    "chart": (1024, 992, 640, 448), "tides": (1664, 992, 384, 448), "prices": (0, 1344, 384, 512),
    "dial": (384, 1344, 256, 256), "map": (1024, 1440, 640, 448), "ways_out": (1664, 1440, 384, 256), "flags": (384, 1600, 640, 256),
    "fitting": (0, 1864, 768, 160),
}
WORDS = dict(breaker="Breaker's yard", gunsmith="Gunsmith", chandler="Ship's chandler", storage="Stores", gun_bench="Gun bench", net_loft="Net loft",
             winch_room="Winch room", radio_room="Radio room", boathouse="Boathouse", notices="Wanted", staithe="HIGH STAITHE", ways_out="To the flats", fitting="Fitting stand")


def signs():
    S = 2048
    c = Canvas(71, S, S, 4, 4)
    im = Image.new("RGB", (S, S), "#0d1215"); d = ImageDraw.Draw(im)
    bold = lambda s: ImageFont.truetype(str(FONTS / "Jost-SemiBold.ttf"), s)
    thin = lambda s: ImageFont.truetype(str(FONTS / "Barlow-Medium.ttf"), s)
    ink, cream, green, dark = "#e9eef0", "#e9eef0", "#7fb3a0", "#0d1215"
    rng = np.random.default_rng(5)
    for name, text in WORDS.items():
        x, y, w, h = SIGNS[name]
        back, front = ("#d9d6cc", "#23282a") if name == "staithe" else (dark, cream)
        d.rectangle((x, y, x + w - 1, y + h - 1), fill=back)
        for k in range(3): d.line((x + 34 + k * 13, y + h - 30, x + 44 + k * 13, y + h - 58), fill=front, width=5)      # the three slits all their plates have
        d.line((x + 90, y + h - 32, x + w - 34, y + h - 32), fill="#5b6468", width=3)
        size = int(h * .60)
        while bold(size).getlength(text) > w * .72: size -= 2
        d.text((x + w / 2, y + h * .49), text, font=bold(size), fill=front, anchor="mm")
    for i in range(4):
        x, y, w, h = SIGNS[f"paper{i}"]
        d.rectangle((x, y, x + w, y + h), fill=dark)
        d.text((x + 24, y + 22), ["Wanted", "Lost", "Work", "Thanks"][i], font=bold(48), fill=ink)
        for k in range(8 - i):
            d.line((x + 26, y + 104 + 26 * k, x + int(rng.uniform(150, 230)), y + 104 + 26 * k + rng.uniform(-2, 2)), fill="#9aa4a8", width=5)
        if i % 2 == 0: d.rectangle((x + 140, y + 250, x + 226, y + 326), outline="#9aa4a8", width=5)
    x, y, w, h = SIGNS["chart"]                                     # the coming tides, as somebody drew them
    d.rectangle((x, y, x + w, y + h), fill=dark)
    for k in range(9): d.line((x + 40 + k * 70, y + 30, x + 40 + k * 70, y + h - 30), fill="#2c3438", width=2)
    t = np.linspace(0, 1, 200); d.line([(x + 40 + 560 * a, y + h / 2 - 130 * np.sin(a * 14) * (1 - .3 * a)) for a in t], fill=green, width=9)
    d.line((x + 40, y + h / 2, x + 600, y + h / 2), fill=ink, width=4)
    x, y, w, h = SIGNS["tides"]; d.rectangle((x, y, x + w, y + h), fill=dark)
    d.text((x + 30, y + 20), "Tides", font=bold(60), fill=cream)
    for k, line in enumerate(["low    06 12", "high   12 31", "low    18 44", "high   00 58", "wind   west"]): d.text((x + 30, y + 110 + 62 * k), line, font=thin(46), fill="#b9c3c7")
    x, y, w, h = SIGNS["prices"]; d.rectangle((x, y, x + w, y + h), fill=dark)
    d.text((x + 30, y + 22), "We buy", font=bold(58), fill=cream)
    for k, line in enumerate(["bolts", "wiring", "cable", "shell plate", "cores"]):
        d.text((x + 30, y + 116 + 74 * k), line, font=thin(50), fill="#b9c3c7"); d.line((x + 290, y + 150 + 74 * k, x + 350, y + 150 + 74 * k), fill="#b9c3c7", width=5)
    x, y, w, h = SIGNS["dial"]; d.rectangle((x, y, x + w, y + h), fill=dark); d.ellipse((x + 14, y + 14, x + w - 14, y + h - 14), fill="#141b1f", outline=ink, width=6)
    for k in range(11):
        a = np.radians(210 - k * 24); q = lambda r: (x + w / 2 + r * np.cos(a), y + h / 2 - r * np.sin(a)); d.line((q(84), q(102)), fill=ink, width=6)
    d.line((x + w / 2, y + h / 2, x + w / 2 + 62, y + h / 2 - 58), fill="#7fc4ee", width=9)
    x, y, w, h = SIGNS["map"]; d.rectangle((x, y, x + w, y + h), fill=dark)
    for k in range(6): d.line([(x + 30 + a * 580, y + 60 + k * 62 + 22 * np.sin(a * 9 + k) + 14 * np.sin(a * 23 + 2 * k)) for a in t], fill="#3c474c", width=4)
    for k in range(7): px, py = x + rng.uniform(70, 570), y + rng.uniform(60, 390); d.rectangle((px, py, px + 34, py + 24), outline=ink, width=5)
    d.line([(x + 320, y + h - 30), (x + 290, y + 300), (x + 400, y + 210), (x + 360, y + 70)], fill="#7fc4ee", width=6)
    x, y, w, h = SIGNS["flags"]
    for k, a in enumerate(["#2c5746", "#d8cfb8", "#4a6f86", "#8f9a8c", "#b39c70"]): d.rectangle((x + k * 128, y, x + k * 128 + 127, y + h), fill=a)
    im = im.filter(ImageFilter.GaussianBlur(.8))
    a = np.asarray(im, "f4") / 255
    fine, blot = c.noise(.03, 1, 1.0), c.noise(.5)
    a = a * (1 - .05 * sat(blot * .5))[..., None]; lit = smooth(a.max(-1), .30, .75); y0, h0 = SIGNS["staithe"][1], SIGNS["staithe"][3]; lit[y0:y0 + h0] = 0
    plate_ = np.zeros((S, S), "f4"); plate_[y0:y0 + h0] = 1
    env.save("signs", a, c.normal(.0001 * fine), sat(.12 + .03 * fine + .36 * plate_))
    Image.fromarray((sat(a * lit[..., None]) * 255).astype("u1")).save(OUT / "signs_e.jpg", quality=92)


ALL = dict(hull_green=lambda: plate("hull_green", 42, "#33403c", "#262f2d", "#5a4638"), shell=shell, graphite=graphite, deck=deck, cloth=cloth, signs=signs)
if __name__ == "__main__":
    for k in sys.argv[1:] or ALL: ALL[k]()
