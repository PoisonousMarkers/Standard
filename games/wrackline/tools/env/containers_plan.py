"""The containers of a site from above, one picture: python containers_plan.py <site> [out.jpg] [--keep] [--grid]    (bpy for the views, Pillow)

Top: the whole site's solids with every container in the colour of its kind. Below: 10 m round each of them, looked at straight
down under the ceiling (preview.py), with its outline, a tick for its front and a ring where one stands. --keep: only draw what
was looked at last time again; --grid: metres and solids too, for placing.
"""
import subprocess, sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont
sys.path.insert(0, str(Path(__file__).resolve().parent))
from place import CONTAINERS, GAME
from containers_check import Place

COLOURS = dict(sealed_case="#19c5b5", wood_crate="#d99a4c", stores_box="#a0b43a", cargo_box="#e0603a", crew_locker="#6f95ee", switch_cabinet="#b070f0",
               tool_drawers="#f04d68", chart_drawers="#c08050", steel_drum="#3f95d8", wall_box="#f0c800", medicine_box="#ffffff", safe="#ff70c8")
WIDE, PX, SEEN = 10.0, 400, GAME.parents[1] / "build/env-preview"
font = lambda n: ImageFont.load_default(n)


def views(key, p, px=PX):
    cut = lambda b: min([2.2] + [q.y0 - b.floor - .04 for q in p.bodies if q.y0 > b.floor + 1 and q.holds((b.x, b.z), .3)])         # under a low ceiling
    shots = [f"plan:c{i:02d}:{b.x:.2f},{b.floor:.2f},{b.z:.2f}:{WIDE}:{cut(b):.2f}" for i, b in enumerate(p.loot)]
    subprocess.run([sys.executable, "-B", str(Path(__file__).with_name("flats_preview.py" if key == "flats" else "preview.py")), *([] if key == "flats" else [key]), "--size", f"{px}x{px}", *shots], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def draw_box(d, to, b, i, size, dots=True):
    col = COLOURS[b.kind]; c = [tuple(to(q)) for q in b.corners()]; d.polygon(c, outline="black", width=5); d.polygon(c, outline=col, width=3)
    f, o = to(b.world((0, -b.d))), to(b.world((0, -b.d - .45))); d.line([tuple(f), tuple(o)], fill="black", width=5); d.line([tuple(f), tuple(o)], fill=col, width=3)
    if dots: s = to(b.world((0, -b.d - CONTAINERS[b.kind]["opening"].get("stand", .75)))); r = .35 * size; d.ellipse([s[0] - r, s[1] - r, s[0] + r, s[1] + r], outline=col, width=1)


def text(d, at, t, n, col, **k): d.text(at, t, font=font(n), fill=col, stroke_width=2, stroke_fill="black", **k)


def tile(p, i, centre=None, grid=False, px=PX):
    b = p.loot[i]; cx, cz = centre or (b.x, b.z); im = Image.open(SEEN / f"{p.key}_c{i:02d}.png").convert("RGB").resize((px, px)); d = ImageDraw.Draw(im); size = px / WIDE; to = lambda q: (np.asarray(q, float) - (cx, cz)) * size + px / 2
    if grid:
        for v in range(int(cx - 5), int(cx + 6)): x = to((v, 0))[0]; d.line([x, 0, x, px], fill="#506070"); text(d, (x, px - 14), str(v), 11, "#a0ffff", anchor="ma")
        for v in range(int(cz - 5), int(cz + 6)): y = to((0, v))[1]; d.line([0, y, px, y], fill="#506070"); text(d, (2, y), str(v), 11, "#a0ffff", anchor="lm")
        for q in p.bodies:
            if q.kind != "ground" and q.y0 < b.floor + 1.8 and q.y1 > b.floor + .15 and np.hypot(q.x - cx, q.z - cz) < 7 + max(q.w, q.d): d.polygon([tuple(to(c)) for c in q.corners()], outline="#ff3030" if q.y1 > b.floor + 1.8 else "#ff9030" if q.y1 > b.floor + .4 else "#806030")
    for j, q in enumerate(p.loot):
        if abs(q.floor - b.floor) < 1.5 and np.hypot(q.x - cx, q.z - cz) < 8: draw_box(d, to, q, j, size)
    l = p.data["loot"][i]; text(d, (5, 3), f"{i} {CONTAINERS[b.kind]['name']}", 21, COLOURS[b.kind]); text(d, (5, 27), f"T{l['tier']} {l['label']}{'  (supply)' if l.get('supply') else ''}  {b.x:.1f}, {b.floor:.1f}, {b.z:.1f}", 15, "white"); d.rectangle([0, 0, px - 1, px - 1], outline="black"); return im


def whole(p, width):
    x0, x1, z0, z1 = p.data["bounds"]; k = width / (x1 - x0); im = Image.new("RGB", (width, int((z1 - z0) * k)), "#20262c"); d = ImageDraw.Draw(im); to = lambda q: (np.asarray(q, float) - (x0, z0)) * k; tone = {"thin": "#7a6a58", "hull": "#8a5040", "small": "#506068", "ramp": "#4c6a50"}
    if p.land is not None: h = (p.land + 10) / 18; im.paste(Image.fromarray((np.clip(h, 0, 1) * 90 + 25).astype(np.uint8)).resize(im.size)); d = ImageDraw.Draw(im)
    for q in sorted((q for q in p.bodies if q.kind not in ("roof", "ground") and (q.y0 < 4 or p.land is not None or q.kind == "walk")), key=lambda q: q.y1): d.polygon([tuple(to(c)) for c in q.corners()], fill=tone.get(q.kind, "#66747e") if q.y1 > .3 or p.land is not None else "#39434b", outline="#15191d")
    put = []
    for i, b in enumerate(p.loot):
        x, z = to((b.x, b.z)); col = COLOURS[b.kind]; r = 8 if p.land is not None else 0
        if r: d.ellipse([x - r, z - r, x + r, z + r], fill=col, outline="black")
        else: d.polygon([tuple(to(c)) for c in b.corners()], fill=col, outline="black"); f, o = to(b.world((0, -b.d))), to(b.world((0, -b.d - .8))); d.line([tuple(f), tuple(o)], fill=col, width=3)
        left = x > width - 260; at = [x - 12 if left else x + 12, z]
        while any(abs(at[0] - u) < 230 and abs(at[1] - v) < 21 for u, v in put): at[1] += 4      # labels don't lie on each other
        put.append(tuple(at)); text(d, at, f"{i} {b.kind}" + ("" if abs(b.floor) < .5 or p.land is not None else f" ({b.floor:+.1f})"), 20, col, anchor="rm" if left else "lm")
    return im


def sheet(p, grid=False, cols=5, only=None, top=True, px=PX):
    ids = only or range(len(p.loot)); rows = -(-len(ids) // cols); a = whole(p, cols * px) if top else Image.new("RGB", (cols * px, 0)); im = Image.new("RGB", (cols * px, a.height + rows * px), "#101316"); im.paste(a, (0, 0))
    for n, i in enumerate(ids): im.paste(tile(p, i, grid=grid, px=px), (n % cols * px, a.height + n // cols * px))
    return im


if __name__ == "__main__":
    args = [v for v in sys.argv[1:] if not v.startswith("--")]; p = Place(args[0], False)
    if "--keep" not in sys.argv: views(args[0], p)
    out = args[1] if len(args) > 1 else str(SEEN / f"plan_{args[0]}.jpg"); sheet(p, "--grid" in sys.argv).save(out, quality=88); print(out)
