#!/usr/bin/env python3
"""Turns the guns of the weapon sheet into the models the game loads: assets/models/stage-03/<gun>.glb.

    pip install bpy pillow numpy
    python3 tools/guns/export_guns.py gaff,sprat [--size 2048] [--samples 8] [--out DIR]

guns_c.py draws each gun in the game's metres (Blender's -y is the muzzle end, z is up), every piece the game
moves or swaps as a part of its own. Here faces nobody can ever see go, the rest is unwrapped into one picture
set (colour; occlusion, roughness and metal; the lamps glow by themselves), and the file gets the joints the
game asks for: where the hands go, the muzzle, what moves and the slots of the parts.
A gun with a file of its name is drawn with it at once (Art::load); without one it borrows a neighbour's.
"""
import io
import json
import math
import os
import random
import struct
import sys

import bpy  # first: the next two come with it
import bmesh
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import guns_c as G  # noqa: E402
import kit  # noqa: E402
import real as R  # noqa: E402

GAME = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../.."))
arg = lambda n, d: sys.argv[sys.argv.index(n) + 1] if n in sys.argv else d  # noqa: E731
C, D = bpy.context, bpy.data

# Where the front hand's palm goes, (y, z). The trigger hand is the same on every gun of a kind.
SUPPORT = {"halyard": (-.204, -.023), "scupper": (-.290, -.044), "gaff": (-.170, -.010), "longshore": (-.205, -.014), "keelson": (-.232, -.024), "donkey": (-.218, -.070),
           "windlass": (-.290, -.070), "bollard": (-.262, -.048), "sprat": (-.180, -.040)}
GRIP, PISTOL_GRIP = (.151, -.087), (.013, -.061)
EYE = {"halyard": (.206, .162), "scupper": (.035, .171), "gaff": (.128, .156), "longshore": (.206, .188), "keelson": (.153, .164), "donkey": (.100, .171), "windlass": (.035, .171), "bollard": (.034, .147)}
# What the free hand takes in a reload, (y, z): PlayerModel reckons the palm from here.
MAGAZINE = {"halyard": (.226, -.060), "scupper": (-.155, -.060), "gaff": (-.106, -.008), "longshore": (-.112, -.017), "keelson": (.234, -.098), "donkey": (-.127, -.063), "windlass": (-.136, -.140), "bollard": (-.158, -.078),
            "sprat": (.052, -.216), "fid": (.016, -.093), "kedge": (.016, -.091), "bodkin": (.016, -.091)}
# The end of the charging handle, (x, y, z), for the rifles that are cocked by hand.
HANDLE = {"halyard": (.046, -.020, .098), "scupper": (.053, -.028, .098), "gaff": (.040, -.014, .096), "longshore": (.078, .114, .087), "keelson": (.054, -.020, .106), "donkey": (.062, .040, .100), "windlass": (.058, -.028, .098), "bollard": (.055, .092, .096)}
# The game's light is softer than the sheet's: its shells are a little brighter and warmer, so they match the first guns.
SHELL = {"shell": "#CBC8BC", "shell2": "#BAB7AA"}
LAMPS = {"led_green", "led_amber", "led_red", "led_white"}
BORE = {"fid": .044, "kedge": .0425, "sprat": .040}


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


def srgb(a):
    a = np.clip(a, 0, 1)
    return np.where(a <= .0031308, a * 12.92, 1.055 * np.power(a, 1 / 2.4) - .055)


def picture(a, size=None):
    im = Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8))
    if size and size != im.size[0]:
        im = im.resize((size, size), Image.LANCZOS)
    out = io.BytesIO()
    im.save(out, "JPEG", quality=91, subsampling=0)
    return out.getvalue()


# ------------------------------------------------------------------------------------------------ the file
game = lambda p: (-p[0], p[2], p[1])  # noqa: E731  Blender's metres to the game's


