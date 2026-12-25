"""Build, export and preview the mockups.

    python build.py [--only drover,picker] [--out DIR] [--tex 2048] [--samples 64] [--half] [--views hero,front,side,back]

Writes models/<name>.glb, textures/<name>_basecolor.png, previews/<name>_<view>.png and manifest.json.
"""
import json
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit  # noqa: E402
import stage  # noqa: E402
from build_index import REG  # noqa: E402

argv = sys.argv[1:]


def arg(flag, default):
    return argv[argv.index(flag) + 1] if flag in argv else default


OUT = os.path.abspath(arg("--out", "/home/user/work/out"))
names = [n for n in arg("--only", "").split(",") if n] or list(REG)
views = [v for v in arg("--views", "hero,front,side,back").split(",") if v]
samples, div = int(arg("--samples", "64")), 2 if "--half" in argv else 1
# picture sizes (hero, other views) for each model-sheet layout; sheet.py puts them together
SIZES = {"tall": ((1200, 1200), (712, 394)), "wide": ((1920, 760), (634, 432)), "inset": ((712, 394), (712, 394))}
mpath = os.path.join(OUT, "manifest.json")

for n in names:
    t = time.time()
    spec = REG[n]
    kit.reset()
    spec["build"]()
    extra, objs = kit.assemble(n, OUT, tex=int(arg("--tex", spec.get("tex", 2048))), scale=spec.get("scale", 1.0),
                               line=spec.get("line"), ground=spec.get("ground", True))
    kit.export(extra, objs, os.path.join(OUT, "models", n + ".glb"))
    lo, hi = kit.bounds(objs)
    man = json.load(open(mpath)) if os.path.exists(mpath) else {}
    man[n] = dict(size_m=[round(hi.x - lo.x, 2), round(hi.z - lo.z, 2), round(hi.y - lo.y, 2)], triangles=kit.tris(objs),
                  parts=[o.name for o in objs], markers=[o.name for o in extra[1:]])
    json.dump(man, open(mpath, "w"), indent=1)
    t1 = time.time()
    for v in views:
        w, h = SIZES[spec.get("layout", "tall")][v != "hero"]
        res = (w // div, h // div)
        stage.shot(objs, os.path.join(OUT, "previews", f"{n}_{v}.png"), v, res, samples, spec)
    print(f"[{n}] {man[n]['size_m']} tris={man[n]['triangles']} build {t1 - t:.0f}s render {time.time() - t1:.0f}s", flush=True)
