#!/usr/bin/env python3
"""Generates sandbox/assets/models/crate.glb: a textured wooden crate with a
glowing gem on top (two parts, parent/child nodes, embedded PNG texture).
Stands in for a Blender export. Requires pygltflib and Pillow."""
import io, math, os, random, sys

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tests", "data"))
import pygltflib as g
from PIL import Image
from make_gltf import Blob, cube_geometry, U32

OUT = os.path.join(os.path.dirname(__file__), "..", "sandbox", "assets", "models", "crate.glb")


def crate_texture(size=128):
    rnd = random.Random(7)
    img = Image.new("RGBA", (size, size))
    planks = 4
    for y in range(size):
        plank = y * planks // size
        tone = 0.85 + 0.15 * ((plank * 37) % 5) / 4
        for x in range(size):
            grain = 0.5 + 0.5 * math.sin(x * 0.35 + math.sin(y * 0.15 + plank) * 3)
            v = (0.55 + 0.25 * grain) * tone + rnd.uniform(-0.03, 0.03)
            r, gg, b = 0.78 * v, 0.55 * v, 0.33 * v
            edge = (y % (size // planks)) in (0, 1) or x < 6 or x >= size - 6
            if edge:
                r, gg, b = r * 0.45, gg * 0.45, b * 0.45
            img.putpixel((x, y), (int(r * 255), int(gg * 255), int(b * 255), 255))
    out = io.BytesIO()
    img.save(out, format="PNG")
    return out.getvalue()


def octahedron():
    p = [(1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1)]
    faces = [(4, 0, 2), (0, 5, 2), (5, 1, 2), (1, 4, 2), (0, 4, 3), (5, 0, 3), (1, 5, 3), (4, 1, 3)]
    pos, nrm, idx = [], [], []
    for a, b, c in faces:  # flat shaded, CCW from outside
        n = [sum(p[k][i] for k in (a, b, c)) / 3 for i in range(3)]
        l = math.sqrt(sum(x * x for x in n))
        for k in (a, b, c):
            idx.append(len(pos))
            pos.append(p[k])
            nrm.append(tuple(x / l for x in n))
    return pos, nrm, idx


def main():
    gltf = g.GLTF2(asset=g.Asset(version="2.0"), extensionsUsed=["KHR_materials_emissive_strength"])
    blob = Blob(gltf)

    pos, nrm, uv, idx = cube_geometry()
    crate = g.Primitive(attributes=g.Attributes(POSITION=blob.accessor(pos, "VEC3"),
                                                NORMAL=blob.accessor(nrm, "VEC3"),
                                                TEXCOORD_0=blob.accessor(uv, "VEC2")),
                        indices=blob.accessor(idx, "SCALAR", U32), material=0)
    gpos, gnrm, gidx = octahedron()
    gem = g.Primitive(attributes=g.Attributes(POSITION=blob.accessor(gpos, "VEC3"),
                                              NORMAL=blob.accessor(gnrm, "VEC3")),
                      indices=blob.accessor(gidx, "SCALAR", U32), material=1)

    gltf.images.append(g.Image(bufferView=blob.view(crate_texture()), mimeType="image/png"))
    gltf.textures.append(g.Texture(source=0))
    gltf.materials.append(g.Material(name="wood", pbrMetallicRoughness=g.PbrMetallicRoughness(
        baseColorFactor=[1, 1, 1, 1], baseColorTexture=g.TextureInfo(index=0))))
    gltf.materials.append(g.Material(name="gem", emissiveFactor=[0.2, 0.6, 1.0],
                                     extensions={"KHR_materials_emissive_strength": {"emissiveStrength": 1.5}},
                                     pbrMetallicRoughness=g.PbrMetallicRoughness(baseColorFactor=[0.1, 0.3, 0.6, 1])))
    gltf.meshes += [g.Mesh(name="crate", primitives=[crate]), g.Mesh(name="gem", primitives=[gem])]
    gltf.nodes += [g.Node(name="Crate", mesh=0, children=[1]),
                   g.Node(name="Gem", mesh=1, translation=[0, 0.85, 0], scale=[0.22, 0.3, 0.22])]
    gltf.scenes.append(g.Scene(nodes=[0]))
    gltf.scene = 0
    gltf.buffers.append(g.Buffer(byteLength=len(blob.data)))
    gltf.set_binary_blob(bytes(blob.data))
    gltf.save_binary(OUT)
    print("wrote", os.path.abspath(OUT))


if __name__ == "__main__":
    main()
