#!/usr/bin/env python3
"""Generates the small glTF test assets used by tests/test_gltf.cpp.

Run from anywhere: python3 tests/data/make_gltf.py
Writes cube.glb, twoparts.gltf, twoparts.bin and checker.png next to this script.
"""
import io
import os
import struct

import pygltflib as g
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
FLOAT, U16, U32 = 5126, 5123, 5125
ARRAY_BUFFER, ELEMENT_ARRAY_BUFFER = 34962, 34963


def png_bytes(w, h, colors):
    img = Image.new("RGBA", (w, h))
    for y in range(h):
        for x in range(w):
            img.putpixel((x, y), colors[(x + y) % len(colors)])
    out = io.BytesIO()
    img.save(out, format="PNG")
    return out.getvalue()


class Blob:
    """Accumulates buffer data, buffer views and accessors."""

    def __init__(self, gltf):
        self.gltf = gltf
        self.data = bytearray()

    def view(self, raw, target=None):
        while len(self.data) % 4:
            self.data.append(0)
        self.gltf.bufferViews.append(
            g.BufferView(buffer=0, byteOffset=len(self.data), byteLength=len(raw), target=target))
        self.data += raw
        return len(self.gltf.bufferViews) - 1

    def accessor(self, values, kind, comp=FLOAT):
        width = {"SCALAR": 1, "VEC2": 2, "VEC3": 3}[kind]
        fmt = {FLOAT: "f", U16: "H", U32: "I"}[comp]
        flat = [c for v in values for c in (v if width > 1 else (v,))]
        target = ARRAY_BUFFER if comp == FLOAT else ELEMENT_ARRAY_BUFFER
        bv = self.view(struct.pack("<%d%s" % (len(flat), fmt), *flat), target)
        acc = g.Accessor(bufferView=bv, componentType=comp, count=len(values), type=kind)
        if kind == "VEC3":
            acc.min = [min(v[i] for v in values) for i in range(3)]
            acc.max = [max(v[i] for v in values) for i in range(3)]
        self.gltf.accessors.append(acc)
        return len(self.gltf.accessors) - 1


def cube_geometry():
    # 6 faces x 4 vertices, CCW seen from outside.
    faces = [  # normal, u axis, v axis
        ((1, 0, 0), (0, 0, -1), (0, 1, 0)), ((-1, 0, 0), (0, 0, 1), (0, 1, 0)),
        ((0, 1, 0), (1, 0, 0), (0, 0, -1)), ((0, -1, 0), (1, 0, 0), (0, 0, 1)),
        ((0, 0, 1), (1, 0, 0), (0, 1, 0)), ((0, 0, -1), (-1, 0, 0), (0, 1, 0)),
    ]
    pos, nrm, uv, idx = [], [], [], []
    for n, u, v in faces:
        base = len(pos)
        for su, sv in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
            pos.append(tuple(0.5 * (n[i] + su * u[i] + sv * v[i]) for i in range(3)))
            nrm.append(n)
            uv.append(((su + 1) / 2, (1 - sv) / 2))
        idx += [base, base + 1, base + 2, base, base + 2, base + 3]
    return pos, nrm, uv, idx


def make_cube_glb():
    gltf = g.GLTF2(asset=g.Asset(version="2.0"))
    blob = Blob(gltf)
    pos, nrm, uv, idx = cube_geometry()
    attrs = g.Attributes(POSITION=blob.accessor(pos, "VEC3"), NORMAL=blob.accessor(nrm, "VEC3"),
                         TEXCOORD_0=blob.accessor(uv, "VEC2"))
    indices = blob.accessor(idx, "SCALAR", U32)
    png = png_bytes(4, 4, [(255, 255, 255, 255), (0, 0, 0, 255)])
    gltf.images.append(g.Image(bufferView=blob.view(png), mimeType="image/png"))
    gltf.textures.append(g.Texture(source=0))
    gltf.materials.append(g.Material(
        name="grey",
        pbrMetallicRoughness=g.PbrMetallicRoughness(
            baseColorFactor=[0.5, 0.5, 0.5, 1.0], baseColorTexture=g.TextureInfo(index=0))))
    gltf.meshes.append(g.Mesh(name="cubeMesh", primitives=[
        g.Primitive(attributes=attrs, indices=indices, material=0)]))
    gltf.nodes.append(g.Node(name="cube", mesh=0, translation=[1, 2, 3], scale=[2, 2, 2]))
    gltf.scenes.append(g.Scene(nodes=[0]))
    gltf.scene = 0
    gltf.buffers.append(g.Buffer(byteLength=len(blob.data)))
    gltf.set_binary_blob(bytes(blob.data))
    gltf.save_binary(os.path.join(HERE, "cube.glb"))


def make_twoparts():
    gltf = g.GLTF2(asset=g.Asset(version="2.0"))
    blob = Blob(gltf)

    # Mesh 0: tetrahedron with shared vertices, no normals, u16 indices (CCW outward).
    tpos = [(0, 0, 0), (1, 0, 0), (0, 1, 0), (0, 0, 1)]
    tidx = [0, 2, 1, 0, 1, 3, 0, 3, 2, 1, 2, 3]
    tetra = g.Primitive(attributes=g.Attributes(POSITION=blob.accessor(tpos, "VEC3")),
                        indices=blob.accessor(tidx, "SCALAR", U16), material=0)

    # Mesh 1: non-indexed quad in the XZ plane facing +Y, with normals.
    qpos = [(-1, 0, 1), (1, 0, 1), (1, 0, -1), (-1, 0, 1), (1, 0, -1), (-1, 0, -1)]
    quad = g.Primitive(attributes=g.Attributes(POSITION=blob.accessor(qpos, "VEC3"),
                                               NORMAL=blob.accessor([(0, 1, 0)] * 6, "VEC3")))

    with open(os.path.join(HERE, "checker.png"), "wb") as f:
        f.write(png_bytes(8, 2, [(255, 0, 0, 255), (0, 0, 255, 255)]))
    gltf.images.append(g.Image(uri="checker.png"))
    gltf.textures.append(g.Texture(source=0))
    gltf.extensionsUsed = ["KHR_materials_emissive_strength"]
    gltf.materials.append(g.Material(
        name="redGlass", alphaMode="BLEND", emissiveFactor=[0.25, 0, 0],
        extensions={"KHR_materials_emissive_strength": {"emissiveStrength": 2.0}},
        pbrMetallicRoughness=g.PbrMetallicRoughness(
            baseColorFactor=[1.0, 0.0, 0.0, 0.5], baseColorTexture=g.TextureInfo(index=0))))

    gltf.meshes.append(g.Mesh(name="tetraMesh", primitives=[tetra]))
    gltf.meshes.append(g.Mesh(name="quadMesh", primitives=[quad]))
    # Parent rotated 90 degrees about +Y and translated; child offset along its local +Z.
    s = 0.5 ** 0.5
    gltf.nodes.append(g.Node(name="parent", mesh=0, translation=[10, 0, 0],
                             rotation=[0, s, 0, s], children=[1]))
    gltf.nodes.append(g.Node(mesh=1, translation=[0, 0, 5]))  # unnamed: uses mesh name
    gltf.scenes.append(g.Scene(nodes=[0]))
    gltf.scene = 0
    gltf.buffers.append(g.Buffer(byteLength=len(blob.data), uri="twoparts.bin"))
    with open(os.path.join(HERE, "twoparts.bin"), "wb") as f:
        f.write(blob.data)
    gltf.save_json(os.path.join(HERE, "twoparts.gltf"))


if __name__ == "__main__":
    make_cube_glb()
    make_twoparts()
