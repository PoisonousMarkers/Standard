"""Hollow Orchard model builder.

    python build.py [--only a,b] [--out DIR] [--samples N] [--res N] [--no-render] [--detail 0|1|2] [--list]

Each model is built from code in a fresh scene, exported as GLB to OUT/models/<name>.glb and
rendered (Cycles) to OUT/previews/<name>.png. OUT/manifest.json collects sizes and triangle counts.
"""
import json
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bloom  # noqa: E402
import common as K  # noqa: E402
import fauna  # noqa: E402
import flora  # noqa: E402
import hands  # noqa: E402
import paint  # noqa: E402
import props  # noqa: E402
import tools  # noqa: E402

REGISTRY = {}
for mod in (fauna, flora, tools, props, hands):
    REGISTRY.update(mod.MODELS)

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]


def arg(flag, default=None):
    return argv[argv.index(flag) + 1] if flag in argv else default


ONLY = [s for s in (arg("--only", "") or "").split(",") if s]
OUT = os.path.abspath(arg("--out", os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")))
K.OUT = OUT
SAMPLES = int(arg("--samples", "64"))
RES = int(arg("--res", "1000"))
bloom.DETAIL = int(arg("--detail", "0"))          # 1 and 2: simpler leaves and flowers, input to lods.py
RENDER = "--no-render" not in argv

if "--list" in argv:
    print("\n".join(REGISTRY))
    sys.exit(0)

names = ONLY or list(REGISTRY)
man_path = os.path.join(OUT, "manifest.json")
manifest = json.load(open(man_path)) if os.path.exists(man_path) else {}

for name in names:
    spec = REGISTRY[name]
    t0 = time.time()
    K.reset()
    stage_kw = spec.get("stage", {})
    K.setup_stage(**stage_kw)
    objs = spec["build"]()
    if not isinstance(objs, (list, tuple)):
        objs = [objs]
    if spec.get("ground", True):
        K.ground_offset(objs)
    if spec.get("paint", True):
        body = K.join(objs, name)
        paint.bake_atlas(body, name, os.path.join(OUT, "textures"), res=spec.get("tex", 1024))
        objs = [body]
    mn, mx = K.bounds(objs)
    K.export_glb(objs, os.path.join(OUT, "models", name + ".glb"))
    tris = sum(K.tri_count(o) for o in objs)
    mats = sorted({s.material.name for o in objs for s in o.material_slots if s.material})
    # glTF axes: x, z(up), -y
    manifest[name] = {
        "size_m": [round(mx.x - mn.x, 3), round(mx.z - mn.z, 3), round(mx.y - mn.y, 3)],
        "triangles": tris,
        "materials": mats,
        "group": spec.get("group", ""),
        "note": spec.get("note", ""),
    }
    if RENDER:
        extra = spec.get("extra")
        if extra:
            extra(objs)
        K.render(objs, os.path.join(OUT, "previews", name + ".png"), res=(RES, RES), samples=SAMPLES,
                 **spec.get("cam", {}))
    print(f"[{name}] tris={tris} size={manifest[name]['size_m']} {time.time() - t0:.1f}s", flush=True)
    json.dump(manifest, open(man_path, "w"), indent=1)
