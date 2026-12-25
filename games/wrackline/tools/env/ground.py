"""Where the ground of the whole map is hard: concrete, steel and roads, against silt, sand and weed.

`python ground.py` writes assets/sites/flats.hard.png (format in ENVIRONMENTS.md) out of the sites' models and
flats.layers.png. Run it after a site or the land has changed. Footprints, tyre tracks, dust and steps go by it.
"""
import json, math, struct, sys
from pathlib import Path
import numpy as np
from PIL import Image
from scipy.ndimage import map_coordinates

GAME = Path(__file__).resolve().parents[2]
SIZE, CELL = 900.0, 0.25
N = int(SIZE / CELL)
SITES = dict(causeway=(450, 75, 5), marigold=(690, 215, 3), pumphouse=(215, 290, 0), ponds=(520, 385, -2), **{"cable-halls": (280, 520, -4)}, keelyard=(660, 590, -6), outfall=(430, 775, -8))
SOFT = {"silt", "sand", "deep", "drift", "rim", "weed"}
TYPES = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}


def parts(path):
    """(name, points, triangles) of every part of a GLB without node transforms, as kit.py writes them."""
    b = path.read_bytes(); n = struct.unpack("<I", b[12:16])[0]; j = json.loads(b[20:20 + n]); body = b[28 + n:]
    def read(i):
        a = j["accessors"][i]; v = j["bufferViews"][a["bufferView"]]; wide = {"SCALAR": 1, "VEC3": 3}[a["type"]]
        assert "byteStride" not in v
        return np.frombuffer(body, TYPES[a["componentType"]], a["count"] * wide, v.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(-1, wide)
    for node in j["nodes"]:
        if "mesh" not in node: continue
        assert not {"matrix", "translation", "rotation", "scale"} & set(node), node["name"]
        for p in j["meshes"][node["mesh"]]["primitives"]:
            yield j["materials"][p["material"]]["name"], read(p["attributes"]["POSITION"]).astype(float), read(p["indices"]).reshape(-1, 3).astype(int)


def main():
    layers = Image.open(GAME / "assets/sites/flats.layers.png").convert("RGBA").split()[3]  # the road
    hard = np.asarray(layers.resize((N, N), Image.BILINEAR), float) > 127
    land = np.fromfile(GAME / "assets/sites/flats.height", "<u2").astype(float) / 65535 * 32 - 16; land = land.reshape(math.isqrt(len(land)), -1)
    for key, at in SITES.items():
        site = json.loads("\n".join(l for l in (GAME / f"assets/sites/{key}.json").read_text().splitlines() if not l.strip().startswith("//")))
        x0, x1, z0, z1 = site["bounds"]
        i0, i1, k0, k1 = [int(round(v / CELL)) for v in (x0 + at[0], x1 + at[0], z0 + at[1], z1 + at[1])]
        # The highest thing you could stand on in each cell, no higher than the ground there: what lies on it is not it.
        ground = np.full((k1 - k0, i1 - i0), -99.0)
        cx = (np.arange(i1 - i0) + 0.5) * CELL + x0; cz = (np.arange(k1 - k0) + 0.5) * CELL + z0
        for s in site["solids"]:
            if s.get("kind") != "ground": continue
            (a, _, c), (b, y, d) = s["lo"], s["hi"]
            box = ground[np.ix_((cz >= c) & (cz <= d), (cx >= a) & (cx <= b))]
            ground[np.ix_((cz >= c) & (cz <= d), (cx >= a) & (cx <= b))] = np.maximum(box, y)
        # The flats run on through every place (seams.py): what a place brings itself lies on or under them.
        g = (len(land) - 1) / SIZE; top = map_coordinates(land, np.meshgrid((cz + at[1]) * g, (cx + at[0]) * g, indexing="ij"), order=1) - at[2]
        top[np.abs(top - ground) > 0.45] = -99.0; soft = (top > -90) & ~hard[k0:k1, i0:i1]
        for name, P, T in parts(GAME / f"assets/models/env/site_{key}.glb"):
            A, B, C = P[T[:, 0]], P[T[:, 1]], P[T[:, 2]]
            up = np.cross(B - A, C - A)[:, 1]
            for a, b, c in zip(A[up > 0], B[up > 0], C[up > 0]):
                lo = np.minimum(np.minimum(a, b), c); hi = np.maximum(np.maximum(a, b), c)
                u0, u1 = np.searchsorted(cx, [lo[0], hi[0]]); w0, w1 = np.searchsorted(cz, [lo[2], hi[2]])
                if u0 == u1 or w0 == w1: continue
                X, Z = np.meshgrid(cx[u0:u1], cz[w0:w1])
                det = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2])
                if abs(det) < 1e-9: continue
                u = ((b[2] - c[2]) * (X - c[0]) + (c[0] - b[0]) * (Z - c[2])) / det
                v = ((c[2] - a[2]) * (X - c[0]) + (a[0] - c[0]) * (Z - c[2])) / det
                y = u * a[1] + v * b[1] + (1 - u - v) * c[1]
                box = np.s_[w0:w1, u0:u1]
                inside = (u >= -1e-6) & (v >= -1e-6) & (u + v <= 1 + 1e-6) & (np.abs(y - ground[box]) < 0.45) & (y > top[box] + 1e-4)
                top[box] = np.where(inside, y, top[box]); soft[box] = np.where(inside, name in SOFT, soft[box])
        seen = top > -90
        hard[k0:k1, i0:i1] = np.where(seen, ~soft, ground > -90)
        print(f"{key}: hard {hard[k0:k1, i0:i1].mean():.0%}, no model over {1 - seen.mean():.0%}")
    Image.fromarray((hard * 255).astype(np.uint8)).convert("1").save(GAME / "assets/sites/flats.hard.png")


if __name__ == "__main__":
    main()
