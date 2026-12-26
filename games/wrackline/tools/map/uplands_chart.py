"""Print the Uplands survey from the built sites. Needs Pillow, NumPy and SciPy.
Run python tools/map/uplands_chart.py [--proof preview.jpg] from games/wrackline.
"""
import argparse
from functools import lru_cache
import json
import math
from pathlib import Path
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.interpolate import CubicSpline
from scipy.ndimage import gaussian_filter, map_coordinates

GAME = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(GAME / "tools/env"))
from uplands import ROADS, TRAILS

SITES = GAME / "assets/sites"
OUT = GAME / "assets/ui/map"
# The field of play, with a narrow margin for the gates and the wall beyond.
W, H, X, Y, SIDE, SPAN, GRID = 4096, 3072, 104, 96, 2880, 450, 50
S = SIDE / SPAN
# West to east within each row. Last number is where to set the label, in world Z.
PLAN = {"lookout": (0, -155, -190), "rolling-mill": (-105, -60, -116),
        "field-lab": (105, -60, -112), "sawmill": (-130, 95, 60),
        "nursery": (130, 95, 60)}
INK, GREEN, BARK, PAPER = (37, 49, 45), (65, 91, 68), (117, 87, 58), (239, 233, 213)


def point(x, z):
    return round(X + SIDE / 2 + x * S), round(Y + SIDE / 2 + z * S)


def grid(x, z):
    col, row = (math.floor((v + SPAN / 2) / GRID) for v in (x, z))
    return f"{chr(65 + col)}{1 + row}"


@lru_cache(None)
def font(face, size):
    if face in ("Italic", "Bold", "Regular"):
        path = Path(__file__).parent / "fonts" / f"OldStandard-{face}.ttf"
    else:
        path = GAME / "assets/fonts" / f"{face}.ttf"
    return ImageFont.truetype(str(path), size)


def label(d, x, y, words, size=44, face="Barlow-SemiBold", color=INK, anchor="mm", halo=0):
    opts = dict(font=font(face, size), anchor=anchor, stroke_width=halo)
    d.text((x, y), words, fill=color, stroke_fill=PAPER, **opts)
    a, b, c, e = d.textbbox((x, y), words, **opts)
    return [a, b, c - a, e - b]


def sample(terrain, count):
    # Centre of each level texel, as read by ChartSheet::height.
    p = ((np.arange(count) + .5) / count - .5) * SPAN
    v = (p + 450) * (1024 / 900)
    return map_coordinates(terrain, np.meshgrid(v, v, indexing="ij"), order=1)


