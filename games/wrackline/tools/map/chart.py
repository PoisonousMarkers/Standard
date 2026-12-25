"""Prints the paper chart of a raid's ground, for the page of the map (src/Chart.h), out of the files the game itself stands on.

    pip install numpy scipy pillow contourpy skia-python
    python tools/map/chart.py [--proof OUT.png]        from games/wrackline

Writes assets/ui/map/flats.jpg, the sheet; flats.levels.png, how high each point of it lies, which is what the live water
is drawn with; and flats.json, where on the sheet the ground is. Nothing here is drawn by hand: run it again when the land,
a site or a name has changed. A test compares the levels with the ground of the game and says so when that was forgotten.

The sheet is 4096 x 3072 with 3.2 dots for a metre, north (the bank, -Z) up. Plan coordinates as in tools/env/flats.py: 0..900.
Colours: ink for what stands, one drab for ground that dries, blue-grey for creeks. Blue, red and amber are left to the game.
"""
import json, math, sys
from pathlib import Path
import contourpy, numpy as np, skia
from PIL import Image
from scipy.ndimage import distance_transform_edt, gaussian_filter, map_coordinates, zoom

GAME = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(GAME / "tools/env"))
import flats                                     # only for where the roads run
SITES, OUT = GAME / "assets/sites", GAME / "assets/ui/map"
W, H, S = 4096, 3072, 3.2                        # the sheet, and dots for a metre
SIZE = 900.0
X0, Y0 = 104, 96                                 # the ground's corner on the sheet
SIDE = X0 + int(SIZE * S) + 88                   # where the column beside it begins
LEVELS = 2                                       # dots of the sheet for one of the levels
LOW, HIGH = -10.0, 8.0                           # metres of the levels' 0 and 1
PLAN = {"causeway": (450, 75), "marigold": (690, 215), "pumphouse": (215, 290), "ponds": (520, 385), "cable-halls": (280, 520), "keelyard": (660, 590), "outfall": (430, 775), "flats": (450, 450)}

# --- What is printed as words. Plan metres. The names of the water and the sands are this chart's own ----------------------------
TITLE, UNDER = "THE LONG FLATS", "from the Causeway to the Barrage"
NAMES = {"causeway": (450, 26, "CAUSEWAY"), "marigold": (690, 164, "MARIGOLD LIGHTSHIP"), "pumphouse": (215, 239, "PUMPHOUSE NINE"), "ponds": (477, 325, "SETTLING PONDS"),
         "cable-halls": (268, 462, "CABLE HALLS"), "keelyard": (690, 530, "KEELYARD"), "outfall": (430, 838, "OUTFALL")}
WATERS = [("West Gut", [(150, 418), (172, 480), (186, 560), (205, 612), (262, 640)]), ("Middle Gut", [(436, 440), (418, 486), (420, 540), (452, 600), (505, 672)]),
          ("Keel Deep", [(812, 352), (842, 440), (822, 520), (806, 600), (788, 668)])]
SANDS = [("Pilot Sand", 330, 170, -14, 30), ("Lantern Flat", 800, 250, 8, 30), ("Drovers Flat", 340, 335, 12, 30), ("Low Ground", 200, 735, -6, 34), ("Barrage Flat", 720, 770, -4, 34), ("The Bank", 210, 40, 0, 30), ("The Bank", 720, 40, 0, 30)]
NOTES = "Heights in metres over the floor of Pumphouse Nine. A small figure after a height is tenths. The sea falls to 9 metres under that floor, and comes back to 7 over it."

INK, PAPER = (0x2A, 0x2D, 0x2E), (0xE7, 0xE2, 0xD6)


def col(c, a=1.0): return skia.Color(*c, round(a * 255))
def px(x, z): return X0 + x * S, Y0 + z * S      # plan to sheet
def smooth(x): x = np.clip(x, 0, 1); return x * x * (3 - 2 * x)


def noise(rng, shape, dots):
    k = max(1, dots / 4); a = gaussian_filter(rng.normal(size=(int(shape[0] / k) + 9, int(shape[1] / k) + 9)), dots / k / 2.6); a /= a.std()
    return zoom(a, k, order=1)[:shape[0], :shape[1]] if k > 1 else a[:shape[0], :shape[1]]


