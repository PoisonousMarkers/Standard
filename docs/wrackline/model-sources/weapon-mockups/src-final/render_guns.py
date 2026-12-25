"""python render_guns.py bodkin,gaff [--draft] [--views left,right,...] [--out DIR]

--draft, --mid, --final (2800 x 1400). Without --views: the picture, <gun>.png, same camera, light and ground as c_rifle.png.
With --views: clean views on plain grey for Tripo, <gun>_<view>.png, same as reference-match/match.py --plain (no words)."""
import math
import os
import sys
import time

import bpy
from mathutils import Matrix, Vector

import guns_c as G
import real as R

arg = lambda n, d=None: sys.argv[sys.argv.index(n) + 1] if n in sys.argv else d  # noqa: E731
VIEWS = {"picture": (-1, -.30, .16), "left": (1, 0, .02), "right": (-1, 0, .02), "front": (0, -1, .04), "back": (0, 1, .04), "top": (0, -.02, 1),
         "low": (-.7, -.9, -.45), "high": (.75, .85, .75), "other": (1, -.30, .16)}
draft, out, views = "--draft" in sys.argv, os.path.abspath(arg("--out", "out")), arg("--views")
os.makedirs(out, exist_ok=True)
for name in (sys.argv[1].split(",") if sys.argv[1] != "all" else G.GUNS):
    t = time.time()
    fn, kind, tier, length, wear = G.GUNS[name]
    keep_words = G.stencil
    if views:
        G.stencil = lambda *a, **k: None
    R.begin()
    fn()
    G.stencil = keep_words
    size, samples = ((700, 350), 12) if draft else ((2800, 1400), 28) if "--final" in sys.argv else ((1400, 700), 16 if "--mid" in sys.argv else 20 if views else 56)
    if not views:
        d = R.render(os.path.join(out, name + ".png"), view=VIEWS["picture"], size=size, samples=samples, scale=wear, floating=True)
        n = sum(len(f.vertices) - 2 for q in R.S.parts.values() for o in q["objs"] for f in o.data.polygons)
        print(f"[{name}] width,length,height={d} plan={length} tris={n} {time.time() - t:.0f}s", flush=True)
        continue
    R.render("", scale=wear, floating=True, setup=True)
    for o in bpy.data.objects:
        if o.name in ("ground", "stones"):
            o.hide_render = True
    sun = bpy.data.objects["sun"]
    sun.data.energy, sun.data.angle, sun.data.color = 2.2, math.radians(25), (1, .97, .93)
    for v in views.split(","):
        look = Vector(VIEWS[v]).normalized()
        d = Matrix.Rotation(math.radians(35), 4, "Z") @ -look
        sun.rotation_euler = Vector((d.x, d.y, d.z - .6)).to_track_quat("-Z", "Y").to_euler()
        sz = (size[1], size[1]) if v in ("front", "back") else size
        R.render(os.path.join(out, f"{name}_{v}.png"), view=look, size=sz, samples=samples, dof=False, lens=300)
    print(f"[{name}] views {time.time() - t:.0f}s", flush=True)
