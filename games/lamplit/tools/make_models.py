#!/usr/bin/env python3
"""LAMPLIT: builds the harbour diorama's models with Blender's Python API (the PyPI `bpy`
module, Blender 5.x; needs a matching Python, e.g. 3.13), bakes their procedural materials
into textures and exports each one as binary glTF into assets/models/.

    python make_models.py <outdir>                    build + bake + export + verify, all models
    python make_models.py <outdir> --only boat,quay   a subset
    python make_models.py <outdir> --fast             half-size textures, few samples (iterating)
    python make_models.py <outdir> --previews DIR     also render DIR/<model>.png (Cycles, CPU)
    python make_models.py --verify <outdir>           check names, sizes and budgets only
    python make_models.py --sheet DIR out.png         contact sheet from DIR's previews (Pillow)
    python make_models.py <outdir> --jobs 3           build models in parallel processes
    python make_models.py <outdir> --res-scale 2      scale every texture size

Setup once (no Blender install needed):
    uv venv /tmp/bpyenv --python 3.13 && uv pip install --python /tmp/bpyenv/bin/python bpy numpy pillow
    /tmp/bpyenv/bin/python games/lamplit/tools/make_models.py games/lamplit/assets/models

A full build takes about 15 minutes on four cores with --jobs 4 (most of it baking ambient
occlusion). Texture sizes are per model (512 for a candle shelf, 1024 for a house, 2048 for
the hill); --res-scale 2 doubles them all, at four times the file size and video memory.

The kit (geometry primitives, materials, baking, export) is modelkit.py; the models are in
models_lamps.py (the small lamp tiers and the star), models_landmarks.py (beacon, lighthouse,
star kiln), models_houses.py, models_set.py (quay, pier, hill, rock) and models_props.py.

Conventions (engine / glTF axes): metres, +Y up, every model faces -Z (its "front": house
doors, the quay's water side, a boat's bow), +X is the model's right. Origin at the base
centre (y = 0 is the floor / the waterline), except where a builder says so (wall-mounted
lamps: the wall contact point; lantern_string: its left end). The game (src/main.cpp) turns
most props by 180 degrees so their fronts face the camera.

Node names are the contract with main.cpp:
    glow, glow_0, glow_1 ...   parts that light up (flames, lamp glass, windows). The game
                               drives their emissive colour and strength; their texture is
                               both base colour and emissive map.
    walls, roof, hull          parts the game may tint per instance: their texture is neutral
                               detail and the colour is the material's base colour factor.
Everything else is the body (one node named after the model).

CONTRACT below is what main.cpp relies on: each model's nodes and its bounding box (from the
first, low-poly set). --verify fails if a model's nodes differ or its box moved by more than
the tolerance, so a rebuilt model still fits where the game puts it.
"""
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