# --- The ground -----------------------------------------------------------------------------------------------------------------
class Land:
    def __init__(s):
        s.files = {k: json.loads((SITES / f"{k}.json").read_text()) for k in PLAN}
        h = np.fromfile(SITES / "flats.height", "<u2").reshape(1025, 1025) / 65535 * 32 - 16
        n = round(SIZE * S / LEVELS); g = (np.arange(n) + .5) / n * 1024
        s.step = SIZE / n; s.n = n
        s.h = map_coordinates(h, np.meshgrid(g, g, indexing="ij"), order=1)
        lay = np.asarray(Image.open(SITES / "flats.layers.png")).astype(float) / 255
        s.layers = np.stack([map_coordinates(lay[..., i], np.meshgrid(g, g, indexing="ij"), order=1) for i in range(4)], -1)
        far = np.full((n, n), 1e9); a = (np.arange(n) + .5) * s.step; X, Z = np.meshgrid(a, a)      # shell sand that dries first shares the roads' layer: a road is only along its line
        for line in flats.ROADS: far = np.minimum(far, flats.dseg(X, Z, line))
        s.layers[..., 3] *= np.clip((9 - far) / 2, 0, 1)
        for key, f in s.files.items():           # the sites that bring their own ground: boxes, ramps and what is open to the deep
            if not f.get("own_ground"): continue
            x, z = PLAN[key]; b = f["bounds"]; y = f["ground"]
            own = [(q["lo"], q["hi"], None) for q in f["solids"] if q["kind"] == "ground"]
            r = s.cut(x + b[0], x + b[1], z + b[2], z + b[3]); s.h[r] = y - 3.0
            for lo, hi, _ in own:
                r = s.cut(x + lo[0], x + hi[0], z + lo[2], z + hi[2]); s.h[r] = np.maximum(s.h[r], y + hi[1])
            for q in f.get("ramps", []):
                r = s.cut(x + q["lo"][0], x + q["hi"][0], z + q["lo"][2], z + q["hi"][2]); part = s.h[r]
                if not part.size: continue
                k = 0 if q["axis"] == "z" else 1; t = np.linspace(q["from"], q["to"], part.shape[k]); s.h[r] = y + (t[:, None] if k == 0 else t[None, :])
        s.soft = gaussian_filter(s.h, 2.0 / s.step)

    def cut(s, x0, x1, z0, z1):
        a = [int(np.clip(round(v / s.step), 0, s.n)) for v in (z0, z1, x0, x1)]; return slice(a[0], a[1]), slice(a[2], a[3])

    def at(s, x, z, soft=False):
        a = s.soft if soft else s.h; return float(a[min(int(z / s.step), s.n - 1), min(int(x / s.step), s.n - 1)])

    def shapes(s):
        """What stands: (kind, corners in plan metres, underside, top), absolute heights."""
        for key, f in s.files.items():
            x, z = PLAN[key]; y = f["ground"]
            for q in f["solids"]:
                lo, hi = q["lo"], q["hi"]; yield key, q["kind"], [(x + a, z + b) for a, b in ((lo[0], lo[2]), (hi[0], lo[2]), (hi[0], hi[2]), (lo[0], hi[2]))], y + lo[1], y + hi[1]
            for q in f["turned"]:
                (cx, cy, cz), (w, t, d) = q["at"], q["size"]; a = math.radians(q["yaw"]); c, n = math.cos(a), math.sin(a)
                yield key, q["kind"], [(x + cx + u * c + v * n, z + cz - u * n + v * c) for u, v in ((-w / 2, -d / 2), (w / 2, -d / 2), (w / 2, d / 2), (-w / 2, d / 2))], y + cy, y + cy + t


# --- Drawing --------------------------------------------------------------------------------------------------------------------
class Sheet:
    def __init__(s, base):
        s.a = np.dstack([base[..., ::-1], np.full(base.shape[:2], 255, np.uint8)]).copy(); s.c = skia.Surface(s.a, colorType=skia.kBGRA_8888_ColorType).getCanvas(); s.faces = {}
    def face(s, name, size):
        file = {"sans": "fonts/Barlow-Medium.ttf", "bold": "fonts/Barlow-SemiBold.ttf", "head": "fonts/Jost-SemiBold.ttf"}.get(name)
        path = GAME / "assets" / file if file else Path(__file__).parent / "fonts" / {"italic": "OldStandard-Italic.ttf", "roman": "OldStandard-Regular.ttf", "strong": "OldStandard-Bold.ttf"}[name]
        if name not in s.faces: s.faces[name] = skia.Typeface.MakeFromFile(str(path))
        f = skia.Font(s.faces[name], size); f.setSubpixel(True); f.setEdging(skia.Font.Edging.kAntiAlias); return f
    def pen(s, width, c=INK, a=1.0, dash=None, cap=skia.Paint.kButt_Cap):
        p = skia.Paint(AntiAlias=True, Style=skia.Paint.kStroke_Style, StrokeWidth=width, Color=col(c, a), StrokeCap=cap, StrokeJoin=skia.Paint.kRound_Join)
        if dash: p.setPathEffect(skia.DashPathEffect.Make(list(dash), 0))
        return p
    def fill(s, c=INK, a=1.0): return skia.Paint(AntiAlias=True, Color=col(c, a))
    def path(s, pts, close=False):
        p = skia.Path(); p.addPoly([skia.Point(float(x), float(y)) for x, y in pts], close); return p
    def width(s, t, f, gap=0.0): return sum(f.getWidths(f.textToGlyphs(t))) + gap * max(len(t) - 1, 0)
    def text(s, t, x, y, f, c=INK, a=1.0, side=0.5, gap=0.0, halo=0.0, turn=0.0):
        """One line with its baseline at y; side 0, 0.5, 1: x is its left end, middle or right end. halo: bare paper around it."""
        w = s.width(t, f, gap); s.c.save(); s.c.translate(x, y); s.c.rotate(turn); at = -w * side
        spots = []
        for g, adv in zip(t, f.getWidths(f.textToGlyphs(t))): spots.append((g, at)); at += adv + gap
        if halo:
            p = skia.Paint(AntiAlias=True, Style=skia.Paint.kStrokeAndFill_Style, StrokeWidth=halo, StrokeJoin=skia.Paint.kRound_Join, Color=col(PAPER, .8))
            for g, u in spots: s.c.drawString(g, u, 0, f, p)
        for g, u in spots: s.c.drawString(g, u, 0, f, s.fill(c, a))
        s.c.restore(); return w
    def along(s, t, pts, f, gap, c=INK, a=1.0):
        """Letters on a curve through the points, spread over its middle."""
        from scipy.interpolate import CubicSpline
        P = np.asarray(pts, float); u = np.r_[0, np.cumsum(np.hypot(*np.diff(P, axis=0).T))]; q = CubicSpline(u, P)(np.linspace(0, u[-1], 600)); d = np.r_[0, np.cumsum(np.hypot(*np.diff(q, axis=0).T))]
        at = (d[-1] - s.width(t, f, gap)) / 2
        for g, adv in zip(t, f.getWidths(f.textToGlyphs(t))):
            m = at + adv / 2; x, y = np.interp(m, d, q[:, 0]), np.interp(m, d, q[:, 1]); x2, y2 = np.interp(m + 6, d, q[:, 0]), np.interp(m + 6, d, q[:, 1]); x1, y1 = np.interp(m - 6, d, q[:, 0]), np.interp(m - 6, d, q[:, 1])
            s.c.save(); s.c.translate(x, y); s.c.rotate(math.degrees(math.atan2(y2 - y1, x2 - x1))); s.c.drawString(g, -adv / 2, f.getSize() * .3, f, s.fill(c, a)); s.c.restore(); at += adv + gap
    def para(s, t, x, y, width, f, lead, c=INK, a=1.0):
        line = ""
        for w in t.split() + [None]:
            if w is None or s.width(line + " " + w, f) > width: s.text(line, x, y, f, c, a, 0); y += lead; line = w or ""
            else: line = (line + " " + w).strip()
        return y