def joints(name, order, low, high):
    pistol = G.GUNS[name][1] in ("pistol", "heavy pistol", "quiet pistol", "machine pistol")
    pieces = R.S.parts
    bore = BORE.get(name, .036 if pistol else .052)
    grip = PISTOL_GRIP if pistol else GRIP
    action = "slide" if "slide" in order else "bolt"
    at = {"receiver": (0, 0, 0), action: tuple(pieces[action]["pivot"]), "muzzle": (0, low, bore), "grip": (0, *grip),
          "support": (0, *SUPPORT.get(name, grip)), "magazine": (0, *MAGAZINE[name])}
    if name in HANDLE:
        at["handle"] = (-HANDLE[name][0], *HANDLE[name][1:])
    if name in EYE:
        at["eye"] = (0, *EYE[name])
    for slot in ("barrel", "magazine", "sight", "stock"):
        if slot in order:
            at["slot_" + slot] = tuple(pieces[slot]["pivot"])
    return at, action


def write(path, name, ob, order, pics, size):
    me = ob.data
    me.calc_loop_triangles()
    nv, nl, nt = len(me.vertices), len(me.loops), len(me.loop_triangles)
    co = np.empty(nv * 3, np.float32)
    me.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3)
    lv = np.empty(nl, np.int32)
    me.loops.foreach_get("vertex_index", lv)
    no = np.empty(nl * 3, np.float32)
    me.corner_normals.foreach_get("vector", no)
    no = no.reshape(-1, 3)
    uv = np.empty(nl * 2, np.float32)
    me.uv_layers.active.data.foreach_get("uv", uv)
    uv = uv.reshape(-1, 2)
    tri, face = np.empty(nt * 3, np.int32), np.empty(nt, np.int32)
    me.loop_triangles.foreach_get("loops", tri)
    me.loop_triangles.foreach_get("polygon_index", face)
    tri = tri.reshape(-1, 3)
    piece, mat = np.empty(len(me.polygons), np.int32), np.empty(len(me.polygons), np.int32)
    me.attributes["piece"].data.foreach_get("value", piece)
    me.polygons.foreach_get("material_index", mat)
    lamps = np.array([m.name in LAMPS for m in me.materials])

    at, action = joints(name, order, float(co[:, 1].min()), float(co[:, 1].max()))
    names = ["root"] + list(at)
    blob, views, accessors = bytearray(), [], []

    def add(a, kind, comp, target=None, bounds=False):
        while len(blob) % 4:
            blob.append(0)
        data = a.tobytes()
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data), **({"target": target} if target else {})})
        blob.extend(data)
        acc = {"bufferView": len(views) - 1, "componentType": comp, "count": len(a) if kind != "SCALAR" else a.size, "type": kind}
        if bounds:
            acc["min"], acc["max"] = a.min(0).tolist(), a.max(0).tolist()
        accessors.append(acc)
        return len(accessors) - 1

    # The rig the first guns have: the root lies on its back, the joints in Blender's metres.
    nodes = [{"name": "root", "rotation": [-math.sqrt(.5), 0, 0, math.sqrt(.5)], "children": [1]}]
    for n in at:
        x, y, z = at[n]
        nodes.append({"name": n, **({} if n == "receiver" else {"translation": [-x, -y, z]})})
    nodes[1]["children"] = list(range(2, len(nodes)))
    inverse = []
    for n in names:
        x, y, z = game(at[n]) if n != "root" else (0, 0, 0)
        turn = np.array([[1, 0, 0, 0], [0, 0, 1, 0], [0, -1, 0, 0], [0, 0, 0, 1]], np.float32)  # root's -90 degrees
        turn[:3, 3] = (x, y, z)
        inverse.append(np.linalg.inv(turn).T.astype(np.float32))                                # column by column
    ibm = add(np.stack(inverse).reshape(-1, 16), "MAT4", 5126)

    meshes, total = [], 0
    for index, p in enumerate(order):
        prims = []
        joint = names.index({"bolt": action, "slide": action, "magazine": "magazine"}.get(p, "receiver"))
        for glow in (False, True):
            pick = (piece[face] == index) & (lamps[mat[face]] == glow)
            if not pick.any():
                continue
            t = tri[pick]
            rows = np.concatenate([co[lv[t.ravel()]], no[t.ravel()], uv[t.ravel()]], 1).astype(np.float32)
            rows = np.round(rows, 6)
            rows, back = np.unique(rows, axis=0, return_inverse=True)
            pos = np.stack([-rows[:, 0], rows[:, 2], rows[:, 1]], 1)
            nor = np.stack([-rows[:, 3], rows[:, 5], rows[:, 4]], 1)
            nor /= np.maximum(np.linalg.norm(nor, axis=1, keepdims=True), 1e-6)
            tex = np.stack([rows[:, 6], 1 - rows[:, 7]], 1)
            n = len(rows)
            weights = np.zeros((n, 4), np.float32)
            weights[:, 0] = 1
            js = np.zeros((n, 4), np.uint8)
            js[:, 0] = joint
            prims.append({"attributes": {"POSITION": add(pos.astype(np.float32), "VEC3", 5126, 34962, True), "NORMAL": add(nor.astype(np.float32), "VEC3", 5126, 34962),
                                         "TEXCOORD_0": add(tex.astype(np.float32), "VEC2", 5126, 34962), "JOINTS_0": add(js, "VEC4", 5121, 34962), "WEIGHTS_0": add(weights, "VEC4", 5126, 34962)},
                          "indices": add(back.reshape(-1).astype(np.uint32), "SCALAR", 5125, 34963), "material": 1 if glow else 0})
            total += len(t)
        meshes.append({"name": p, "primitives": prims})
        nodes.append({"name": p, "mesh": len(meshes) - 1, "skin": 0})
    nodes.append({"name": name.capitalize() + " Rig", "children": [0] + list(range(len(names), len(names) + len(meshes)))})

    images = []
    for data in (picture(srgb(pics[0])), picture(pics[1], size // 2)):
        while len(blob) % 4:
            blob.append(0)
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data)})
        blob.extend(data)
        images.append({"bufferView": len(views) - 1, "mimeType": "image/jpeg"})
    while len(blob) % 4:
        blob.append(0)
    doc = {"asset": {"version": "2.0", "generator": "WRACKLINE tools/guns/export_guns.py"}, "scene": 0, "scenes": [{"nodes": [len(nodes) - 1]}], "nodes": nodes, "meshes": meshes,
           "skins": [{"inverseBindMatrices": ibm, "joints": list(range(len(names))), "name": name}], "accessors": accessors, "bufferViews": views, "buffers": [{"byteLength": len(blob)}],
           "samplers": [{"magFilter": 9729, "minFilter": 9987}], "images": images, "textures": [{"source": 0, "sampler": 0}, {"source": 1, "sampler": 0}],
           "materials": [{"name": "Gun", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicRoughnessTexture": {"index": 1}, "metallicFactor": 1, "roughnessFactor": 1},
                          "occlusionTexture": {"index": 1}},
                         {"name": "Lamp", "pbrMetallicRoughness": {"baseColorFactor": [.05, .4, .12, 1], "metallicFactor": 0, "roughnessFactor": .5}, "emissiveFactor": [.06, 1, .20]}]}
    text = json.dumps(doc, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, 12 + 8 + len(text) + 8 + len(blob)))
        f.write(struct.pack("<I4s", len(text), b"JSON") + text + struct.pack("<I4s", len(blob), b"BIN\0") + bytes(blob))
    lo, hi = co.min(0), co.max(0)
    print(f"[{name}] {total} triangles, {hi[0] - lo[0]:.3f} x {hi[2] - lo[2]:.3f} x {hi[1] - lo[1]:.3f} m, {os.path.getsize(path) / 1e6:.1f} MB", flush=True)


def main():
    out, size, samples = arg("--out", os.path.join(GAME, "assets/models/stage-03")), int(arg("--size", 2048)), int(arg("--samples", 8))
    os.makedirs(out, exist_ok=True)
    for m, colour in SHELL.items():
        R.LIB[m]["col"] = colour
    for name in sys.argv[1].split(","):
        R.begin()
        G.GUNS[name][0]()
        ob, order = join(name)
        unwrap(ob)
        pics = bake(ob, G.GUNS[name][4], size, samples)
        write(os.path.join(out, name + ".glb"), name, ob, order, pics, size)


if __name__ == "__main__":
    main()