# name: (nodes, min xyz, max xyz) in glTF axes
CONTRACT = {
    "barrel": (["barrel"], (-0.33, 0.00, -0.33), (0.33, 0.91, 0.33)),
    "beacon": (["beacon", "glow"], (-0.57, 0.00, -0.56), (0.54, 2.80, 0.56)),
    "boat": (["boat", "hull"], (-0.78, -0.30, -1.76), (0.78, 2.60, 1.61)),
    "buoy": (["buoy"], (-0.51, -0.35, -0.50), (0.51, 1.38, 0.50)),
    "candle_shelf": (["candle_shelf", "glow"], (-0.47, 0.00, -0.25), (0.47, 0.71, 0.00)),
    "crate": (["crate"], (-0.31, 0.00, -0.31), (0.31, 0.62, 0.31)),
    "hill": (["hill"], (-22.00, 0.00, 0.00), (22.00, 10.90, 14.15)),
    "house_a": (["house_a", "glow_0", "glow_1", "glow_2", "glow_3", "roof", "walls"],
                (-1.41, 0.00, -1.78), (1.41, 5.64, 1.58)),
    "house_b": (["house_b", "glow_0", "glow_1", "glow_2", "roof", "walls"],
                (-1.69, 0.00, -1.68), (1.69, 4.24, 1.53)),
    "house_c": (["house_c", "glow_0", "glow_1", "glow_2", "glow_3", "roof", "walls"],
                (-1.50, 0.00, -1.78), (1.50, 5.56, 1.44)),
    "house_d": (["house_d", "glow_0", "glow_1", "glow_2", "glow_3", "roof", "walls"],
                (-1.60, 0.00, -1.73), (1.60, 4.65, 1.48)),
    "lantern_string": (["lantern_string", "glow_0", "glow_1"], (0.00, -1.15, -0.21), (3.00, 0.01, 0.21)),
    "lighthouse": (["lighthouse", "glow"], (-1.35, 0.00, -1.28), (1.35, 9.15, 1.28)),
    "match_pot": (["match_pot", "glow"], (-0.22, 0.00, -0.22), (0.22, 0.83, 0.22)),
    "oil_lamp": (["oil_lamp", "glow"], (-0.09, 0.12, -0.50), (0.09, 0.54, 0.00)),
    "pier": (["pier"], (-1.05, -0.80, -4.15), (1.05, 1.18, 4.00)),
    "pine": (["pine"], (-0.89, 0.00, -1.01), (0.92, 3.57, 1.03)),
    "quay": (["quay"], (-2.00, -0.71, -4.09), (2.00, 1.43, 4.00)),
    "quay_steps": (["quay_steps"], (-2.01, -0.71, -4.91), (2.00, 1.43, 4.00)),
    "rock_outcrop": (["rock_outcrop"], (-3.85, -3.11, -4.13), (4.09, 1.60, 3.09)),
    "rope_coil": (["rope_coil"], (-0.31, 0.00, -0.30), (0.58, 0.28, 0.30)),
    "star": (["glow"], (-0.50, -0.50, -0.12), (0.50, 0.50, 0.12)),
    "star_kiln": (["star_kiln", "glow"], (-1.36, -0.01, -1.36), (1.36, 4.04, 1.35)),
    "street_lamp": (["street_lamp", "glow"], (-0.24, 0.00, -0.24), (0.24, 3.64, 0.24)),
}

# How far a model's box may differ from the contract, metres (default, then per model).
TOLERANCE = 0.12
TOLERANCES = {"hill": 0.8, "rock_outcrop": 0.5, "lighthouse": 0.2, "star_kiln": 0.2, "boat": 0.2, "pier": 0.2}

# How many of each the game places (main.cpp buildDiorama): for the scene's triangle total.
INSTANCES = {"quay": 5, "quay_steps": 1, "hill": 1, "pier": 1, "house_a": 2, "house_b": 1, "house_c": 2,
             "house_d": 2, "candle_shelf": 7, "oil_lamp": 7, "street_lamp": 8, "lantern_string": 7,
             "match_pot": 10, "crate": 4, "barrel": 3, "rope_coil": 2, "boat": 3, "buoy": 3, "beacon": 1,
             "rock_outcrop": 1, "lighthouse": 1, "star_kiln": 1, "star": 30, "pine": 0}
TRI_BUDGET = 60000          # per model
SCENE_TRI_BUDGET = 900000   # all instances


def builders():
    import models_houses
    import models_lamps
    import models_landmarks
    import models_props
    import models_set
    out = {}
    for mod in (models_lamps, models_landmarks, models_set, models_houses, models_props):
        out.update(mod.BUILDERS)
    return out


def verify(outdir, names=None):
    import modelkit as K
    names = names or sorted(CONTRACT)
    bad = 0
    total_kb, scene_tris = 0.0, 0
    for name in names:
        path = os.path.join(outdir, name + ".glb")
        if not os.path.exists(path):
            print(f"{name:15s} MISSING")
            bad += 1
            continue
        info = K.glb_info(path)
        nodes, lo, hi = CONTRACT[name]
        tol = TOLERANCES.get(name, TOLERANCE)
        problems = []
        if sorted(info["nodes"]) != sorted(nodes):
            problems.append(f"nodes {sorted(info['nodes'])} != {sorted(nodes)}")
        if info["prims"] != len(info["nodes"]):
            problems.append(f"{info['prims']} primitives for {len(info['nodes'])} nodes (one material per node)")
        for i, ax in enumerate("xyz"):
            if abs(info["min"][i] - lo[i]) > tol:
                problems.append(f"min {ax} {info['min'][i]:.2f} (contract {lo[i]:.2f})")
            if abs(info["max"][i] - hi[i]) > tol:
                problems.append(f"max {ax} {info['max'][i]:.2f} (contract {hi[i]:.2f})")
        if info["tris"] > TRI_BUDGET:
            problems.append(f"{info['tris']} tris > {TRI_BUDGET}")
        size = [info["max"][i] - info["min"][i] for i in range(3)]
        total_kb += info["kb"]
        scene_tris += info["tris"] * INSTANCES.get(name, 1)
        print(f"{name:15s} {info['kb']:7.0f} KB {info['tris']:6d} tris  {size[0]:.2f} x {size[1]:.2f} x {size[2]:.2f}"
              f"  min ({info['min'][0]:.2f},{info['min'][1]:.2f},{info['min'][2]:.2f})"
              f" max ({info['max'][0]:.2f},{info['max'][1]:.2f},{info['max'][2]:.2f})"
              f"  {'ok' if not problems else 'PROBLEM'}")
        for p in problems:
            print(f"{'':15s}   {p}")
        bad += 1 if problems else 0
    print(f"\n{len(names)} models, {total_kb / 1024:.1f} MB, {scene_tris} triangles in the scene"
          f" (budget {SCENE_TRI_BUDGET}), {bad} with problems")
    if len(names) == len(CONTRACT) and scene_tris > SCENE_TRI_BUDGET:
        bad += 1
    return bad