def tint(land):
    """The flat colours: the bank, three shades of ground that dries, and what never quite does."""
    h = land.soft; steps = [(-99, (0xA3, 0xB3, 0xB3)), (-8.35, (0xB4, 0xBC, 0xAE)), (-5.0, (0xC3, 0xC6, 0xB1)), (0.0, (0xD0, 0xCE, 0xB6)), (5.0, (0xDC, 0xCF, 0xAA))]
    out = np.zeros(h.shape + (3,)); out[:] = steps[0][1]
    for (lo, c) in steps[1:]: k = smooth((h - lo) / .05 + .5)[..., None]; out = out * (1 - k) + np.array(c, float) * k
    return out


def ground(land, rng):
    base = np.zeros((H, W, 3)); base[:] = PAPER
    flat = tint(land); road = smooth((gaussian_filter(land.layers[..., 3], 1.2) - .3) / .15)[..., None]; flat = flat * (1 - road) + np.array((0xE2, 0xDB, 0xC4), float) * road
    gz, gx = np.gradient(gaussian_filter(land.h, 1.6 / land.step), land.step); shade = np.clip((-gx * .7 - gz * .7), -.22, .22) * 95    # light from the north-west, faint
    flat = flat + shade[..., None]
    n = int(SIZE * S); big = np.asarray(Image.fromarray(np.clip(flat, 0, 255).astype(np.uint8)).resize((n, n), Image.BICUBIC)).astype(float); base[Y0:Y0 + n, X0:X0 + n] = big
    return base


def contours(sheet, land):
    h = land.soft; g = (np.arange(land.n) + .5) * land.step; gen = contourpy.contour_generator(g, g, h); f = sheet.face("italic", 30); marks = []
    for level in range(-9, 9):
        strong = level % 5 == 0
        for line in gen.lines(level + .001):
            length = np.hypot(*np.diff(line, axis=0).T).sum()
            if length < 26: continue
            pts = np.stack([X0 + line[:, 0] * S, Y0 + line[:, 1] * S], 1); sheet.c.drawPath(sheet.path(pts), sheet.pen(3.0 if strong else 1.5, (0x4B, 0x50, 0x4C), .85 if strong else .55))
            if strong and length > 320: marks.append((level, pts))
    return marks


def texture(sheet, land, rng, clear):
    """Sand as dots, mud as short strokes, weed as tufts, where the ground's own layers have them. `clear`: places to leave empty."""
    n = 30000; p = rng.uniform(3, SIZE - 3, (n, 2)); i, j = (p[:, 1] / land.step).astype(int), (p[:, 0] / land.step).astype(int)
    L = land.layers[i, j]; h = land.soft[i, j]; free = ~clear[i, j]; t = rng.uniform(size=n)
    sand = free & (h > -8.6) & (t < L[:, 0] * .75 + .04); mud = free & ~sand & (t < L[:, 1] * .22)
    for x, z in p[sand]: q = px(x, z); sheet.c.drawCircle(*q, rng.uniform(.9, 1.6), sheet.fill((0x5A, 0x55, 0x45), .55))
    for x, z in p[mud]:
        q = px(x, z); w = rng.uniform(7, 15); sheet.c.drawLine(q[0] - w, q[1], q[0] + w, q[1], sheet.pen(1.3, (0x4B, 0x50, 0x4C), .38))
        if rng.uniform() < .5: sheet.c.drawLine(q[0] - w * .4, q[1] + 6, q[0] + w * .7, q[1] + 6, sheet.pen(1.2, (0x4B, 0x50, 0x4C), .30))


def buildings(sheet, land):
    """Plans of everything that stands, low things first. A roof is a tone with an outline, so that the walls under it show."""
    body, roofs = [], []
    for key, kind, c, lo, hi in land.shapes():
        x, z = np.mean(c, 0)
        if kind in ("ground", "ramp") or not (0 <= x <= SIZE and 0 <= z <= SIZE): continue
        g = land.at(np.clip(x, 0, 899), np.clip(z, 0, 899)); big = max(abs(c[1][0] - c[0][0]) + abs(c[1][1] - c[0][1]), abs(c[2][0] - c[1][0]) + abs(c[2][1] - c[1][1]))
        if kind == "roof" and big > 3: roofs.append([px(*q) for q in c])
        elif hi - g > .5 and lo - g < 6: body.append((hi - g, kind, big, [px(*q) for q in c], key == "flats" and big < 9))
    for r in roofs: sheet.c.drawPath(sheet.path(r, True), sheet.fill((0x74, 0x78, 0x72), .42))
    for tall, kind, big, c, loose in sorted(body, key=lambda b: b[0]):
        p = sheet.path(c, True); dark = (.5 + .4 * min(tall / 3, 1)) * (.55 if loose else 1)   # what lies about on the open ground stays behind the sites and the lettering
        sheet.c.drawPath(p, sheet.fill(INK if kind != "thin" else (0x55, 0x59, 0x57), dark if big < 60 else .82))
        if big < 60: sheet.c.drawPath(p, sheet.pen(1.0, INK, .4 if loose else .7))
    for r in roofs: sheet.c.drawPath(sheet.path(r, True), sheet.pen(2.2, INK, .9))


