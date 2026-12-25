"""python run_designs.py bell runner ... [--draft] [--views front,back] : build designs and render them into out/"""
import os
import sys
import time
import traceback

import figure as F
import designs

names = [a for a in sys.argv[1:] if a in designs.ALL] or list(designs.ALL)
draft = "--draft" in sys.argv
views = sys.argv[sys.argv.index("--views") + 1].split(",") if "--views" in sys.argv else ["front", "back"]
out = os.environ.get("OUT", "out")
os.makedirs(out, exist_ok=True)
SHOT = dict(front=dict(turn=0), back=dict(turn=180), q=dict(turn=28, rise=.10), bq=dict(turn=180 + 28, rise=.14),
            head=dict(turn=24, rise=.06, centre=(0, 0, 1.56), span=.62), headback=dict(turn=205, rise=.12, centre=(0, 0, 1.50), span=.72))
for n in names:
    t = time.time()
    try:
        designs.ALL[n]()
        F.studio()
        tris = sum(len(f.vertices) - 2 for q in F.S.parts.values() for o in q["objs"] for f in o.data.polygons)
        print(f"[{n}] built {time.time() - t:.0f}s tris={tris}", flush=True)
        for v in views:
            F.shot(f"{out}/{n}_{v}.png", size=(560, 800) if draft else (1200, 1700), samples=14 if draft else 64, **SHOT[v])
        print(f"[{n}] done {time.time() - t:.0f}s", flush=True)
    except Exception:
        traceback.print_exc()