def sheet(prev_dir, png, cols=6, cell=(500, 400)):
    from PIL import Image
    names = [n for n in sorted(CONTRACT) if os.path.exists(os.path.join(prev_dir, n + ".png"))]
    rows = (len(names) + cols - 1) // cols
    out = Image.new("RGB", (cols * cell[0], rows * cell[1]), (20, 22, 28))
    for i, n in enumerate(names):
        im = Image.open(os.path.join(prev_dir, n + ".png")).convert("RGB")
        im.thumbnail(cell)
        x = (i % cols) * cell[0] + (cell[0] - im.width) // 2
        y = (i // cols) * cell[1] + (cell[1] - im.height) // 2
        out.paste(im, (x, y))
    out.save(png)
    print("wrote", png)


def opt(argv, flag, default=None):
    return argv[argv.index(flag) + 1] if flag in argv else default


def main(argv):
    if not argv:
        print(__doc__)
        sys.exit(2)
    if argv[0] == "--verify":
        sys.exit(1 if verify(argv[1]) else 0)
    if argv[0] == "--sheet":
        sheet(argv[1], argv[2])
        return
    outdir = argv[0]
    os.makedirs(outdir, exist_ok=True)
    only = opt(argv, "--only")
    names = only.split(",") if only else list(CONTRACT)
    jobs = int(opt(argv, "--jobs", "1"))
    if jobs > 1 and len(names) > 1:
        # one process per model, `jobs` at a time (each bake already uses every core, so this
        # mostly helps the single-threaded parts: building meshes, unwrapping, packing)
        rest = [a for a in argv[1:] if a not in ("--only", only, "--jobs", str(jobs))]
        queue, running, failed = list(names), [], []
        while queue or running:
            while queue and len(running) < jobs:
                n = queue.pop(0)
                running.append((n, subprocess.Popen([sys.executable, __file__, outdir, "--only", n, *rest],
                                                    stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)))
            time.sleep(1.0)
            for n, p in list(running):
                if p.poll() is not None:
                    running.remove((n, p))
                    print(f"{n}: {'done' if p.returncode == 0 else 'FAILED'}", flush=True)
                    if p.returncode:
                        failed.append(n)
        bad = verify(outdir, names)
        sys.exit(1 if (bad or failed) else 0)

    import modelkit as K
    K.FAST = "--fast" in argv
    K.VERBOSE = "--verbose" in argv
    K.RES_SCALE = float(opt(argv, "--res-scale", "0.5" if K.FAST else "1.0"))
    prev = opt(argv, "--previews")
    tex = opt(argv, "--tex")
    for d in (prev, tex):
        if d:
            os.makedirs(d, exist_ok=True)
    table = builders()
    for n in names:
        t0 = time.time()
        M = table[n]()
        path = M.export(outdir, tex_dir=tex)
        if prev:
            K.preview(path, os.path.join(prev, n + ".png"), view=getattr(M, "view", (0.62, 1.0, 0.42)),
                      glow_colors=getattr(M, "glow_preview", None), fov=getattr(M, "fov", 30.0))
        print(f"{n}: {time.time() - t0:.0f}s", flush=True)
    sys.exit(1 if verify(outdir, names) else 0)


if __name__ == "__main__":
    main(sys.argv[1:])