def road_edges(sheet, land):
    g = (np.arange(land.n) + .5) * land.step; gen = contourpy.contour_generator(g, g, gaussian_filter(land.layers[..., 3], 2.6))
    for line in gen.lines(.36):
        if np.hypot(*np.diff(line, axis=0).T).sum() > 40: sheet.c.drawPath(sheet.path(np.stack([X0 + line[:, 0] * S, Y0 + line[:, 1] * S], 1)), sheet.pen(2.4, INK, .75, (18, 8)))


def figures(sheet, land, rng, taken):
    """Heights as on a chart: whole metres, and tenths set small and low after them."""
    big, small = sheet.face("italic", 34), sheet.face("italic", 23)
    for _ in range(1500):
        x, z = rng.uniform(16, SIZE - 16, 2)
        if any(abs(x - a) < r + w and abs(z - b) < r + d for a, b, w, d in taken for r in (24,)): continue
        h = round(land.at(x, z, True) * 10); whole, tenth = divmod(abs(h), 10); a = ("−" if h < 0 else "") + str(whole); q = px(x, z)
        w = sheet.width(a, big); sheet.text(a, q[0] - w / 2, q[1] + 11, big, INK, .82, 0); sheet.text(str(tenth), q[0] + w / 2 + 2, q[1] + 18, small, INK, .82, 0)
        taken.append((x, z, 9, 9))


def rose(sheet, cx, cy, R):
    """North by the thin lines of a sea chart, degrees round its edge as on the game's compass."""
    c = sheet.c; pen = sheet.pen
    c.drawCircle(cx, cy, R, pen(2.2)); c.drawCircle(cx, cy, R * .86, pen(1.2))
    for d in range(0, 360, 5):
        a = math.radians(d); n = .86 if d % 10 else .81; k = (math.sin(a), -math.cos(a)); c.drawLine(cx + k[0] * R * n, cy + k[1] * R * n, cx + k[0] * R, cy + k[1] * R, pen(1.2 if d % 30 else 2.4))
        if d % 30 == 0: sheet.text(str(d), cx + k[0] * R * 1.1, cy + k[1] * R * 1.1, sheet.face("roman", 23), turn=d)
    for d, n in [(45 + 90 * i, .52) for i in range(4)] + [(90 * i, .76) for i in range(4)]:
        a = math.radians(d); k, q = np.array((math.sin(a), -math.cos(a))), np.array((math.cos(a), math.sin(a))); tip, o = np.array((cx, cy)) + k * R * n, np.array((cx, cy))
        for sd in (-1, 1):
            m = o + (k + q * sd) * R * .115; p = sheet.path([o, m, tip], True); c.drawPath(p, sheet.fill(INK if sd > 0 else PAPER)); c.drawPath(p, pen(1.4))
    sheet.text("N", cx, cy - R * 1.24, sheet.face("strong", 46))


def frame(sheet):
    c, n = sheet.c, SIZE * S; x1, y1 = X0 + n, Y0 + n
    for i in range(90):                          # ten metres a step, inked and bare in turn
        for on, r in ((i % 2 == 0, (X0 + i * 10 * S, Y0 - 13)), (i % 2 == 1, (X0 + i * 10 * S, y1 + 5))):
            if on: c.drawRect(skia.Rect.MakeXYWH(r[0], r[1], 10 * S, 8), sheet.fill())
        for on, r in ((i % 2 == 0, (X0 - 13, Y0 + i * 10 * S)), (i % 2 == 1, (x1 + 5, Y0 + i * 10 * S))):
            if on: c.drawRect(skia.Rect.MakeXYWH(r[0], r[1], 8, 10 * S), sheet.fill())
    for o, w in ((2, 3.0), (15, 2.0), (22, 5.0)): c.drawRect(skia.Rect.MakeLTRB(X0 - o, Y0 - o, x1 + o, y1 + o), sheet.pen(w))
    f = sheet.face("bold", 44)
    for i in range(9):                           # the squares: A to J without I, 1 to 9
        m = (i + .5) * 100 * S; t = "ABCDEFGHJ"[i]
        for y in (Y0 - 34, y1 + 64): sheet.text(t, X0 + m, y, f)
        for x in (X0 - 54, x1 + 50): sheet.text(str(i + 1), x, Y0 + m + 15, f)
        if i:
            g = i * 100 * S; p = sheet.pen(1.5, (0x3E, 0x4B, 0x50), .38); c.drawLine(X0 + g, Y0, X0 + g, y1, p); c.drawLine(X0, Y0 + g, x1, Y0 + g, p)


def scalebar(sheet, x, y, metres=200):
    c = sheet.c; f = sheet.face("roman", 30)
    for i in range(8):
        a, b = x + i * 25 * S, 25 * S; c.drawRect(skia.Rect.MakeXYWH(a, y + (0 if i % 2 else 9), b, 9), sheet.fill()); 
    c.drawRect(skia.Rect.MakeXYWH(x, y, metres * S, 18), sheet.pen(2))
    for m in (0, 50, 100, 200): sheet.text(str(m) + (" m" if m == 200 else ""), x + m * S, y - 12, f)


