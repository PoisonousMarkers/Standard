#!/usr/bin/env python3
"""The holster on the hip, assets/models/props/gear_holster.glb: python3 tools/guns/export_holster.py [--out DIR]

Drawn round the Bodkin where it lies in guns_c.py (-y is the muzzle, z up, metres), so the game puts it exactly
where it puts the gun. The mouth and the foot are open: a longer pistol looks out below. One mesh, one picture;
the shade of its corners is in the picture, because props carry no other."""
import json
import math
import os
import random
import struct
import sys

import bpy  # first: the next ones come with it
import bmesh
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_guns as X  # noqa: E402
import kit  # noqa: E402
import real as R  # noqa: E402

C, D = bpy.context, bpy.data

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


def unseen(objs):
    """Faces of a piece that no line from outside reaches: inside the shell, under a screw, between two solids."""
    verts, polys, owner = [], [], []
    for o in objs:
        n = len(verts)
        verts += [v.co.copy() for v in o.data.vertices]
        for f in o.data.polygons:
            polys.append([n + i for i in f.vertices])
            owner.append((o, f.index))
    tree = BVHTree.FromPolygons(verts, polys)
    rng = random.Random(7)
    ways = []
    for i in range(48):                                    # evenly round the ball
        z, a = 1 - 2 * (i + .5) / 48, i * 2.399963
        r = math.sqrt(1 - z * z)
        ways.append(Vector((r * math.cos(a), r * math.sin(a), z)))
    gone = {}
    for poly, (o, index) in zip(polys, owner):
        f = o.data.polygons[index]
        c = f.center
        spots = [c] + [c.lerp(verts[i], .8) for i in poly[:: max(1, len(poly) // 4)]]
        seen = False
        for p in spots:
            q = p + f.normal * 2e-4
            for w in rng.sample(ways, len(ways)):
                if w.dot(f.normal) > .05 and tree.ray_cast(q, w)[0] is None:
                    seen = True
                    break
            if seen:
                break
        if not seen:
            gone.setdefault(o, []).append(index)
    return gone


def join(name):
    """All pieces in one mesh to unwrap and bake; which piece a face is of stays with it."""
    order = [n for n, p in R.S.parts.items() if p["objs"]]
    bm = bmesh.new()
    bm.faces.layers.int.new("piece")
    mats, before = [], 0
    for index, piece in enumerate(order):
        objs = R.S.parts[piece]["objs"]
        gone = unseen(objs)
        for o in objs:
            tmp = bmesh.new()
            tmp.from_mesh(o.data)
            before += sum(len(f.verts) - 2 for f in tmp.faces)
            tmp.faces.ensure_lookup_table()
            own = tmp.faces.layers.int.new("piece")
            names = [m.name for m in o.data.materials]
            for f in tmp.faces:
                n = names[min(f.material_index, len(names) - 1)]
                if n not in mats:
                    mats.append(n)
                f.material_index = mats.index(n)
                f[own] = index
            bmesh.ops.delete(tmp, geom=[tmp.faces[i] for i in gone.get(o, [])], context="FACES")
            me = D.meshes.new("t")
            tmp.to_mesh(me)
            tmp.free()
            if len(me.polygons):
                bm.from_mesh(me)
            D.meshes.remove(me)
    me = D.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for n in mats:
        me.materials.append(kit.mat(n))
    for piece in order:
        for o in R.S.parts[piece]["objs"]:
            D.objects.remove(o)
    ob = D.objects.new(name, me)
    C.scene.collection.objects.link(ob)
    C.view_layer.objects.active = ob
    ob.select_set(True)
    print(f"[{name}] {before} triangles drawn, {sum(len(p.vertices) - 2 for p in me.polygons)} of them can be seen", flush=True)
    return ob, order


def unwrap(ob):
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(50), island_margin=.0012, scale_to_bounds=False)
    bpy.ops.uv.select_all(action="SELECT")
    bpy.ops.uv.average_islands_scale()
    bpy.ops.uv.pack_islands(margin=.0012, rotate=True, shape_method="AABB")
    bpy.ops.object.mode_set(mode="OBJECT")


def bake(ob, scale, size, samples):
    """Colour, roughness, metal and occlusion of the drawn surfaces, without any light in them."""
    img = D.images.new("bake", size, size, float_buffer=True)
    img.colorspace_settings.name = "Non-Color"
    nodes = {}
    for m in ob.data.materials:
        R._build(m, scale)
        nt = m.node_tree
        b = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
        out = next(n for n in nt.nodes if n.type == "OUTPUT_MATERIAL")
        e, t = nt.nodes.new("ShaderNodeEmission"), nt.nodes.new("ShaderNodeTexImage")
        t.image = img
        nt.nodes.active = t
        nodes[m.name] = (nt, b, out, e)
    kit._cycles(samples)
    C.scene.render.bake.margin = 8
    C.scene.cycles.max_bounces = 0
    def into(nt, b, socket, to):
        s = b.inputs[socket]
        if s.links:
            nt.links.new(s.links[0].from_socket, to)
        elif socket == "Base Color":
            to.default_value = tuple(s.default_value)
        else:
            to.default_value = s.default_value

    for nt, b, out, e in nodes.values():
        into(nt, b, "Base Color", e.inputs[0])
        nt.links.new(e.outputs[0], out.inputs[0])
    bpy.ops.object.bake(type="EMIT")
    colour = pixels(img)
    for nt, b, out, e in nodes.values():                   # the other three in one go
        ao, all3 = nt.nodes.new("ShaderNodeAmbientOcclusion"), nt.nodes.new("ShaderNodeCombineColor")
        ao.samples = 6
        ao.inputs["Distance"].default_value = .03          # soft shade in the corners, for light from all round
        nt.links.new(ao.outputs["AO"], all3.inputs[0])
        into(nt, b, "Roughness", all3.inputs[1])
        into(nt, b, "Metallic", all3.inputs[2])
        nt.links.new(all3.outputs[0], e.inputs[0])
    bpy.ops.object.bake(type="EMIT")
    return colour, pixels(img)


def pixels(img):
    a = np.empty(img.size[0] * img.size[1] * 4, np.float32)
    img.pixels.foreach_get(a)
    return a.reshape(img.size[1], img.size[0], 4)[::-1, :, :3].copy()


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
    ob, _ = join("holster")
    unwrap(ob)
    colour, rest = bake(ob, 1.0, 1024, 8)
    write(os.path.join(out, "gear_holster.glb"), ob, X.srgb(colour * (.35 + .65 * rest[..., :1])))


if __name__ == "__main__":
    main()
