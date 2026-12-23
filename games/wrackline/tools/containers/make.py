#!/usr/bin/env python3
"""The containers of assets/data/containers.json as models.

    /path/to/python-with-bpy tools/containers/make.py look wood_crate,steel_drum [--out DIR] [--samples 10] [--shot 0]
    ... tools/containers/make.py bake wood_crate [--size 2048] [--samples 8] [--out assets/models/props]
"""
import importlib
import sys
import time

import box as B

WHERE = dict(wood_crate="loose", steel_drum="loose", sealed_case="sealed", safe="sealed", stores_box="steelbox", cargo_box="steelbox", crew_locker="cabinets",
             switch_cabinet="cabinets", wall_box="cabinets", medicine_box="cabinets", tool_drawers="drawers", chart_drawers="drawers")
arg = lambda n, d: sys.argv[sys.argv.index(n) + 1] if n in sys.argv else d  # noqa: E731


def build(kind):
    B.begin(sum(map(ord, kind)) % 97)
    getattr(importlib.import_module(WHERE[kind]), kind)()
    print(f"[{kind}] {B.triangles()} triangles")
    return B.check(kind)


def main():
    for kind in sys.argv[2].split(","):
        t = time.time()
        build(kind)
        if sys.argv[1] == "look":
            only = arg("--shot", None)
            shots = importlib.import_module(WHERE[kind]).SHOTS[kind]
            shots = shots if only is None else [shots[int(only)]]
            B.look(kind, f"{arg('--out', '/tmp')}/{kind}.jpg", shots, samples=int(arg("--samples", 10)))
        elif sys.argv[1] == "bake":
            import bake
            bake.run(kind, arg("--out", B.os.path.join(B.GAME, "assets/models/props")), int(arg("--size", 2048)), int(arg("--samples", 8)))
        print(f"  {time.time() - t:.0f} s", flush=True)


if __name__ == "__main__":
    main()
