#!/usr/bin/env python3
"""The holster on the hip, assets/models/props/gear_holster.glb: python3 tools/guns/export_holster.py [--out DIR]

Drawn round the Bodkin where it lies in guns_c.py (-y is the muzzle, z up, metres), so the game puts it exactly
where it puts the gun. The mouth and the foot are open: a longer pistol looks out below. One mesh, one picture;
the shade of its corners is in the picture, because props carry no other."""
import json
import os
import struct
import sys

import bpy  # noqa: F401  first: the next ones come with it
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_guns as X  # noqa: E402
import real as R  # noqa: E402

R.paint("leather", "#2B2520", under="#5E4C38", rough=.72, wear=.75, dust=.45, streak=.2, grain=.0016, bump=.35, rv=.10)
R.paint("webbing", "#3B3A33", under="#5A584E", rough=.92, wear=.4, dust=.5, streak=.1, grain=.0009, bump=.5, rv=.05)


def draw():
    R.part("holster")
    half = .029
    # Two shaped sides with a gap at the mouth and the foot, joined by the welt along the front of the guard.
    side = [(-.176, -.012), (-.182, .058), (-.120, .066), (-.020, .068), (.046, .062), (.050, .030), (.030, .010), (.012, -.028), (-.034, -.034), (-.060, -.014)]
    for s in (-1, 1):
        R.prism(side, .0045, "leather", at=s * half, bevel=.0016)
        inner = [(y * .97 - .002, z * .90 + .002) for y, z in side]
        R.prism(inner, .003, "leather", at=s * (half + .003), bevel=.0012)  # a second layer, stitched on
    R.prism([(-.181, .054), (-.180, .064), (-.120, .072), (.046, .069), (.046, .060), (-.120, .063)], 2 * half + .006, "leather", bevel=.0022)  # over the top
    R.prism([(-.176, -.018), (-.176, -.008), (-.060, -.010), (-.034, -.030), (.012, -.026), (.012, -.036), (-.036, -.040), (-.064, -.022)], .016, "leather", bevel=.002)  # the welt
    for i in range(9):  # rivets where it takes the load
        y = -.166 + i * .0118
        for s in (-1, 1):
            R.disc((s * (half + .005), y, -.006), (s, 0, 0), .0021, .002, "brass", seg=12, bevel=.0004)
    # The strap over the hammer, with its press stud, and the two bands round it.
    R.beam((half + .006, .030, .040), (half + .006, .088, .056), (.003, .020), (.003, .020), "leather", up=(0, 0, 1), bevel=.001)
    R.beam((-half - .006, .030, .040), (-half - .006, .088, .056), (.003, .020), (.003, .020), "leather", up=(0, 0, 1), bevel=.001)
    R.beam((-half - .006, .088, .056), (half + .006, .088, .056), (.020, .003), (.020, .003), "leather", up=(0, 0, 1), bevel=.001)
    for s in (-1, 1):
        R.disc((s * (half + .009), .040, .043), (s, 0, 0), .0062, .003, "steel", seg=20, bevel=.001)
    for y, low, high in ((-.136, -.022, .071), (-.052, -.020, .075)):
        for s in (-1, 1):
            R.box((.003, .018, high - low), (s * (half + .0065), y, (low + high) / 2), "webbing", bevel=.0008)
        R.box((2 * half + .016, .018, .003), (0, y, high), "webbing", bevel=.0008)
        R.box((2 * half + .016, .018, .003), (0, y, low), "webbing", bevel=.0008)
    # The hanger, up to the belt on the side of the body (+x here is the game's left).
    R.prism([(-.020, -.004), (-.020, .060), (.060, .064), (.168, .056), (.172, .010), (.060, .000)], .005, "leather", at=half + .010, bevel=.0018)
    for z in (.016, .048):
        R.disc((half + .0135, .156, z), (1, 0, 0), .0048, .003, "steel", seg=18, bevel=.001)


def write(path, ob, rgb):
    me = ob.data
    me.calc_loop_triangles()
    get = lambda src, name, n, t: (lambda a: (src.foreach_get(name, a), a)[1])(np.empty(n, t))  # noqa: E731
    co = get(me.vertices, "co", len(me.vertices) * 3, np.float32).reshape(-1, 3)
    lv = get(me.loops, "vertex_index", len(me.loops), np.int32)
    no = get(me.corner_normals, "vector", len(me.loops) * 3, np.float32).reshape(-1, 3)
    uv = get(me.uv_layers.active.data, "uv", len(me.loops) * 2, np.float32).reshape(-1, 2)
    tri = get(me.loop_triangles, "loops", len(me.loop_triangles) * 3, np.int32)
    rows, back = np.unique(np.round(np.concatenate([co[lv[tri]], no[tri], uv[tri]], 1).astype(np.float32), 6), axis=0, return_inverse=True)
    flip = lambda a: np.stack([-a[:, 0], a[:, 2], a[:, 1]], 1).astype(np.float32)  # noqa: E731  Blender's metres to the game's
    pos, nor, tex = flip(rows[:, :3]), flip(rows[:, 3:6]), np.stack([rows[:, 6], 1 - rows[:, 7]], 1).astype(np.float32)
    chunks = [pos.tobytes(), nor.tobytes(), tex.tobytes(), back.reshape(-1).astype(np.uint32).tobytes(), X.picture(rgb)]
    blob, views = b"", []
    for c in chunks:
        blob += b"\0" * (-len(blob) % 4)
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(c)})
        blob += c
    blob += b"\0" * (-len(blob) % 4)
    n = len(rows)
    doc = {"asset": {"version": "2.0", "generator": "WRACKLINE tools/guns/export_holster.py"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"name": "holster", "mesh": 0}],
           "meshes": [{"name": "holster", "primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2}, "indices": 3, "material": 0}]}],
           "accessors": [{"bufferView": 0, "componentType": 5126, "count": n, "type": "VEC3", "min": pos.min(0).tolist(), "max": pos.max(0).tolist()},
                         {"bufferView": 1, "componentType": 5126, "count": n, "type": "VEC3"}, {"bufferView": 2, "componentType": 5126, "count": n, "type": "VEC2"},
                         {"bufferView": 3, "componentType": 5125, "count": int(back.size), "type": "SCALAR"}],
           "bufferViews": views, "buffers": [{"byteLength": len(blob)}], "samplers": [{"magFilter": 9729, "minFilter": 9987}], "images": [{"bufferView": 4, "mimeType": "image/jpeg"}],
           "textures": [{"source": 0, "sampler": 0}], "materials": [{"name": "Leather", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicFactor": 0, "roughnessFactor": .72}}]}
    text = json.dumps(doc, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(blob)) + struct.pack("<I4s", len(text), b"JSON") + text + struct.pack("<I4s", len(blob), b"BIN\0") + blob)
    print(f"[holster] {len(tri) // 3} triangles, {os.path.getsize(path) / 1e6:.2f} MB", flush=True)


def main():
    out = X.arg("--out", os.path.join(X.GAME, "assets/models/props"))
    os.makedirs(out, exist_ok=True)
    R.begin()
    draw()
    ob, _ = X.join("holster")
    X.unwrap(ob)
    colour, rest = X.bake(ob, 1.0, 1024, 8)
    write(os.path.join(out, "gear_holster.glb"), ob, X.srgb(colour * (.35 + .65 * rest[..., :1])))


if __name__ == "__main__":
    main()
