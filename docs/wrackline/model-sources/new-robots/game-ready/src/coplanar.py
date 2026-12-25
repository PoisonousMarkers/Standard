"""python coplanar.py <robot>...: faces of the finished file that lie in one plane on top of each other, and so would flicker. Positions in the game's space."""
import sys

import bpy  # noqa: F401
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

sys.argv, names = sys.argv[:1], sys.argv[1:]
from check import OUT, array, load  # noqa: E402

N, NEAR = 60000, 4e-4
for r in names:
    j, blob = load(OUT + r + ".glb")
    T, who = [], []
    for n in j["nodes"]:
        if "mesh" in n:
            for p in j["meshes"][n["mesh"]]["primitives"]:
                co, ix = array(j, blob, p["attributes"]["POSITION"]), array(j, blob, p["indices"])
                T.append(co[ix.reshape(-1, 3)])
                who += [n["name"]] * (len(ix) // 3)
    T = np.concatenate(T).astype(np.float64)
    nrm = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0])
    ar = np.linalg.norm(nrm, axis=1) / 2
    nrm /= np.maximum(ar[:, None] * 2, 1e-12)
    tree = BVHTree.FromPolygons([Vector(p) for p in T.reshape(-1, 3)], np.arange(len(T) * 3).reshape(-1, 3).tolist())
    g = np.random.default_rng(1)
    k, u, v = g.choice(len(T), N, p=ar / ar.sum()), g.random(N), g.random(N)
    f = u + v > 1
    u[f], v[f] = 1 - u[f], 1 - v[f]
    P = T[k, 0] + (T[k, 1] - T[k, 0]) * u[:, None] + (T[k, 2] - T[k, 0]) * v[:, None]
    found = {}
    for q, i in zip(P, k):
        n, q = Vector(nrm[i]), Vector(q)
        for at, m, o, d in tree.find_nearest_range(q, NEAR):
            if o == i or m.dot(n) < .999:
                continue
            w = at - q
            if (w - n * w.dot(n)).length > 2e-6 or tree.ray_cast(q + n * 1e-3, n, .02)[0] is not None:
                continue
            key = tuple(sorted((who[i], who[o])))
            c, s = found.get(key, (0, Vector()))
            found[key] = (c + 1, s + q)
            break
    print(r, "clean" if not found else "")
    for key, (c, s) in sorted(found.items(), key=lambda x: -x[1][0])[:12]:
        print(f"   {c / N * ar.sum() * 1e4 / 2:7.1f} cm2  {key[0]} / {key[1]}  around {[round(x, 2) for x in s / c]}")
