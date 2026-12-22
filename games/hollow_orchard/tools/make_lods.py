#!/usr/bin/env python3
"""Make the distance models: assets/models/lod/<name>_lod1.glb and _lod2.glb.

Each one has the same parts in the same order as the full model, with fewer triangles and no
textures: the game puts the full model's materials on them (OrchardScene::lodModel), so a
distance model costs no texture memory. Run it again after changing a model it lists.

    pip install meshoptimizer numpy
    python3 games/hollow_orchard/tools/make_lods.py
"""
import json
import struct
from pathlib import Path

import meshoptimizer
import numpy as np

MODELS = Path(__file__).resolve().parent.parent / "assets" / "models"

# Things made of many small loose pieces (leaves, petals, fruit). A distance model keeps a
# share of the pieces, grown to cover what the dropped ones did, and simplifies each.
LOOSE = ("leaf", "blossom", "petal", "apple_red", "apple_blush", "apple_stem", "snow")

# name: per level (share of loose pieces kept, triangles per loose piece, share of solid triangles kept)
LEVELS = {
    "leaf_cluster_spring": [(0.6, 6, 0.5), (0.25, 4, 0.2)],
    "leaf_cluster_summer": [(0.6, 4, 0.5), (0.25, 4, 0.2)],
    "leaf_cluster_autumn": [(0.6, 4, 0.5), (0.25, 4, 0.2)],
    "blossom_spray": [(1.0, 8, 0.5), (0.6, 4, 0.2)],
    "apple": [(1.0, 160, 0.2), (1.0, 40, 0.05)],
    "apple_tree_spring": [(0.45, 6, 0.2), (0.2, 4, 0.05)],
    "apple_tree_summer": [(0.45, 6, 0.2), (0.2, 4, 0.05)],
    "apple_tree_autumn": [(0.5, 6, 0.2), (0.2, 4, 0.05)],
    "apple_tree_winter": [(0.6, 6, 0.2), (0.3, 4, 0.05)],
    "old_grove_apple": [(0.45, 6, 0.25), (0.16, 4, 0.06)],
    "terrace_wall": [(1.0, 8, 0.3), (1.0, 8, 0.1)],
    "bee_wall": [(1.0, 8, 0.3), (1.0, 8, 0.1)],
    "keepers_house": [(1.0, 8, 0.4), (1.0, 8, 0.15)],
    "grove_gate": [(1.0, 8, 0.4), (1.0, 8, 0.15)],
    "mabry_grave": [(1.0, 8, 0.4), (0.5, 4, 0.15)],
    "fruit_crate_full": [(1.0, 60, 0.4), (0.6, 24, 0.15)],
}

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


def reduce_part(name, tris, attributes, level, far):
    keep, loose_tris, solid = level
    if "blossom" in name and keep < 0.5: # blossom is what gives a spring tree its colour
        keep, loose_tris = keep * 2, 6
    position = attributes["POSITION"]
    parts = pieces(tris, position)
    loose = any(word in name for word in LOOSE)
    rng = np.random.default_rng(7)
    out = []
    if loose:
        parts = [parts[i] for i in np.sort(rng.permutation(len(parts))[: max(1, round(len(parts) * keep))])]
        # Not quite enough to make up for the dropped leaves: full size, they'd bury the blossom.
        grow = keep ** (-0.6 if "blossom" in name else -0.4 if "leaf" in name else -0.5)
        for piece in parts:
            corners = np.unique(tris[piece])
            centre = position[corners].mean(axis=0)
            position[corners] = centre + (position[corners] - centre) * grow
            out.append(simplify(tris[piece], position, loose_tris))
    else:
        for piece in parts:
            out.append(simplify(tris[piece], position, max(4, round(len(piece) * solid)), seams=not far))
    return np.concatenate(out)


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


def build(name, level, far, target):
    doc, blob = read_glb(MODELS / f"{name}.glb")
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
    materials = [{"name": m["name"], "doubleSided": m.get("doubleSided", False)} for m in doc["materials"]]
    for mesh in doc["meshes"]:
        for primitive in mesh["primitives"]:
            attributes = {k: accessor(doc, blob, v).copy() for k, v in primitive["attributes"].items() if k in ("POSITION", "NORMAL", "TEXCOORD_0")}
            tris = accessor(doc, blob, primitive["indices"]).reshape(-1, 3).astype(np.int64)
            full = tris
            tris = reduce_part(materials[primitive["material"]]["name"], tris, attributes, level, far)
            if far and not any(word in materials[primitive["material"]]["name"] for word in LOOSE):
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
    out = {"asset": {"version": "2.0", "generator": "make_lods.py"}, "scene": doc.get("scene", 0), "scenes": doc["scenes"], "nodes": doc["nodes"],
           "meshes": doc["meshes"], "materials": materials, "bufferViews": views, "accessors": accessors, "buffers": [{"byteLength": offset}]}
    text = json.dumps(out, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    body = b"".join(chunks)
    target.write_bytes(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(body)) + struct.pack("<I4s", len(text), b"JSON") + text
                       + struct.pack("<I4s", len(body), b"BIN\0") + body)
    return total


def main():
    folder = MODELS / "lod"
    folder.mkdir(exist_ok=True)
    for name, levels in LEVELS.items():
        doc, _ = read_glb(MODELS / f"{name}.glb")
        full = sum(doc["accessors"][p["indices"]]["count"] // 3 for m in doc["meshes"] for p in m["primitives"])
        counts = [build(name, level, i > 0, folder / f"{name}_lod{i + 1}.glb") for i, level in enumerate(levels)]
        print(f"{name:24}{full:8}" + "".join(f"{c:8}" for c in counts))


if __name__ == "__main__":
    main()
