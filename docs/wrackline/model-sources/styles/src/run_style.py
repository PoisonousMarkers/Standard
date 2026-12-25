"""python run_style.py a [--only fighter,rifle] [--draft] : render style_a.py's models into out/a_<item>.png"""
import importlib
import json
import os
import sys
import time

import real as R

key = sys.argv[1]
mod = importlib.import_module("style_" + key)
draft = "--draft" in sys.argv
only = sys.argv[sys.argv.index("--only") + 1].split(",") if "--only" in sys.argv else ["fighter", "scout", "heavy", "rifle", "shotgun"]
# identical cameras for every style, so the comparison is fair
SHOT = {
    "fighter": dict(view=(-.62, -1, .26), size=(1400, 1050), scale=.9),
    "scout": dict(view=(-.62, -1, -.10), size=(1400, 1050), scale=.45, floating=True),
    "heavy": dict(view=(-.80, -1, .24), size=(1400, 1050), scale=1.3),
    "rifle": dict(view=(-1, -.30, .16), size=(1400, 700), scale=.22, floating=True),
    "shotgun": dict(view=(-1, -.30, .16), size=(1400, 700), scale=.22, floating=True),
}
here = os.path.dirname(os.path.abspath(__file__))
os.makedirs(os.path.join(here, "out"), exist_ok=True)
for item in only:
    t = time.time()
    R.begin()
    getattr(mod, item)()
    s = dict(SHOT[item])
    if draft:
        s["size"] = tuple(v // 2 for v in s["size"])
    p = os.path.join(here, "out", f"{key}_{item}{'_draft' if draft else ''}.png")
    dims = R.render(p, samples=12 if draft else 56, **s)
    n = sum(len(f.vertices) - 2 for q in R.S.parts.values() for o in q["objs"] for f in o.data.polygons)
    print(f"[{key} {item}] width,length,height={dims} tris={n} {time.time() - t:.0f}s", flush=True)