def relief(h, trees):
    # Work at the level texture resolution, then enlarge for the printed lines.
    density = np.zeros_like(h)
    for x, z in trees:
        i, j = point(x, z)
        density[(j - Y) // 2, (i - X) // 2] = 1
    wood = np.clip(gaussian_filter(density, 17) * 655, 0, 1)
    level = gaussian_filter(h, 3)
    dz, dx = np.gradient(level)
    slope = np.hypot(dx, dz)
    # A one metre contour every few pixels on the steepest slopes.
    nearest = np.rint(level)
    weight = np.where(nearest % 5 == 0, .85, .49)
    line = np.clip(1.05 - abs(level - nearest) / np.maximum(.0001, slope * weight), 0, 1)
    shade = np.clip((dx + dz) * 200, -24, 23) - 88 * line
    warm = np.clip((level - 4) / 10, 0, 1)
    colors = [paper + shade - forest * wood - peak * warm
              for paper, forest, peak in zip(PAPER, (83, 55, 76), (4, 16, 30))]
    return Image.fromarray(np.clip(np.stack(colors, -1), 0, 255).astype("u1")).resize(
        (SIDE, SIDE), Image.Resampling.BICUBIC)


def curve(path):
    t = np.r_[0, np.cumsum(np.hypot(*np.diff(path, axis=0).T))]
    q = CubicSpline(t, path, bc_type="natural")(np.arange(0, t[-1], .4))
    return [point(x, z) for x, z in q if abs(z) <= SPAN / 2]


def fir(d, x, y, color):
    d.line([(x, y + 11), (x, y - 12)], fill=color, width=2)
    for h, w in ((-11, 5), (-5, 8), (0, 10)):
        d.line([(x - w, y + h + 8), (x, y + h), (x + w, y + h + 8)], fill=color, width=2)


def cover(d, trees):
    for i, (x, z) in enumerate(trees):
        if i % 2 == 0:
            fir(d, *point(x, z), GREEN)
    for path in TRAILS:
        dots = curve(path)
        for i in range(0, len(dots), 11):
            d.line(dots[i:i + 7], fill=BARK, width=5)
    roads = [curve(path) for path in ROADS]
    for width, color in ((34, (104, 94, 76)), (25, (248, 243, 222))):
        for dots in roads:
            d.line(dots, fill=color, width=width, joint="curve")


def structures(d, site, x, z, wall=False):
    # A slice at chest height shows doors, even when the roof is still intact.
    for q in site["solids"]:
        a, b, c = q["lo"]
        u, v, w = q["hi"]
        if wall or b > 1.6 or v < .4:
            continue
        color = INK if v > 1.6 else (133, 125, 104)
        d.rectangle([point(x + a, z + c), point(x + u, z + w)], fill=color)
    for q in site["turned"]:
        a, b, c = q["at"]
        u, v, w = (s / 2 for s in q["size"])
        if not wall and (b - v > 1.6 or b + v < .4):
            continue
        angle = math.radians(q["yaw"])
        co, si = math.cos(angle), math.sin(angle)
        d.polygon([point(x + a + i * co + j * si, z + c - i * si + j * co)
                   for i, j in [(-u, -w), (u, -w), (u, w), (-u, w)]], fill=INK)


def frame(d):
    # Centre the references in the same squares as the live labels during zoom.
    for i in range(SPAN // GRID):
        mid = round((i + .5) * S * GRID)
        for side in (-1, 1):
            label(d, X + mid, Y + SIDE // 2 + side * (SIDE // 2 + 46), chr(65 + i), 43)
            label(d, X + SIDE // 2 + side * (SIDE // 2 + 46), Y + mid, str(i + 1), 43)
    for pad, width in ((0, 6), (11, 2)):
        d.rectangle([X - pad, Y - pad, X + SIDE + pad, Y + SIDE + pad], outline=INK, width=width)


def symbol(d, x, y, number):
    d.ellipse((x - 33, y - 33, x + 33, y + 33), fill=INK, outline=PAPER, width=4)
    label(d, x, y, str(number), 38, color=PAPER)


def profile(d, h, x, y, w):
    # West to east over the open grass at Z = 33 m.
    row = h[round((.5 + 33 / SPAN) * h.shape[0])]
    samples = np.linspace(0, len(row) - 1, w)
    heights = np.interp(samples, np.arange(len(row)), row)
    base = y + 220
    points = [(x + i, round(base - a * 12)) for i, a in enumerate(heights)]
    d.polygon([(x, base), *points, (x + w - 1, base)], fill=(158, 172, 139))
    d.line(points, fill=INK, width=4)
    for k in (0, 5, 10, 15):
        yy = base - k * 12
        d.line([(x, yy), (x + w, yy)], fill=GREEN, width=1)
        label(d, x - 14, yy, str(k), 30, anchor="rm")
    label(d, x, base + 38, "West", 35, "Italic", anchor="lm")
    label(d, x + w, base + 38, "East", 35, "Italic", anchor="rm")
    label(d, x + w // 2, base + 38, "Height in metres", 33, "Italic")


def margin(d, h, sites):
    left, right = 3144, W - 104
    mid = (left + right) // 2
    d.rectangle((left - 38, Y - 10, right + 38, Y + SIDE + 10), outline=INK, width=4)

    def heading(y, title):
        label(d, left, y, title, 51, "Bold", anchor="lm")
        d.line((left, y + 43, right, y + 43), fill=INK, width=3)

    label(d, mid, 203, "HIGH  STAITHE     /     FIELD  SURVEY     02", 39, color=GREEN)
    label(d, mid, 367, "UPLANDS", 152, "Bold")
    label(d, mid, 482, "The mill and the research grounds", 48, "Italic")
    # Alternating ten-metre divisions and a split north needle.
    for i in range(10):
        x = left + i * 64
        d.rectangle((x, 651, x + 64, 677), outline=INK, fill=INK if i % 2 == 0 else PAPER, width=3)
    for i in (0, 5, 10):
        label(d, left + i * 64, 614, str(10 * i) + (" m" if i == 10 else ""), 36)
    tip = right - 70
    label(d, tip, 573, "N", 40, "Bold")
    d.polygon([(tip, 602), (tip - 39, 717), (tip, 695), (tip + 39, 717)], outline=INK, width=4)
    d.polygon([(tip, 602), (tip - 39, 717), (tip, 695)], fill=INK)
    heading(815, "Site index")
    for i, (key, (x, z, _)) in enumerate(PLAN.items(), 1):
        y = 852 + i * 87
        symbol(d, left + 33, y, i)
        label(d, left + 94, y, sites[key]["name"], 47, "Regular", anchor="lm")
        label(d, right, y, grid(x, z), 47, "CourierPrime-Bold", anchor="rm")
    heading(1405, "Perimeter exits")
    for i, gate in enumerate(sites["uplands"]["exits"]):
        x, _, z = gate["at"]
        y = 1506 + i * 64
        for j in range(i + 1):
            a = left + 4 + j * 16
            d.rectangle((a, y - 19, a + 9, y + 19), fill=GREEN)
        label(d, left + 94, y, gate["name"], 47, "Regular", anchor="lm")
        label(d, right, y, grid(x, z), 47, "CourierPrime-Bold", anchor="rm")
    heading(1834, "Key")
    for i, name in enumerate(("Service road", "Footpath", "Fir wood", "Wall or structure", "One metre contour")):
        y = 1950 + i * 82
        a, b = left + 4, left + 138
        if i == 0:
            for color, width in ((BARK, 34), (PAPER, 25)):
                d.line((a, y, b, y), fill=color, width=width)
        elif i == 1:
            for j in range(a, b, 28):
                d.line((j, y, j + 16, y), fill=BARK, width=5)
        elif i == 2:
            for j in range(a + 11, b, 38):
                fir(d, j, y, GREEN)
        elif i == 3:
            d.rectangle((a, y - 17, b, y + 17), fill=INK)
        else:
            d.arc((a, y - 16, b, y + 19), 185, 355, fill=BARK, width=3)
        label(d, left + 186, y, name, 44, "Regular", anchor="lm")
    heading(2433, "Across the ridge")
    profile(d, h, left + 60, 2501, right - left - 60)
    label(d, mid, 2889, "Grid squares measure 50 metres.", 42, "Italic", GREEN)


def print_sheet(proof):
    sites = {key: json.loads((SITES / f"{key}.json").read_text()) for key in [*PLAN, "uplands"]}
    trees = [(p["at"][0], p["at"][2]) for p in sites["uplands"]["props"] if "uplands_fir_" in p["model"]]
    terrain = np.fromfile(SITES / "uplands.height", "<u2").reshape(1025, 1025)
    h = sample(terrain.astype("f4") * (32 / 65535) - 16, SIDE // 2)
    image = Image.new("RGB", (W, H), PAPER)
    field = relief(h, trees)
    image.paste(field, (X, Y))
    d = ImageDraw.Draw(image)
    cover(d, trees)
    structures(d, sites["uplands"], 0, 0, wall=True)
    for key, (x, z, _) in PLAN.items():
        structures(d, sites[key], x, z)
    grid_pen = ImageDraw.Draw(image, "RGBA")
    for i in range(1, SPAN // GRID):
        a = round(i * S * GRID)
        grid_pen.line((X, Y + a, X + SIDE, Y + a), fill=(*INK, 95), width=2)
        grid_pen.line((X + a, Y, X + a, Y + SIDE), fill=(*INK, 95), width=2)
    # The field sheet is also used without the live exit overlays. Match the
    # tally on the index to the crossing itself, including the thin hoist mast.
    for count, gate in enumerate(sites["uplands"]["exits"], 1):
        x, _, z = gate["at"]
        a, b = point(x, z)
        d.ellipse((a-47, b-47, a+47, b+47), fill=GREEN, outline=PAPER, width=5)
        for j in range(count):
            u = a + 13 * j - (count-1) * 6.5
            d.rectangle((u-4, b-18, u+4, b+18), fill=PAPER)
    printed = []
    for i, (key, (x, _, z)) in enumerate(PLAN.items(), 1):
        a, b = point(x, z)
        name = sites[key]["name"].upper()
        size = 61
        while font("Barlow-SemiBold", size).getlength(name) > 760:
            size -= 1
        rect = label(d, a + 35, b, name, size, halo=9)
        symbol(d, rect[0] - 36, b, i)
        printed.append([rect[0] - 70, b - 38, rect[2] + 70, 76])
    printed.append(label(d, *point(5, 22), "Open Ridge", 55, "Italic", GREEN, halo=6))
    frame(d)
    margin(d, h, sites)
    # Paper grain and pale fold lines under the live grease-pencil marks.
    rng = np.random.default_rng(269)
    for top in range(0, H, 128):
        strip = np.asarray(image.crop((0, top, W, top + 128))).astype("i2")
        strip += rng.integers(-5, 6, (128, W, 1), dtype="i2")
        for x in range(W // 4, W, W // 4):
            strip[:, x - 3:x] -= 12
            strip[:, x:x + 6] += 9
        image.paste(Image.fromarray(strip.clip(0, 255).astype("u1")), (0, top))
    OUT.mkdir(exist_ok=True, parents=True)
    image.save(OUT / "uplands.jpg", quality=91, subsampling=0)
    if proof:
        image.resize((1600, 1200), Image.Resampling.LANCZOS).save(proof)
    full = np.full((H // 2, W // 2), 65535, dtype="<u2")
    full[Y // 2:(Y + SIDE) // 2, X // 2:(X + SIDE) // 2] = np.rint(h * (65535 / 16))
    grey = np.asarray(image.convert("L").resize((W // 2, H // 2)), dtype="f4")
    ink = np.clip((133 - grey) / 56, 0, 1) * 255
    Image.fromarray(np.dstack([full >> 8, full & 255, ink]).astype("u1")).save(OUT / "uplands.levels.png")
    sheet = dict(size=[W, H], ground=[X, Y, SIDE, SIDE], world=[-SPAN / 2, -SPAN / 2, SPAN, SPAN],
                 levels=[0, 16], squares=GRID, names=printed)
    (OUT / "uplands.json").write_text(json.dumps(sheet, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--proof")
    print_sheet(parser.parse_args().proof)
