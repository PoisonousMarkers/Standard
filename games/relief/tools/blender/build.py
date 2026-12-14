"""Build RELIEF models: python build.py [names...] [--preview] [--out DIR]

Uses the bpy module (pip install bpy) or Blender itself:
    blender -b -P games/relief/tools/blender/build.py -- lantern bed --preview

With no names, builds everything. Output: games/relief/assets/models/<name>.glb
Previews (with --preview): <out>/../previews/<name>.png or --preview-dir.
"""
import argparse
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import bpy  # noqa: E402

import core  # noqa: E402
import materials  # noqa: E402,F401  (registers recipes)
import props  # noqa: E402
import kit  # noqa: E402
import keepers  # noqa: E402

REPO_MODELS = os.path.normpath(os.path.join(HERE, "..", "..", "assets", "models"))

ASSETS = {}
for module in (props, kit, keepers):
    ASSETS.update(getattr(module, "ASSETS", {}))


def build_one(name, out_dir, preview_dir=None, samples=16):
    spec = ASSETS[name]
    fn, opts = (spec if isinstance(spec, tuple) else (spec, {}))
    t0 = time.time()
    core.reset_scene()
    col = core.begin_asset(name, seed=hash(name) & 0xFFFF)
    fn()
    core.apply_all(col, smooth_angle=opts.get("smooth", 40))
    root, parts = core.join_parts(col, name)
    objs = list(parts.values())
    core.decimate_to(objs, opts.get("max_tris", 6000))
    core.bake_asset(objs, size=opts.get("atlas", 1024), samples=samples, name=name,
                    ao=opts.get("ao", True))
    path = os.path.join(out_dir, name + ".glb")
    core.export_glb(objs, path, jpeg_quality=opts.get("jpeg", 88))
    tris = core.tri_count(objs)
    kb = os.path.getsize(path) // 1024
    print(f"[relief-art] {name}: {tris} tris, {kb} KB, {time.time() - t0:.1f}s -> {path}", flush=True)
    if preview_dir:
        import preview
        preview.render(objs, os.path.join(preview_dir, name + ".png"), opts.get("view", {}))
    return tris, kb


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("names", nargs="*")
    ap.add_argument("--out", default=REPO_MODELS)
    ap.add_argument("--preview", action="store_true")
    ap.add_argument("--preview-dir", default=None)
    ap.add_argument("--samples", type=int, default=16)
    ap.add_argument("--list", action="store_true")
    a = ap.parse_args(argv)
    if a.list:
        print("\n".join(sorted(ASSETS)))
        return
    names = a.names or sorted(ASSETS)
    pdir = (a.preview_dir or os.path.join(a.out, "..", "..", "previews")) if a.preview else None
    report = {}
    for n in names:
        report[n] = build_one(n, a.out, pdir, a.samples)
    for n, (t, kb) in report.items():
        print(f"{n:16s} {t:6d} tris {kb:6d} KB")


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    main(argv)
