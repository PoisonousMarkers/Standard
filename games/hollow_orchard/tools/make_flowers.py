#!/usr/bin/env python3
"""Make the meadow's wildflower: assets/models/meadow_flower.glb.

Thousands are drawn every frame, so a plant is at most 40 triangles: three heads of five petals (two
triangles each) round a golden centre, on a stem of one triangle. The petals are white and take
the colour of their foliage layer (OrchardScene::buildTerrain); a tiny texture of flat colours
gives the centre and the stem theirs, so a plant is still one part. Daisies and buttercups share
it: two meshes would be two sets of batches, and the renderer culls whole batches.

    python3 games/hollow_orchard/tools/make_flowers.py
"""
import json
import math
import struct
import zlib
from pathlib import Path

MODELS = Path(__file__).resolve().parent.parent / "assets" / "models"

# Flat colours, left to right in the texture. Every triangle sits on one point of it.
COLOURS = {"petal": (255, 255, 255), "eye": (250, 186, 40), "stem": (112, 150, 62)}

# radius: of a head in metres. cup: how far the tips rise, as a share of the radius. width: of a
# petal, where 1 would touch the next one. eye: the centre's radius as a share of the head's.
# heads: (x, z, height, tilt in degrees, tilted towards, size)
FLOWER = dict(radius=0.05, cup=0.22, width=0.84, eye=0.27, heads=[
    (-0.06, 0.05, 0.20, 14, 20, 1.0), (0.01, -0.15, 0.14, 20, 150, 0.88), (0.13, 0.17, 0.18, 17, 260, 0.94)])
PETALS = 5


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def unit(v):
    length = math.sqrt(sum(c * c for c in v))
    return tuple(c / length for c in v)


def flower(radius, cup, width, eye, heads):
    position, normal, uv, index = [], [], [], []

    def add(p, n, colour):
        position.append(p)
        normal.append(unit(n))
        uv.append(((list(COLOURS).index(colour) + 0.5) / len(COLOURS), 0.5))
        return len(position) - 1

    for k, (x, z, height, tilt, towards, size) in enumerate(heads):
        up = unit((math.cos(math.radians(towards)) * math.tan(math.radians(tilt)), 1.0,
                   math.sin(math.radians(towards)) * math.tan(math.radians(tilt))))
        side = unit(cross(up, (0.0, 0.0, 1.0)))
        front = cross(side, up)
        r = radius * size

        def at(angle, out, rise):  # a point of the head: turned, out from the middle, up from it
            a, b = math.cos(angle) * out * r, math.sin(angle) * out * r
            return tuple(o + side[i] * a + front[i] * b + up[i] * rise * r for i, o in enumerate((x, height, z)))

        def lean(angle, out):  # the way a petal's surface faces: up, and in towards the middle
            a, b = -math.cos(angle) * out, -math.sin(angle) * out
            return tuple(side[i] * a + front[i] * b + up[i] for i in range(3))

        half = math.pi / PETALS * width
        for p in range(PETALS):
            a = 2.0 * math.pi * p / PETALS + 1.9 * k
            rise = cup * (0.8 if p % 2 else 1.15)  # not all alike
            foot = add(at(a, 0.08, 0.0), lean(a, 0.0), "petal")
            left = add(at(a + half, 0.82, rise * 0.6), lean(a + half, cup * 1.6), "petal")
            tip = add(at(a, 1.0, rise), lean(a, cup * 1.6), "petal")
            right = add(at(a - half, 0.82, rise * 0.6), lean(a - half, cup * 1.6), "petal")
            index += [foot, left, tip, foot, tip, right]
        corners = [add(at(q * math.pi / 2 + 0.4 + k, eye, cup * 0.3 + 0.1), lean(q * math.pi / 2 + 0.4 + k, -0.6), "eye") for q in range(4)]
        index += [corners[0], corners[1], corners[2], corners[0], corners[2], corners[3]]
        # The stem leans in to the plant's root, broad at the foot; it faces away from the plant.
        out = unit((x, 0.0, z)) if abs(x) + abs(z) > 0.01 else (0.0, 0.0, 1.0)
        across = cross((0.0, 1.0, 0.0), out)
        foot = [tuple((x * 0.4, -0.02, z * 0.4)[i] + across[i] * w for i in range(3)) for w in (-0.006, 0.006)]
        index += [add(foot[0], (0, 1, 0), "stem"), add(foot[1], (0, 1, 0), "stem"), add((x, height, z), (0, 1, 0), "stem")]
        if k == 0:
            tallest = len(index) - 3

    # Counter-clockwise from the front: turn round any triangle that faces against its normals.
    for t in range(0, len(index), 3):
        a, b, c = (position[i] for i in index[t : t + 3])
        face = cross(tuple(b[i] - a[i] for i in range(3)), tuple(c[i] - a[i] for i in range(3)))
        want = normal[index[t]] if uv[index[t]][0] < 0.6 else (position[index[t + 2]][0], 0.0, position[index[t + 2]][2])
        if sum(face[i] * want[i] for i in range(3)) < 0.0:
            index[t + 1], index[t + 2] = index[t + 2], index[t + 1]
    index += reversed(index[tallest : tallest + 3])  # the tallest stem shows from both sides
    return position, normal, uv, index


def png(colours, band=8, rows=8):
    row = b"\0" + b"".join(bytes(c) * band for c in colours)
    chunk = lambda kind, data: struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    head = struct.pack(">IIBBBBB", band * len(colours), rows, 8, 2, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", head) + chunk(b"IDAT", zlib.compress(row * rows)) + chunk(b"IEND", b"")


def write(name, position, normal, uv, index):
    blobs = [b"".join(struct.pack("<3f", *v) for v in position), b"".join(struct.pack("<3f", *v) for v in normal),
             b"".join(struct.pack("<2f", *v) for v in uv), struct.pack(f"<{len(index)}H", *index), png(COLOURS.values())]
    views, blob = [], b""
    for b in blobs:
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(b)})
        blob += b + b"\0" * (-len(b) % 4)
    low, high = ([f(v[i] for v in position) for i in range(3)] for f in (min, max))
    count = len(position)
    doc = {
        "asset": {"version": "2.0", "generator": "make_flowers.py"},
        "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0, "name": name}],
        "meshes": [{"name": name, "primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2}, "indices": 3, "material": 0}]}],
        "materials": [{"name": name, "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicFactor": 0, "roughnessFactor": 0.8}}],
        "textures": [{"source": 0}], "images": [{"name": name, "mimeType": "image/png", "bufferView": 4}],
        "accessors": [
            {"bufferView": 0, "componentType": 5126, "count": count, "type": "VEC3", "min": low, "max": high},
            {"bufferView": 1, "componentType": 5126, "count": count, "type": "VEC3"},
            {"bufferView": 2, "componentType": 5126, "count": count, "type": "VEC2"},
            {"bufferView": 3, "componentType": 5123, "count": len(index), "type": "SCALAR"}],
        "bufferViews": views, "buffers": [{"byteLength": len(blob)}],
    }
    text = json.dumps(doc, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    data = struct.pack("<II", len(text), 0x4E4F534A) + text + struct.pack("<II", len(blob), 0x004E4942) + blob
    (MODELS / f"{name}.glb").write_bytes(struct.pack("<4sII", b"glTF", 2, 12 + len(data)) + data)
    print(f"{name}: {len(index) // 3} triangles, {12 + len(data)} bytes")


write("meadow_flower", *flower(**FLOWER))
