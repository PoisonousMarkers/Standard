"""The pictures of High Staithe: python textures.py [name ...]    (NumPy and Pillow; the noise is that of tools/env)

Wood, paint and cloth, against the wet concrete of the Flats. Everything repeats in both directions. `signs` is the one
picture that does not: a sheet of painted boards, papers and dials, cut up by SIGNS below.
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


def boards(c, n, gap=.006):
    """n upright boards across: which one (a random number each), and how deep the joint between them is."""
    u = c.x / c.width * n
    i = np.floor(u).astype(int) % n
    d = np.minimum(u % 1, 1 - u % 1) * c.width / n
    who = c.rng.random(n).astype("f4")[i]
    return np.broadcast_to(who, (c.h, c.w)), np.broadcast_to(1 - smooth(d, gap * .4, gap), (c.h, c.w))


def grain(c, who, n):
    """Fibres along the board, and the wider bands of the year rings; every board has its own."""
    fine = np.zeros((c.h, c.w), "f4"); wide = np.zeros((c.h, c.w), "f4")
    a, b = c.noise(.10, .07, 1.1), c.noise(.6, .11, 1.7)
    step = c.w // n
    for i in range(n):
        s, v = slice(i * step, (i + 1) * step), int(c.rng.integers(c.h))
        fine[:, s], wide[:, s] = np.roll(a[:, s], v, 0), np.roll(b[:, s], v // 2, 0)
    return fine, wide


def nails(c, n, rows):
    x = np.repeat((np.arange(n) + .5) * c.width / n, 2) + np.tile([-.055, .055], n)
    return c.dots(np.tile(x, len(rows)), np.repeat(rows, 2 * n), np.full(2 * n * len(rows), .0065))[0]


def wood():
    c = Canvas(11, 1024, 1024, 2, 2); n = 8
    who, joint = boards(c, n); fine, wide = grain(c, who, n)
    t = sat(.45 + .16 * wide + .10 * fine + .45 * (who - .5))
    col = mix(rgb("#4a2f1d"), rgb("#8a6040"), t)
    worn = sat(c.noise(.6) * .35 + .1) * sat(.5 + fine * .3)
    col = mix(col, rgb("#a58058"), worn * .45)
    k = sat(nails(c, n, [.18, 1.18]) * 3)
    col = mix(col, rgb("#2a2422"), k); col = col * (1 - .78 * joint[..., None]); col *= (1 - .18 * sat(c.noise(.9)))[..., None]
    h = -.006 * joint + .0006 * fine + .0008 * wide + .0012 * k + .0025 * (who - .5)
    env.save("wood", col, c.normal(h), sat(.72 - .06 * fine + .1 * joint))


def paint(name, seed, body, dark, bare, much, n=8):
    """Boards somebody painted, years ago."""
    c = Canvas(seed, 1024, 1024, 2, 2)
    who, joint = boards(c, n); fine, wide = grain(c, who, n)
    col = mix(rgb(dark), rgb(body), sat(.55 + .22 * (who - .5) * 2 + .10 * wide + .08 * fine + .12 * c.noise(1.0)))
    off = smooth(c.noise(.5, .35, 1.2) * .6 + fine * .55 + .8 * joint, 2.1 - much, 2.4 - much)
    woodc = mix(rgb("#5b412c"), rgb(bare), sat(.5 + .2 * fine + .2 * wide))
    k = sat(nails(c, n, [.32, 1.32]) * 3)
    col = col * (1 - off[..., None]) + woodc * off[..., None]
    col = mix(col, rgb("#33302c"), k * .8); col = col * (1 - .72 * joint[..., None])
    env.save(name, col, c.normal(-.006 * joint + .0005 * fine * (.4 + off) - .0008 * off + .001 * k + .002 * (who - .5)), sat(.62 + .2 * off - .03 * fine))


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


def deck():
    """The car deck: green paint worn to steel where wheels, then feet, went; raised studs; lashing pots."""
    c = Canvas(31, 1024, 1024, 4, 4)
    blot, fine = c.noise(1.4), c.noise(.04, 1, 1.1)
    p = .125
    ix, iz = np.floor(c.x / p), np.floor(c.z / p)
    a = np.where((ix + iz) % 2 == 0, 1, -1)
    x, z = c.x % p - p / 2, c.z % p - p / 2
    s, t = (x + a * z) * .7071, (x - a * z) * .7071
    stud = sat(1.25 - np.sqrt((s / .034) ** 2 + (t / .010) ** 2)) ** .6
    seam = np.maximum(np.exp(-((np.minimum(c.z % 2, 2 - c.z % 2)) / .010) ** 2), np.exp(-((np.minimum(c.x % 4, 4 - c.x % 4)) / .010) ** 2))
    worn = smooth(blot * .55 + .35 * fine + .9 * stud, 1.0, 1.7)
    col = mix(rgb("#20302b"), rgb("#36493f"), sat(.5 + .18 * blot + .08 * fine))
    steel = mix(rgb("#4b4742"), rgb("#7d7970"), sat(.5 + .25 * fine))
    rust = smooth(c.noise(.35) + .8 * seam, 1.3, 2.2)
    col = col * (1 - worn[..., None]) + steel * worn[..., None]
    col = mix(col, rgb("#5a3a28"), rust * .6)
    dust = sat(.35 + .35 * c.noise(.9)) * (1 - stud)
    col = mix(col, rgb("#6d675a"), dust * .30)
    env.save("deck", col, c.normal(.0022 * stud + .003 * seam + .0002 * fine), sat(.55 - .16 * worn + .22 * dust + .15 * rust), .7 * worn * (1 - rust))


def weave(c, size=.004):
    k = 2 * np.pi / size
    return (np.sin(c.x * k) * np.sin(c.z * k)).astype("f4")


def canvas(name, seed, stripes):
    """Sailcloth for awnings and curtains; the stripes run down."""
    c = Canvas(seed, 512, 1024, 1, 2)
    cream, green = rgb("#cfc5ab"), rgb(stripes)
    u = c.x % .5
    edge = smooth(u, .118, .124) * (1 - smooth(u, .376, .382))
    col = mix(cream, green, np.broadcast_to(edge, (c.h, c.w)))
    col = col * (1 + .05 * c.noise(.05, .4)[..., None]) * (1 - .22 * sat(c.noise(1.0, .5) * .5)[..., None])
    col = mix(col, rgb("#6b604a"), c.runs([1.95], .5, .05, .4) * .35)
    fold = c.noise(1.5, .16, 2.2)
    env.save(name, col, c.normal(.0035 * fold + .00015 * c.noise(.008, 1, .6)), sat(.86 + .03 * c.noise(.1)))


def cloth():
    """Plain and pale: whatever is made of it gives the colour."""
    c = Canvas(51, 512, 512, .5, .5)
    v = .80 + .045 * c.noise(.006, 1, .7) + .035 * c.noise(.12) - .05 * sat(c.noise(.2))
    env.save("cloth", sat(np.repeat(v[..., None], 3, -1)), c.normal(.00035 * c.noise(.005, 1, .6) + .0016 * c.noise(.10, 2, 2.2)), sat(.88 + .02 * c.noise(.05)))


def rope():
    c = Canvas(61, 256, 256, .25, .25)
    lay = (c.x * 4 + c.z * 12) % 1
    h = np.sqrt(sat(1 - (2 * lay - 1) ** 2)); f = c.noise(.006, 3, .8)
    env.save("rope", mix(rgb("#4d3f29"), rgb("#b39c70"), sat(.15 + .6 * h + .12 * f)), c.normal(.004 * h + .0003 * f), sat(.9 + .03 * f))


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
    im = Image.new("RGB", (S, S), "#6b4a30"); d = ImageDraw.Draw(im)
    bold = lambda s: ImageFont.truetype(str(FONTS / "Jost-SemiBold.ttf"), s)
    thin = lambda s: ImageFont.truetype(str(FONTS / "Barlow-Medium.ttf"), s)
    ink, cream, green, dark = "#2a2c2a", "#d8cfb8", "#2c5746", "#22302c"
    rng = np.random.default_rng(5)
    for name, text in WORDS.items():
        x, y, w, h = SIGNS[name]
        back, front = {"breaker": (dark, cream), "gunsmith": (green, cream), "chandler": (cream, green), "staithe": (cream, green)}.get(name, (cream, ink) if w > 700 else (green, cream))
        d.rectangle((x, y, x + w - 1, y + h - 1), fill=back)
        d.rectangle((x + 12, y + 12, x + w - 13, y + h - 13), outline=front, width=5)
        size = int(h * .60)
        while bold(size).getlength(text) > w * .84: size -= 2
        d.text((x + w / 2, y + h * .49), text, font=bold(size), fill=front, anchor="mm")
    for i in range(4):
        x, y, w, h = SIGNS[f"paper{i}"]
        d.rectangle((x, y, x + w, y + h), fill=["#ddd5c0", "#cfc6ad", "#e2dccb", "#c9c3a9"][i])
        d.text((x + 24, y + 22), ["Wanted", "Lost", "Work", "Thanks"][i], font=bold(48), fill=ink)
        for k in range(8 - i):
            d.line((x + 26, y + 104 + 26 * k, x + int(rng.uniform(150, 230)), y + 104 + 26 * k + rng.uniform(-2, 2)), fill="#55544c", width=5)
        if i % 2 == 0: d.rectangle((x + 140, y + 250, x + 226, y + 326), outline="#55544c", width=5)
    x, y, w, h = SIGNS["chart"]                                     # the coming tides, as somebody drew them
    d.rectangle((x, y, x + w, y + h), fill="#d9d2bd")
    for k in range(9): d.line((x + 40 + k * 70, y + 30, x + 40 + k * 70, y + h - 30), fill="#a89f8a", width=2)
    t = np.linspace(0, 1, 200); d.line([(x + 40 + 560 * a, y + h / 2 - 130 * np.sin(a * 14) * (1 - .3 * a)) for a in t], fill=green, width=9)
    d.line((x + 40, y + h / 2, x + 600, y + h / 2), fill=ink, width=4)
    x, y, w, h = SIGNS["tides"]; d.rectangle((x, y, x + w, y + h), fill=dark)
    d.text((x + 30, y + 20), "Tides", font=bold(60), fill=cream)
    for k, line in enumerate(["low    06 12", "high   12 31", "low    18 44", "high   00 58", "wind   west"]): d.text((x + 30, y + 110 + 62 * k), line, font=thin(46), fill="#bdb7a4")
    x, y, w, h = SIGNS["prices"]; d.rectangle((x, y, x + w, y + h), fill=dark)
    d.text((x + 30, y + 22), "We buy", font=bold(58), fill=cream)
    for k, line in enumerate(["bolts", "wiring", "cable", "shell plate", "cores"]):
        d.text((x + 30, y + 116 + 74 * k), line, font=thin(50), fill="#bdb7a4"); d.line((x + 290, y + 150 + 74 * k, x + 350, y + 150 + 74 * k), fill="#bdb7a4", width=5)
    x, y, w, h = SIGNS["dial"]; d.rectangle((x, y, x + w, y + h), fill=dark); d.ellipse((x + 14, y + 14, x + w - 14, y + h - 14), fill="#e3dcc8", outline=ink, width=6)
    for k in range(11):
        a = np.radians(210 - k * 24); q = lambda r: (x + w / 2 + r * np.cos(a), y + h / 2 - r * np.sin(a)); d.line((q(84), q(102)), fill=ink, width=6)
    d.line((x + w / 2, y + h / 2, x + w / 2 + 62, y + h / 2 - 58), fill="#2c5746", width=9)
    x, y, w, h = SIGNS["map"]; d.rectangle((x, y, x + w, y + h), fill="#cfc8b2")
    for k in range(6): d.line([(x + 30 + a * 580, y + 60 + k * 62 + 22 * np.sin(a * 9 + k) + 14 * np.sin(a * 23 + 2 * k)) for a in t], fill="#8f9a8c", width=4)
    for k in range(7): px, py = x + rng.uniform(70, 570), y + rng.uniform(60, 390); d.rectangle((px, py, px + 34, py + 24), outline=ink, width=5)
    d.line([(x + 320, y + h - 30), (x + 290, y + 300), (x + 400, y + 210), (x + 360, y + 70)], fill="#8a3b2a", width=6)
    x, y, w, h = SIGNS["flags"]
    for k, a in enumerate(["#2c5746", "#d8cfb8", "#4a6f86", "#8f9a8c", "#b39c70"]): d.rectangle((x + k * 128, y, x + k * 128 + 127, y + h), fill=a)
    im = im.filter(ImageFilter.GaussianBlur(.8))
    a = np.asarray(im, "f4") / 255
    fine, blot = c.noise(.03, 1, 1.0), c.noise(.5)
    lost = smooth(c.noise(.07, 1, 1.1) + .35 * fine, 2.5, 2.9)
    y = SIGNS["paper0"][1]; lost[y:] *= .15                          # paper does not flake
    a = a * (1 - .14 * sat(blot * .5) - .05 * fine)[..., None]
    a = a * (1 - lost[..., None]) + rgb("#5b412c") * lost[..., None]
    env.save("signs", a, c.normal(-.0009 * lost + .0002 * fine), sat(.66 + .15 * lost + .02 * fine))


ALL = dict(wood=wood, green=lambda: paint("green", 21, "#4c6a5f", "#2f463f", "#9a7a54", .15), cream=lambda: paint("cream", 22, "#c9c0a6", "#a89d82", "#8a6a48", .25),
           hull_in=lambda: plate("hull_in", 41, "#b9b5a2", "#98937f", "#7a4a2f"), hull_green=lambda: plate("hull_green", 42, "#3c5b50", "#2a4239", "#74452c"),
           deck=deck, awning=lambda: canvas("awning", 81, "#3a6653"), awning2=lambda: canvas("awning2", 82, "#4d6d80"), cloth=cloth, rope=rope, signs=signs)
if __name__ == "__main__":
    for k in sys.argv[1:] or ALL: ALL[k]()
