#!/usr/bin/env python3
"""Make the distance models: <out>/models/lod/<name>_lod1.glb and _lod2.glb.

    python build.py --only <names> --out OUT                      full models
    python build.py --only <names> --out OUT/detail1 --detail 1 --no-render
    python build.py --only <names> --out OUT/detail2 --detail 2 --no-render
    python lods.py OUT [names]                                    (pip install meshoptimizer numpy)

Each one has the same parts in the same order as the full model, with fewer triangles and no textures:
the game puts the full model's materials on them. Leaves, flowers and twigs come from the detail builds,
which draw the same plant with simpler leaves and flowers, so a flower stays a whole five-petal flower at
any distance. Solid parts (bark) are simplified from the full model.
"""
import json
import struct
import sys
from pathlib import Path

import meshoptimizer
import numpy as np

PLANT = ("leaf", "blossom", "petal", "twig")      # parts with a detail build
SOLID = (0.22, 0.05)                              # share of a solid part's triangles kept at each level
FRUIT = (0.5, 0.2)                                # apples are small and round: any fewer and they shrink away
THIN = (0.6, 0.3)                                 # limbs of a bare tree: any fewer and its twigs float
# share of the leaves and flowers kept at the second level; the kept ones grow to cover the gaps
FAR_KEEP = {"apple_tree_spring": 0.36, "apple_tree_summer": 0.3, "apple_tree_autumn": 0.32, "old_grove_apple": 0.36,
            "apple_tree_tell": 0.4, "pear_tree": 0.45, "leaf_cluster_spring": 0.5, "leaf_cluster_summer": 0.24,
            "leaf_cluster_autumn": 0.26, "blossom_spray": 0.4}
# and at the first level, for leaves alone (spring clusters keep every flower)
NEAR_KEEP = {"leaf_cluster_summer": 0.7, "leaf_cluster_autumn": 0.75}
# hung on the grown trees by the thousand: these use the simplest leaves and flowers from the first level on
MANY = ("leaf_cluster_spring", "leaf_cluster_summer", "leaf_cluster_autumn", "blossom_spray")

COMPONENT = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
WIDTH = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}


def read_glb(path):
    data = path.read_bytes()
    length = struct.unpack("<I", data[12:16])[0]
    return json.loads(data[20 : 20 + length]), data[28 + length :]


def accessor(doc, blob, index):
    a = doc["accessors"][index]
    view = doc["bufferViews"][a["bufferView"]]
    kind, width = COMPONENT[a["componentType"]], WIDTH[a["type"]]
    assert view.get("byteStride", kind().itemsize * width) == kind().itemsize * width
    start = view.get("byteOffset", 0) + a.get("byteOffset", 0)
    return np.frombuffer(blob, kind, a["count"] * width, start).reshape(-1, width)


def pieces(tris, position):
    """The mesh's loose pieces: a list of triangle index arrays. Vertices at one spot count as joined."""
    _, spot = np.unique(np.round(position, 5), axis=0, return_inverse=True)
    corner = spot.ravel()[tris]
    root = np.arange(corner.max() + 1)
    while True:
        low = root[corner].min(axis=1)
        step = root.copy()
        for k in range(3):
            np.minimum.at(step, root[corner[:, k]], low)
            np.minimum.at(step, corner[:, k], low)
        step = step[step]
        if (step == root).all():
            break
        root = step
    label = root[corner[:, 0]]
    order = np.argsort(label, kind="stable")
    return np.split(order, np.nonzero(np.diff(label[order]))[0] + 1)


def simplify(tris, position, target, seams=True):
    """About `target` triangles. Texture seams hold back how far a piece can go: without them it
    shares one vertex per spot, which only a far model can get away with."""
    if len(tris) <= target:
        return tris
    if not seams:
        _, first, spot = np.unique(np.round(position[tris].reshape(-1, 3), 5), axis=0, return_index=True, return_inverse=True)
        tris = tris.ravel()[first][spot.ravel()].reshape(-1, 3)
    used, local = np.unique(tris, return_inverse=True)
    points = np.ascontiguousarray(position[used], dtype=np.float32)
    indices = np.ascontiguousarray(local.ravel(), dtype=np.uint32)
    out = np.zeros_like(indices)
    count = meshoptimizer.simplify(out, indices, points, target_index_count=target * 3, target_error=1.0)
    if count == 0:
        return tris
    return used[out[:count]].reshape(-1, 3)


def triangle_frames(tris, position):
    a, b, c = position[tris].transpose(1, 0, 2)
    normal = np.cross(b - a, c - a)
    return (a + b + c) / 3, normal / np.maximum(np.linalg.norm(normal, axis=1, keepdims=True), 1e-12)


def split_faces(tris, attributes, full):
    """Gives every triangle its own corners, its true normal and the patch of texture the nearest
    full triangle facing the same way has. One vertex per spot can't do either at a hard edge or
    a texture seam: the far side of the seam would sample the dark gaps of the texture."""
    centre, normal = triangle_frames(tris, attributes["POSITION"])
    from_centre, from_normal = triangle_frames(full, attributes["POSITION"])
    size = np.linalg.norm(np.ptp(attributes["POSITION"], axis=0))
    nearest = [np.argmin(np.linalg.norm(from_centre - c, axis=1) + 0.1 * size * (1.0 - from_normal @ n)) for c, n in zip(centre, normal)]
    for key in attributes:
        attributes[key] = attributes[key][(full[nearest] if key == "TEXCOORD_0" else tris).ravel()]
    attributes["NORMAL"] = np.repeat(normal, 3, axis=0).astype(np.float32)
    return np.arange(tris.size).reshape(-1, 3)