def section(sheet, land, x, y, w, h):
    """The Flats from the side: the bank to the left, the Barrage to the right, and each site at its height. Gives the levels of that part of
    the sheet, so the water stands in it too."""
    c = sheet.c; lo, hi = -10.0, 10.0; Y = lambda m: y + h * (hi - m) / (hi - lo); mean = gaussian_filter(np.median(land.soft, 1), 6)
    pts = [(x + w * i / (len(mean) - 1), Y(min(v, hi - .6))) for i, v in enumerate(mean)]
    f, fs = sheet.face("roman", 27), sheet.face("sans", 27)
    for m in (-9, -5, 0, 5, 7):
        c.drawLine(x, Y(m), x + w, Y(m), sheet.pen(1.2, INK, .55, None if m == 0 else (3, 7))); sheet.text(("−" if m < 0 else "") + str(abs(m)), x - 12, Y(m) + 9, f, side=1)
    p = sheet.path(pts + [(x + w, y + h), (x, y + h)], True); c.drawPath(p, sheet.fill((0xC3, 0xC6, 0xB1))); c.save(); c.clipPath(p, doAntiAlias=True)
    c.restore(); c.drawPath(sheet.path(pts), sheet.pen(3.5))
    c.drawRect(skia.Rect.MakeXYWH(x + w - 12, Y(9.5), 12, y + h - Y(9.5)), sheet.fill())
    order = sorted((k for k in PLAN if k != "flats"), key=lambda k: PLAN[k][1])
    for i, k in enumerate(order):
        a = x + w * PLAN[k][1] / SIZE; g = land.files[k]["ground"]; b = land.files[k]["bounds"]; u = (b[3] - b[2]) / SIZE * w / 2 * .8
        c.drawLine(a - u, Y(g), a + u, Y(g), sheet.pen(9)); c.drawCircle(a, Y(g) - 26, 17, sheet.fill(PAPER)); c.drawCircle(a, Y(g) - 26, 17, sheet.pen(2)); sheet.text(str(i + 1), a, Y(g) - 16, sheet.face("bold", 27))
    c.drawRect(skia.Rect.MakeXYWH(x, y, w, h), sheet.pen(2.2))
    lv = np.full((int(h) // LEVELS, int(w) // LEVELS), HIGH + 0.0); n = lv.shape; up = hi - (np.arange(n[0]) + .5) / n[0] * (hi - lo); gr = np.interp(np.linspace(0, 1, n[1]), np.linspace(0, 1, len(mean)), mean)
    lv[:] = np.where(up[:, None] > gr[None, :], np.minimum(up[:, None], HIGH), HIGH) # it runs on under the wall, whose ink hides where it ends
    lv[:, -2:] = HIGH
    return order, lv


def legend(sheet, x, y, w):
    c = sheet.c; f = sheet.face("roman", 33); row = 62
    def concrete(a, b): c.drawRect(skia.Rect.MakeXYWH(a + 8, b - 20, 58, 30), sheet.fill((0x74, 0x78, 0x72), .42)); c.drawRect(skia.Rect.MakeXYWH(a + 8, b - 20, 58, 30), sheet.pen(2.2)); c.drawRect(skia.Rect.MakeXYWH(a + 8, b - 20, 9, 30), sheet.fill()); c.drawRect(skia.Rect.MakeXYWH(a + 40, b - 20, 7, 18), sheet.fill())
    def road(a, b):
        c.drawRect(skia.Rect.MakeXYWH(a, b - 15, 76, 20), sheet.fill((0xE2, 0xDB, 0xC4)))
        for q in (-15, 5): c.drawLine(a, b + q, a + 76, b + q, sheet.pen(2.4, INK, .75, (18, 8)))
    def contour(a, b):
        for q, t in ((-17, 3.0), (-6, 1.5), (5, 1.5)): c.drawPath(sheet.path([(a + i, b + q + 4 * math.sin(i / 14)) for i in range(0, 77, 4)]), sheet.pen(t, (0x4B, 0x50, 0x4C), .9))
    def sand(a, b):
        r = np.random.default_rng(3)
        for _ in range(46): c.drawCircle(a + r.uniform(0, 76), b + r.uniform(-22, 10), 1.5, sheet.fill((0x5A, 0x55, 0x45), .8))
    def mud(a, b):
        for u, v, k in ((6, -18, 24), (40, -14, 26), (16, -6, 30), (52, -3, 20), (4, 5, 22), (36, 8, 28)): c.drawLine(a + u, b + v, a + u + k, b + v, sheet.pen(1.7, (0x4B, 0x50, 0x4C), .8))
    def creek(a, b): c.drawRect(skia.Rect.MakeXYWH(a, b - 20, 76, 28), sheet.fill((0xA3, 0xB3, 0xB3))); c.drawRect(skia.Rect.MakeXYWH(a, b - 20, 76, 28), sheet.pen(1.5, (0x4B, 0x50, 0x4C)))
    def height(a, b): w = sheet.text("−3", a - 6, b + 6, sheet.face("italic", 40), side=0); sheet.text("4", a - 3 + w, b + 14, sheet.face("italic", 28), side=0)
    def wreck(a, b):
        p = skia.Path(); p.moveTo(a + 2, b - 14); p.lineTo(a + 46, b - 18); p.quadTo(a + 66, b - 16, a + 76, b - 6); p.quadTo(a + 66, b + 4, a + 46, b + 6); p.lineTo(a + 2, b + 2); p.close(); c.drawPath(p, sheet.fill(INK, .16)); c.drawPath(p, sheet.pen(5, dash=(17, 4)))
    def sea(a, b, soon=False):                   # as the game draws it over the sheet
        r = skia.Rect.MakeXYWH(a, b - 20, 76, 28); c.drawRect(r, sheet.fill((0x3D, 0x70, 0x88), .17 if soon else .6)); c.save(); c.clipRect(r)
        for i in range(0, 110, 11) if soon else (): c.drawLine(a + i, b - 20, a + i - 28, b + 8, sheet.pen(2, (0x17, 0x3C, 0x50), .6))
        c.restore(); c.drawRect(r, sheet.pen(2.5, (0x17, 0x3C, 0x50), .9))
    def soon(a, b): sea(a, b, True)
    for i, (d, t) in enumerate(((concrete, "Building"), (road, "Old road, firm"), (contour, "Contour, 1 metre"), (height, "3.4 m below zero"), (sand, "Sand"), (mud, "Mud and silt"), (creek, "Creek, last to dry"), (wreck, "Wreck"), (sea, "The sea now"), (soon, "In five minutes"))):
        a, b = x + (i % 2) * (w / 2 + 8), y + (i // 2) * row; d(a, b); sheet.text(t, a + 94, b + 4, f, side=0)
    return y + 5 * row


def wear(base, rng):
    """Four panels by two, folded for years: a pale rubbed line where the ink is gone, a shadow beside it, and the paper's own cloud and grain."""
    shape = base.shape[:2]; out = base.astype(np.float32); xs, ys = np.arange(W), np.arange(H)
    cloud = noise(rng, shape, 520) * 1.5 + noise(rng, shape, 90) * .8; grain = gaussian_filter(rng.normal(size=shape).astype(np.float32), .8) * 3.0
    out *= (1 + (cloud / 255 + grain / 255))[..., None]
    white = np.zeros(shape, np.float32); dark = np.zeros(shape, np.float32)
    for k, (axis, at) in enumerate([(1, W * i / 4) for i in (1, 2, 3)] + [(0, H / 2)]):
        n = shape[0] if axis else shape[1]; wob = gaussian_filter(rng.normal(size=n), 50) * 12; q = (xs[None, :] if axis else ys[:, None]) - at - (wob[:, None] if axis else wob[None, :])
        rub = np.clip(.45 + noise(rng, shape, 34) * .4 + noise(rng, shape, 9) * .2, 0, 1); white = np.maximum(white, np.exp(-(q / 2.6) ** 2) * rub * .8 + np.exp(-(q / 11) ** 2) * rub * .13)
        side = 1 if k % 2 else -1; dark += np.exp(-np.abs(q) / 60) * (q * side > 0) * .05 - np.exp(-np.abs(q) / 60) * (q * side < 0) * .025
    X, Y = np.meshgrid(xs, ys)
    for x in (W / 4, W / 2, 3 * W / 4): white = np.maximum(white, smooth(1.25 - np.hypot(X - x, Y - H / 2) / 24 + noise(rng, shape, 12) * .22) * .85)      # worn through where folds cross
    out = out * (1 - white[..., None]) + np.array((0xF1, 0xED, 0xE4), np.float32) * white[..., None]
    edge = np.minimum(np.minimum(X, W - X), np.minimum(Y, H - Y)); dark += .16 * np.exp(-edge / 26.0) + .05 * np.exp(-edge / 160.0)
    # the sea has been at one corner
    d = np.hypot((X - W * 1.0) / 1.15, Y - H * 1.02) + noise(rng, shape, 150) * 26 + noise(rng, shape, 40) * 5; dark += .055 * smooth((520 - d) / 14) + .10 * np.exp(-((d - 514) / 7) ** 2)
    return np.clip(out * (1 - dark[..., None] * np.array((.75, .95, 1.25), np.float32)), 0, 255)


def pencil(name, rng, draw):
    """A mark of the player's own: strokes of a grease pencil, white, for a tint. 128 dots, drawn four times as large."""
    n = 512; a = np.zeros((n, n, 4), np.uint8); c = skia.Surface(a, colorType=skia.kBGRA_8888_ColorType).getCanvas(); pen = skia.Paint(AntiAlias=True, Style=skia.Paint.kStroke_Style, StrokeWidth=46, Color=skia.ColorWHITE, StrokeCap=skia.Paint.kRound_Cap, StrokeJoin=skia.Paint.kRound_Join)
    for line in draw:                             # points of 0..100, a hand that is not quite steady
        p = np.asarray(line, float) * n / 100; d = np.r_[0, np.cumsum(np.hypot(*np.diff(p, axis=0).T))]; u = np.linspace(0, d[-1], max(8, int(d[-1] / 12))); q = np.stack([np.interp(u, d, p[:, k]) + gaussian_filter(rng.normal(size=len(u)), 3) * 9 for k in (0, 1)], 1)
        s = skia.Path(); s.addPoly([skia.Point(*map(float, k)) for k in q], False); c.drawPath(s, pen)
    al = a[..., 3].astype(float) / 255; grain = gaussian_filter(rng.normal(size=(n, n)), 5); grain /= grain.std(); inner = np.clip(distance_transform_edt(al > .5) / 14, 0, 1)
    al = al * np.clip(.93 + .16 * grain - (1 - inner) * np.clip(.35 + grain * .5, 0, .8), 0, 1); im = np.full((n, n, 4), 255, np.uint8); im[..., 3] = (al * 255).astype(np.uint8)
    Image.fromarray(im, "RGBA").resize((128, 128), Image.BOX).save(OUT / f"mark_{name}.png")


def marks(rng):
    ring = lambda x, y, r, a=-80, b=300: [(x + r * math.cos(math.radians(t)), y + r * math.sin(math.radians(t))) for t in np.linspace(a, b, 40)]
    pencil("course", rng, [[(30, 90), (32, 12)], [(32, 14), (84, 30), (33, 50)]])
    pencil("ring", rng, [ring(50, 50, 35)])
    pencil("cross", rng, [[(18, 20), (82, 80)], [(80, 18), (20, 84)]])
    pencil("danger", rng, [[(50, 14), (90, 82), (11, 83), (51, 13)], [(50, 40), (50, 58)], [(50, 71), (50, 72)]])
    pencil("case", rng, [[(14, 40), (86, 38), (86, 82), (14, 83), (14, 40)], [(34, 38), (36, 20), (64, 19), (66, 38)], [(15, 58), (86, 57)]])
    pencil("ask", rng, [[(28, 32), (34, 17), (52, 11), (70, 19), (74, 34), (64, 47), (51, 56), (50, 68)], [(50, 87), (50, 88)]])
    pencil("arrow", rng, [[(16, 84), (82, 18)], [(44, 16), (83, 17), (83, 58)]])
    # you: an arrow with a pale edge, pointing up; and what you look at
    n = 256; a = np.zeros((n, n, 4), np.uint8); c = skia.Surface(a, colorType=skia.kBGRA_8888_ColorType).getCanvas(); p = skia.Path(); p.addPoly([skia.Point(128, 34), skia.Point(196, 206), skia.Point(128, 168), skia.Point(60, 206)], True)
    c.drawPath(p, skia.Paint(AntiAlias=True, Style=skia.Paint.kStrokeAndFill_Style, StrokeWidth=52, StrokeJoin=skia.Paint.kRound_Join, Color=skia.Color(10, 20, 26, 70), MaskFilter=skia.MaskFilter.MakeBlur(skia.kNormal_BlurStyle, 7)))
    c.drawPath(p, skia.Paint(AntiAlias=True, Style=skia.Paint.kStrokeAndFill_Style, StrokeWidth=30, StrokeJoin=skia.Paint.kRound_Join, Color=skia.Color(250, 248, 242))); c.drawPath(p, skia.Paint(AntiAlias=True, Style=skia.Paint.kStrokeAndFill_Style, StrokeWidth=6, StrokeJoin=skia.Paint.kRound_Join, Color=skia.Color(0x16, 0x6B, 0xCB)))
    im = a[..., [2, 1, 0, 3]].astype(float); k = im[..., 3:] / 255; im[..., :3] = np.where(k > 0, im[..., :3] / np.maximum(k, 1e-3), 255); Image.fromarray(np.clip(im, 0, 255).astype(np.uint8), "RGBA").resize((128, 128), Image.LANCZOS).save(OUT / "you.png")
    y, x = np.mgrid[0:n, 0:n]; dx, dy = x - 127.5, 127.5 - y; r = np.hypot(dx, dy) / 128; t = np.abs(np.degrees(np.arctan2(dx, dy))); al = smooth((36 - t) / 5) * np.clip(1 - r, 0, 1) ** 1.1
    im = np.full((n, n, 4), 255, np.uint8); im[..., 3] = (al * 255).astype(np.uint8); Image.fromarray(im, "RGBA").save(OUT / "look.png")


def main():
    if "--marks" in sys.argv: OUT.mkdir(parents=True, exist_ok=True); return marks(np.random.default_rng(5))
    rng = np.random.default_rng(9); land = Land(); sheet = Sheet(np.clip(ground(land, rng), 0, 255).astype(np.uint8)); c = sheet.c
    # what has to stay free of dots and figures
    clear = np.zeros(land.h.shape, bool); taken = []
    for k, f in land.files.items():
        if k == "flats": continue
        x, z = PLAN[k]; b = f["bounds"]; clear[land.cut(x + b[0], x + b[1], z + b[2], z + b[3])] = True; taken.append((x + (b[0] + b[1]) / 2, z + (b[2] + b[3]) / 2, (b[1] - b[0]) / 2, (b[3] - b[2]) / 2))
    for x, z, t in NAMES.values(): clear[land.cut(x - 62, x + 62, z - 11, z + 5)] = True; taken.append((x, z - 4, 60, 8))
    for t, x, z, a, g in SANDS: taken.append((x, z, 52, 9))
    for t, p in WATERS: taken += [(x, z, 12, 12) for x, z in p]
    for k, f in land.files.items():
        for e in f.get("exits", []): x, z = PLAN[k][0] + e["at"][0], PLAN[k][1] + e["at"][2]; taken.append((x, z, 14, 14))
        if k == "flats": taken += [(PLAN[k][0] + (r["lo"][0] + r["hi"][0]) / 2, PLAN[k][1] + (r["lo"][2] + r["hi"][2]) / 2, 8, 8) for r in f["rooms"]] + [(PLAN[k][0] + q["at"][0], PLAN[k][1] + q["at"][2], 2, 2) for q in f["turned"][::9]]
    c.save(); c.clipRect(skia.Rect.MakeXYWH(X0, Y0, SIZE * S, SIZE * S)); texture(sheet, land, rng, clear); strong = contours(sheet, land); road_edges(sheet, land); buildings(sheet, land); figures(sheet, land, rng, taken)
    for t, x, z, a, g in SANDS: sheet.text(t, *px(x, z), sheet.face("italic", 50), INK, .85, gap=g * .8, turn=a, halo=5)
    for t, p in WATERS: sheet.along(t, [px(*q) for q in p], sheet.face("italic", 46), 30, (0x25, 0x3A, 0x42), .95)
    for level, pts in strong:                      # the strong lines say how high they are
        i = len(pts) // 3; a, b = pts[max(i - 12, 0)], pts[min(i + 12, len(pts) - 1)]; t = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])); t = t - 180 if t > 90 else t + 180 if t < -90 else t
        sheet.text(("−" if level < 0 else "") + str(abs(level)), pts[i][0], pts[i][1] + 9, sheet.face("roman", 27), (0x3B, 0x40, 0x3C), 1, halo=12, turn=t)
    printed = []
    numbers = {k: i + 1 for i, k in enumerate(sorted(NAMES, key=lambda k: PLAN[k][1]))}
    for k, (x, z, t) in NAMES.items():             # with its number in the list
        f = sheet.face("strong", 56); w = sheet.width(t, f, 5); a, b = px(x, z); a += 30; sheet.text(t, a, b, f, gap=5, halo=12)
        printed.append([round(v) for v in (a - w / 2 - 70, b - 48, w + 78, 58)]); a -= w / 2 + 42; c.drawCircle(a, b - 19, 27, sheet.fill(PAPER)); c.drawCircle(a, b - 19, 24, sheet.fill()); sheet.text(str(numbers[k]), a, b - 6, sheet.face("bold", 36), PAPER)
    sheet.text("T H E   B A R R A G E", *px(705, 893.2), sheet.face("strong", 40), PAPER)
    c.restore(); frame(sheet)

    # beside it
    x, w = SIDE + 44, W - SIDE - 44 - 84; m = x + w / 2; c.drawRect(skia.Rect.MakeLTRB(SIDE, Y0 - 22, W - 60, Y0 + SIZE * S + 22), sheet.pen(3))
    size = 116
    while sheet.width(TITLE, sheet.face("head", size), 6) > w: size -= 1
    sheet.text(TITLE, m, Y0 + 130, sheet.face("head", size), gap=6); sheet.text(UNDER, m, Y0 + 196, sheet.face("italic", 47))
    c.drawLine(m - 90, Y0 + 232, m + 90, Y0 + 232, sheet.pen(2.5)); sheet.text("High Staithe Pilot Office. Walked and levelled at low water.", m, Y0 + 280, sheet.face("roman", 31))
    scalebar(sheet, m - 100 * S, Y0 + 370)
    y = sheet.para(NOTES, x, Y0 + 460, w, sheet.face("roman", 34), 45)
    head = lambda t, y: (sheet.text(t, x, y, sheet.face("head", 40), side=0), c.drawLine(x, y + 17, x + w, y + 17, sheet.pen(2)))
    y += 54; head("What the ink means", y); y = legend(sheet, x, y + 78, w)
    y += 30; head("The Flats from the side", y); y += 48; sx, sw, sh = x + 58, int(w - 58), 460; order, lv = section(sheet, land, sx, y, sw, sh)
    sy = y; y += sh + 40; sheet.text("The bank", sx, y, sheet.face("italic", 32), side=0); sheet.text("The Barrage", sx + sw, y, sheet.face("italic", 32), side=1); y += 70
    head("Sites, and the height of their ground", y); y += 74; f, fb = sheet.face("roman", 38), sheet.face("bold", 30)
    for i, k in enumerate(order):
        g = land.files[k]["ground"]; c.drawCircle(x + 20, y - 12, 19, sheet.pen(2)); sheet.text(str(i + 1), x + 20, y - 1, fb); a = sheet.text(land.files[k]["name"], x + 60, y, f, side=0); t = ("−" if g < 0 else "") + f"{abs(g):.0f} m"
        b = sheet.text(t, x + w, y, f, side=1); c.drawLine(x + 60 + a + 14, y - 4, x + w - b - 14, y - 4, sheet.pen(2, INK, .6, (2, 9))); y += 56
    marks(np.random.default_rng(5))
    y += 24; head("Ways out", y); y += 32
    for sign, t in (("gate", "The gate. Open until the sea is at it, and far from everything."), ("skip", "Skip. Call the car and wait for it. The winch is loud."), ("boat", "Bell buoy. Ring for the boat once there are two metres of water under it."), ("hatch", "Hatch. Needs a key, found at its site.")):
        im = np.asarray(Image.open(GAME / f"assets/ui/signs/exit_{sign}.png").convert("RGBA").resize((58, 58), Image.LANCZOS)).copy(); im[..., :3] = INK; c.drawImage(skia.Image.fromarray(im, skia.kRGBA_8888_ColorType), x, y - 2)
        y = max(sheet.para(t, x + 84, y + 36, w - 84, sheet.face("roman", 34), 40) + 2, y + 72)
    room = Y0 + SIZE * S - y; rose(sheet, m, y + room / 2 + 24, min(room / 2 - 72, 300))
    print("column ends at", round(y), "of", Y0 + SIZE * S)

    c.getSurface().flushAndSubmit() if hasattr(c, "getSurface") and c.getSurface() else None
    out = wear(sheet.a[..., 2::-1], rng); OUT.mkdir(parents=True, exist_ok=True); im = Image.fromarray(out.astype(np.uint8)); im.save(OUT / "flats.jpg", quality=90, subsampling=0)
    if "--proof" in sys.argv: im.save(sys.argv[sys.argv.index("--proof") + 1])
    # the levels: 16 bits, the upper half in red and the lower in green, and in blue how dark the print is (UiDrawList::levels)
    # Over the open ground they are as smooth as the printed lines, so a shore runs along with those; a site keeps its corners.
    built = np.zeros(land.h.shape, np.float32)
    for k, f in land.files.items():
        if k != "flats": b = f["bounds"]; built[land.cut(PLAN[k][0] + b[0], PLAN[k][0] + b[1], PLAN[k][1] + b[2], PLAN[k][1] + b[3])] = 1
    built = gaussian_filter(built, 5 / land.step)
    full = np.full((H // LEVELS, W // LEVELS), HIGH); full[Y0 // LEVELS:Y0 // LEVELS + land.n, X0 // LEVELS:X0 // LEVELS + land.n] = land.soft + (gaussian_filter(land.h, .7) - land.soft) * built
    full[int(sy) // LEVELS:int(sy) // LEVELS + lv.shape[0], int(sx) // LEVELS:int(sx) // LEVELS + lv.shape[1]] = lv
    ink = np.clip((.52 - sheet.a[..., :3].mean(-1) / 255) / .22, 0, 1); ink = ink[:H // LEVELS * LEVELS, :W // LEVELS * LEVELS].reshape(H // LEVELS, LEVELS, W // LEVELS, LEVELS).mean((1, 3)); ink = (ink * 255).astype(np.uint8)
    v = np.clip((full - LOW) / (HIGH - LOW), 0, 1) * 65535; v = np.round(v).astype(np.uint16); Image.fromarray(np.stack([v >> 8, v & 255, ink], -1).astype(np.uint8), "RGB").save(OUT / "flats.levels.png")
    (OUT / "flats.json").write_text(json.dumps({"size": [W, H], "ground": [X0, Y0, SIZE * S, SIZE * S], "world": [-SIZE / 2, -SIZE / 2, SIZE, SIZE], "levels": [LOW, HIGH], "squares": 100, "names": printed}, indent=2) + "\n")


if __name__ == "__main__": main()
