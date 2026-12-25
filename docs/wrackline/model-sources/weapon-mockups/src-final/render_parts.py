"""python render_parts.py halyard_barrel_muffled_1,halyard_sight[,...] [--draft|--quick|--final] [--on] [--views right,left,front,back,top,low] [--out DIR]
Names may be the start of a name; "halyard", "scupper", "bodkin" or "all" work too.
no option: picture of the part alone. --on: mounted on its gun, the standard part of that slot taken off. --views: plain grey views for Tripo.
Prints the size against the game's own part (sizes.json) so that nothing outgrows its room."""
import json
import math
import os
import sys
import time

import bpy
from mathutils import Matrix, Vector

import guns_c as G
import real as R

arg = lambda n, d=None: sys.argv[sys.argv.index(n) + 1] if n in sys.argv else d  # noqa: E731
HERE = os.path.dirname(os.path.abspath(__file__))
SIZES = json.load(open(os.path.join(HERE, "sizes.json")))
VIEWS = {"picture": (-1, -.62, .30), "left": (1, 0, .02), "right": (-1, 0, .02), "front": (0, -1, .04), "back": (0, 1, .04), "top": (0, -.02, 1),
         "low": (-.7, -.9, -.45), "rear": (-1, .62, .30), "high": (.75, .85, .75)}
FAMILY = {}
for f in ("halyard", "halyard_b", "scupper", "scupper_b", "bodkin"):
    if os.path.exists(os.path.join(HERE, f"parts_{f}.py")):
        FAMILY[f] = __import__("parts_" + f)
ALL = {k: (f, fn) for f, m in FAMILY.items() for k, fn in m.PARTS.items()}


def game_name(n):
    return n[:-2] if n.endswith("_2") else n


def slot_of(n):
    return n.split("_")[1]


def build(n, on):
    f, fn = ALL[n]
    m = FAMILY[f]
    R.begin()
    if on:
        G.GUNS[m.GUN][0]()
        for o in R.S.parts[slot_of(n)]["objs"]:
            bpy.data.objects.remove(o)
        R.S.parts[slot_of(n)]["objs"] = []
        if n.startswith("scupper_barrel_short"):      # the front half of the hand rest comes off with the short barrels
            for o in R.S.parts["foretip"]["objs"]:
                bpy.data.objects.remove(o)
            R.S.parts["foretip"]["objs"] = []
    R.part("attachment", (0, 0, 0), "body")
    fn()
    new = [o for k, p in R.S.parts.items() if k.startswith("attachment") for o in p["objs"]]
    P = [v.co.copy() for o in new for v in o.data.vertices]
    if on:
        for o in new:
            o.data.transform(Matrix.Translation(m.SLOT[slot_of(n)]))
    return P


def check(n, P):
    g, out = SIZES[game_name(n)], []
    for i, ax in enumerate("xyz"):
        lo, hi = min(p[i] for p in P), max(p[i] for p in P)
        a, b = g[ax]
        flag = "" if lo > a - .004 and hi < b + .004 else "  <-- outgrows the game's part"
        out.append(f"  {ax}: {lo:.4f}..{hi:.4f}  game {a:.4f}..{b:.4f}{flag}")
    return "\n".join(out)


if __name__ == "__main__":
    names = [n for n in ALL if any(n.startswith(w) or w == "all" for w in sys.argv[1].split(","))]
    out, views, on = os.path.abspath(arg("--out", "out")), arg("--views"), "--on" in sys.argv
    os.makedirs(out, exist_ok=True)
    size, samples = ((700, 350), 12) if "--draft" in sys.argv else ((1000, 500), 20) if "--quick" in sys.argv else ((2000, 1000), 32) if "--final" in sys.argv else ((1400, 700), 20 if views else 56)
    for n in names:
        t = time.time()
        words = G.stencil
        if views:
            G.stencil = lambda *a, **k: None
        P = build(n, on)
        G.stencil = words
        print(f"[{n}]\n{check(n, P)}", flush=True)
        d = max(max(p[i] for p in P) - min(p[i] for p in P) for i in range(3))
        wear = G.GUNS[FAMILY[ALL[n][0]].GUN][4] if on else max(.10, min(.24, d * .6))
        if not views:
            R.render(os.path.join(out, n + ("_on" if on else "") + ".png"), view=(-1, -.30, .16) if on else VIEWS["picture"], size=size, samples=samples, scale=wear, floating=True)
        else:
            R.render("", scale=wear, floating=True, setup=True)
            for o in bpy.data.objects:
                if o.name in ("ground", "stones"):
                    o.hide_render = True
            sun = bpy.data.objects["sun"]
            sun.data.energy, sun.data.angle, sun.data.color = 2.2, math.radians(25), (1, .97, .93)
            for v in views.split(","):
                look = Vector(VIEWS[v]).normalized()
                q = Matrix.Rotation(math.radians(35), 4, "Z") @ -look
                sun.rotation_euler = Vector((q.x, q.y, q.z - .6)).to_track_quat("-Z", "Y").to_euler()
                R.render(os.path.join(out, f"{n}{'_on' if on else ''}_{v}.png"), view=look, size=(size[1], size[1]) if v in ("front", "back") else size, samples=samples, dof=False, lens=300)
        print(f"  {time.time() - t:.0f}s, {sum(len(f.vertices) - 2 for q in R.S.parts.values() for o in q['objs'] for f in o.data.polygons)} triangles", flush=True)