def grow_and_thin(tris, position, keep):
    """Keep a share of the loose pieces, each grown round its middle to cover what the dropped ones did."""
    parts = pieces(tris, position)
    rng = np.random.default_rng(7)
    parts = [parts[i] for i in np.sort(rng.permutation(len(parts))[: max(1, round(len(parts) * keep))])]
    for piece in parts:
        corners = np.unique(tris[piece])
        centre = position[corners].mean(axis=0)
        position[corners] = centre + (position[corners] - centre) * keep ** -0.45
    return np.concatenate([tris[p] for p in parts])


def build(out_dir, name, level, target):
    far = level > 1
    doc, blob = read_glb(out_dir / "models" / f"{name}.glb")
    simple, simple_blob = read_glb(out_dir / f"detail{2 if name in MANY else level}" / "models" / f"{name}.glb")
    views, accessors, chunks, offset, total = [], [], [], 0, 0

    def add(array, component, kind, goal, **extra):
        nonlocal offset
        raw = array.tobytes()
        raw += b"\0" * (-len(raw) % 4)
        views.append({"buffer": 0, "byteOffset": offset, "byteLength": len(raw), "target": goal})
        accessors.append({"bufferView": len(views) - 1, "componentType": component, "count": len(array), "type": kind, **extra})
        chunks.append(raw)
        offset += len(raw)
        return len(accessors) - 1

    # Leaves and petals keep the normals they were given: those shade a whole canopy as one.
    bare = not any("leaf" in m["name"] for m in doc["materials"])
    materials = [{"name": m["name"], "doubleSided": m.get("doubleSided", False)} for m in doc["materials"]]
    for m, mesh in enumerate(doc["meshes"]):
        for p, primitive in enumerate(mesh["primitives"]):
            part = materials[primitive["material"]]["name"]
            plant = any(word in part for word in PLANT) and "bark" not in part
            src, src_blob, prim = (simple, simple_blob, simple["meshes"][m]["primitives"][p]) if plant else (doc, blob, primitive)
            assert src["materials"][prim["material"]]["name"] == part
            attributes = {k: accessor(src, src_blob, v).copy() for k, v in prim["attributes"].items() if k in ("POSITION", "NORMAL", "TEXCOORD_0")}
            tris = accessor(src, src_blob, prim["indices"]).reshape(-1, 3).astype(np.int64)
            if plant:
                keep = (FAR_KEEP if far else NEAR_KEEP).get(name)
                if keep and "twig" not in part:
                    tris = grow_and_thin(tris, attributes["POSITION"], keep)
            else:
                full, parts = tris, pieces(tris, attributes["POSITION"])
                share = [(FRUIT if part in ("apple_red", "apple_blush", "pear_fruit") else THIN if bare and len(q) < 200 else SOLID)[level - 1] for q in parts]
                tris = np.concatenate([simplify(tris[q], attributes["POSITION"], max(4, round(len(q) * k)), seams=not far)
                                       for q, k in zip(parts, share)])
                if far:
                    tris = split_faces(tris, attributes, full)
            used, tris = np.unique(tris, return_inverse=True)
            total += tris.size // 3
            primitive["attributes"] = {}
            for key, values in attributes.items():
                values = values[used]
                extra = {"min": values.min(axis=0).tolist(), "max": values.max(axis=0).tolist()} if key == "POSITION" else {}
                primitive["attributes"][key] = add(values, 5126, "VEC%d" % values.shape[1], 34962, **extra)
            short = len(used) < 65536
            primitive["indices"] = add(tris.ravel().astype(np.uint16 if short else np.uint32)[:, None], 5123 if short else 5125, "SCALAR", 34963)
    out = {"asset": {"version": "2.0", "generator": "lods.py"}, "scene": doc.get("scene", 0), "scenes": doc["scenes"], "nodes": doc["nodes"],
           "meshes": doc["meshes"], "materials": materials, "bufferViews": views, "accessors": accessors, "buffers": [{"byteLength": offset}]}
    text = json.dumps(out, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    body = b"".join(chunks)
    target.write_bytes(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(body)) + struct.pack("<I4s", len(text), b"JSON") + text
                       + struct.pack("<I4s", len(body), b"BIN\0") + body)
    return total


def main():
    out_dir = Path(sys.argv[1])
    folder = out_dir / "models" / "lod"
    folder.mkdir(exist_ok=True)
    names = sys.argv[2:] or [p.stem for p in sorted((out_dir / "detail1" / "models").glob("*.glb"))]
    for name in names:
        counts = [build(out_dir, name, level, folder / f"{name}_lod{level}.glb") for level in (1, 2)]
        print(f"{name:24}" + "".join(f"{c:8}" for c in counts))


if __name__ == "__main__":
    main()
