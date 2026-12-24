"""From the drawn container to the game's file: one mesh for each part, one set of pictures for all of them.

Faces nobody can ever see go, shut or open. The parts are baked apart from each other, so a lid throws no shade into its box.
"""
import io
import json
import os
import struct

import box as B
import bpy
import bmesh
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from PIL import Image, ImageDraw

C, D = bpy.context, bpy.data


SMALL = {"straw", "rag", "slot", "foam"}                                   # nobody looks closely at these


def faces_seen(kind):
    """{object: {face: how much of the picture it is worth}} for those that some line from outside reaches, shut or open."""
    seen = {}
    ways = []
    for i in range(64):
        z, a = 1 - 2 * (i + .5) / 64, i * 2.399963
        r = (1 - z * z) ** .5
        ways.append(Vector((r * np.cos(a), r * np.sin(a), z)))
    # A box is looked into by someone who stands before it: these see what the few ways above miss.
    h, d = B.KINDS[kind]["size"][1] + B.KINDS[kind].get("mount", 0), B.KINDS[kind]["size"][2]
    eyes = [Vector((x, -d / 2 - far, z)) for x in (-1.2, -.7, -.3, 0, .3, .7, 1.2) for far in (.25, .8, 1.6) for z in (h * .5, 1.1, 1.65, h + .5)]
    for t in (0, 1):
        now, verts, polys, owner = B.poses(kind, t), [], [], []
        for name, p in B.S.parts.items():
            m = B.pose_of(name, now)
            for o in p["objs"]:
                n = len(verts)
                verts += [m @ v.co for v in o.data.vertices]
                o.data.calc_loop_triangles()                             # by triangles: a bent face's middle lies below it
                for f in o.data.loop_triangles:
                    polys.append([n + i for i in f.vertices])
                    owner.append((o, f.polygon_index, m.to_3x3() @ f.normal))
        tree = BVHTree.FromPolygons(verts, polys)
        for poly, (o, index, no) in zip(polys, owner):
            if index in seen.setdefault(o, {}):
                continue
            a, b, c = (verts[i] for i in poly)
            k = min(9, 2 + int(max((b - a).length, (c - a).length, (c - b).length) / .03))
            for p in [a + (b - a) * ((u + .34) / k) + (c - a) * ((v + .34) / k) for u in range(k) for v in range(k - u)]:
                p = p + no * 2e-4
                if any(w.dot(no) > .05 and tree.ray_cast(p, w)[0] is None for w in ways) or any(_sees(tree, p, no, e) for e in eyes):
                    seen[o][index] = (.35 if no.z < -.7 else .4 if no.y > .7 else 1.25 if no.y < -.7 else .9) if t == 0 else .6
                    break
    return seen


def _sees(tree, p, no, eye):
    way = eye - p
    return way.dot(no) > 0 and tree.ray_cast(p, way.normalized(), way.length)[0] is None


def join(kind):
    seen = faces_seen(kind)
    names = [n for n, p in B.S.parts.items() if p["objs"]]
    obs, before = [], 0
    for index, name in enumerate(names):
        away = Vector((4.0 * index, 0, 0))                               # apart, so that none shades another
        for o in B.S.parts[name]["objs"]:
            B.dress_mesh(o)
            before += sum(len(f.vertices) - 2 for f in o.data.polygons)
            bm = bmesh.new()
            bm.from_mesh(o.data)
            layer = bm.faces.layers.int.new("piece")
            bm.faces.ensure_lookup_table()
            for f in bm.faces:
                f[layer] = index
            worth = bm.faces.layers.float.new("worth")
            for f in bm.faces:
                f[worth] = seen[o].get(f.index, 0) * (.5 if o.data.materials[0].name in SMALL else 1)
            bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.index not in seen[o]], context="FACES")
            bmesh.ops.translate(bm, vec=away, verts=bm.verts)
            bm.to_mesh(o.data)
            bm.free()
            if len(o.data.polygons):
                obs.append(o)
    bpy.ops.object.select_all(action="DESELECT")
    for o in obs:
        o.select_set(True)
    C.view_layer.objects.active = obs[0]
    bpy.ops.object.join()
    ob = C.view_layer.objects.active
    print(f"  {before} triangles drawn, {sum(len(p.vertices) - 2 for p in ob.data.polygons)} of them can be seen", flush=True)
    return ob, names


def unwrap(ob, size):
    gap = 3.0 / size
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=np.radians(55), island_margin=gap, scale_to_bounds=False)
    bpy.ops.uv.select_all(action="SELECT")
    bpy.ops.uv.average_islands_scale()
    bpy.ops.object.mode_set(mode="OBJECT")
    me = ob.data
    _weigh(me)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.uv.select_all(action="SELECT")
    bpy.ops.uv.pack_islands(margin=gap, margin_method="ADD", rotate=True, shape_method="CONCAVE")
    bpy.ops.object.mode_set(mode="OBJECT")
    twice, used = _overlap(me)
    print(f"  {used * 100:.0f} % of the picture is used" + (f"  !! {twice * 100:.2f} % OF IT TWICE" if twice > 1e-4 else ""))
    me.calc_loop_triangles()
    uv = np.empty(len(me.loops) * 2, np.float32)
    me.uv_layers.active.data.foreach_get("uv", uv)
    uv = uv.reshape(-1, 2)
    tri = np.array([t.loops for t in me.loop_triangles])
    a, b, c = uv[tri[:, 0]], uv[tri[:, 1]], uv[tri[:, 2]]
    used = np.abs((b[:, 0] - a[:, 0]) * (c[:, 1] - a[:, 1]) - (b[:, 1] - a[:, 1]) * (c[:, 0] - a[:, 0])).sum() / 2
    area = sum(p.area for p in me.polygons)
    print(f"  {size * (used / area) ** .5 / 100:.1f} points to a centimetre", flush=True)


def _islands(bm, uv):
    left = set(bm.faces)
    while left:
        island, todo = [], [left.pop()]
        while todo:
            f = todo.pop()
            island.append(f)
            for a in f.loops:
                b = a.link_loop_radial_next
                if b.face in left and (a[uv].uv - b.link_loop_next[uv].uv).length_squared < 1e-12 and (a.link_loop_next[uv].uv - b[uv].uv).length_squared < 1e-12:
                    left.discard(b.face)
                    todo.append(b.face)
        yield island


def _weigh(me):
    """Islands of faces that matter less become smaller."""
    bm = bmesh.new()
    bm.from_mesh(me)
    uv, worth = bm.loops.layers.uv.active, bm.faces.layers.float["worth"]
    for island in _islands(bm, uv):
        k = max(f[worth] for f in island)
        for f in island:
            for a in f.loops:
                a[uv].uv *= k
    bm.to_mesh(me)
    bm.free()


def _overlap(me, n=1024):
    """Shares of the picture that belong to two islands, and to any."""
    bm = bmesh.new()
    bm.from_mesh(me)
    uv, total = bm.loops.layers.uv.active, np.zeros((n + 4, n + 4), np.uint8)
    for island in _islands(bm, uv):
        faces = [[(a[uv].uv.x * n, a[uv].uv.y * n) for a in f.loops] for f in island]
        at = [p for f in faces for p in f]
        x0, y0 = int(min(p[0] for p in at)), int(min(p[1] for p in at))
        im = Image.new("L", (int(max(p[0] for p in at)) - x0 + 2, int(max(p[1] for p in at)) - y0 + 2), 0)
        for f in faces:
            ImageDraw.Draw(im).polygon([(x - x0 - .5, y - y0 - .5) for x, y in f], fill=1)
        a = np.asarray(im)[:n + 4 - y0, :n + 4 - x0]
        total[y0:y0 + a.shape[0], x0:x0 + a.shape[1]] += a
    bm.free()
    return (total > 1).mean(), (total > 0).mean()


def pixels(img):
    a = np.empty(img.size[0] * img.size[1] * 4, np.float32)
    img.pixels.foreach_get(a)
    return a.reshape(img.size[1], img.size[0], 4)[::-1, :, :3].copy()


def bake(ob, size, samples):
    img = D.images.new("bake", size, size, float_buffer=True)
    img.colorspace_settings.name = "Non-Color"
    nodes = []
    for m in ob.data.materials:
        B.surface(m)
        nt = m.node_tree
        b = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
        out = next(n for n in nt.nodes if n.type == "OUTPUT_MATERIAL")
        e, t = nt.nodes.new("ShaderNodeEmission"), nt.nodes.new("ShaderNodeTexImage")
        t.image = img
        nt.nodes.active = t
        nodes.append((nt, b, out, e))
    B.kit._cycles(samples)
    C.scene.render.bake.margin = 6
    C.scene.cycles.max_bounces = 0
    bpy.ops.object.bake(type="NORMAL")
    normal = pixels(img)

    def into(nt, b, socket, to):
        s = b.inputs[socket]
        if s.links:
            nt.links.new(s.links[0].from_socket, to)
        else:
            to.default_value = tuple(s.default_value) if socket == "Base Color" else s.default_value
    for nt, b, out, e in nodes:
        into(nt, b, "Base Color", e.inputs[0])
        nt.links.new(e.outputs[0], out.inputs[0])
    bpy.ops.object.bake(type="EMIT")
    colour = pixels(img)
    for nt, b, out, e in nodes:
        ao, near, both, all3 = (nt.nodes.new("ShaderNode" + k) for k in ("AmbientOcclusion", "AmbientOcclusion", "Math", "CombineColor"))
        ao.samples, near.samples = 10, 4
        ao.inputs["Distance"].default_value, near.inputs["Distance"].default_value = .45, .03     # the dark at the bottom of a box, and its corners
        both.operation = "MULTIPLY"
        nt.links.new(ao.outputs["AO"], both.inputs[0])
        nt.links.new(near.outputs["AO"], both.inputs[1])
        nt.links.new(both.outputs[0], all3.inputs[0])
        into(nt, b, "Roughness", all3.inputs[1])
        into(nt, b, "Metallic", all3.inputs[2])
        nt.links.new(all3.outputs[0], e.inputs[0])
    bpy.ops.object.bake(type="EMIT")
    rest_of_it = pixels(img)
    for nt, b, out, e in nodes:
        a, far = nt.nodes.new("ShaderNodeAttribute"), nt.nodes.new("ShaderNodeVectorMath")
        a.attribute_name = "rest"
        far.inputs[1].default_value = (AWAY, AWAY, AWAY)                 # light can't be negative
        nt.links.new(a.outputs["Vector"], far.inputs[0])
        nt.links.new(far.outputs[0], e.inputs[0])
    C.scene.cycles.samples = 1
    img.pixels.foreach_set(np.zeros(size * size * 4, np.float32))
    bpy.ops.object.bake(type="EMIT")
    drips(colour, rest_of_it, pixels(img) - AWAY)
    return colour, rest_of_it, normal


AWAY = 8.0


def drips(colour, orm, at):
    """The black that iron leaves in wet wood and the brown it leaves on paint: a ring round each nail and a run below it."""
    r = np.random.default_rng(len(B.DRIPS) + 5)
    flat, c, o = at.reshape(-1, 3), colour.reshape(-1, 3), orm.reshape(-1, 3)
    for p, no, rad, on in B.DRIPS:
        n = np.array(no, np.float32)
        side = np.cross(n, (0, 0, 1)) if abs(n[2]) < .7 else np.array((1.0, 0, 0))
        down = np.array((0, 0, -1.0)) if abs(n[2]) < .7 else np.array((0, -1.0, 0))
        long = rad * r.uniform(2, 16) if abs(n[2]) < .7 else rad * 1.5
        reach = long + rad * 4
        i = np.flatnonzero((np.abs(flat - np.array(p, np.float32)) < reach).all(1))
        if not len(i):
            continue
        d = flat[i] - np.array(p, np.float32)
        u, v, h = d @ side, d @ down, np.abs(d @ n)
        k = r.uniform(0, 9)
        u = u + rad * .5 * np.sin(v * 210 + k) * np.clip(v / .03, 0, 1)
        ring = np.clip(1.6 - np.hypot(u, v) / (rad * 2.2), 0, 1) ** 1.3 * .75
        run = np.clip(1.25 - np.abs(u) / (rad * (1.0 + .4 * np.sin(v * 90 + k))), 0, 1) * np.clip(1 - v / long, 0, 1) * (v > -rad) * r.uniform(.35, .9)
        f = (np.maximum(ring, run) * (h < .014) * r.uniform(.6, 1.0))[:, None]
        to = np.array((.018, .014, .011) if on == "wood" else (.055, .020, .008), np.float32)
        c[i] = c[i] * (1 - f * .8) + to * f * .8
        o[i, 1] = o[i, 1] * (1 - f[:, 0] * .7) + .85 * f[:, 0] * .7


def srgb(a):
    a = np.clip(a, 0, 1)
    return np.where(a <= .0031308, a * 12.92, 1.055 * np.power(a, 1 / 2.4) - .055)


def picture(a, size, quality):
    im = Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8))
    if size != im.size[0]:
        im = im.resize((size, size), Image.LANCZOS)
    out = io.BytesIO()
    im.save(out, "JPEG", quality=quality, subsampling=0)
    return out.getvalue()


def write(path, ob, names, pics, size):
    me = ob.data
    me.calc_loop_triangles()
    nl, nt = len(me.loops), len(me.loop_triangles)
    get = lambda src, name, n, kind: (src.foreach_get(name, a := np.empty(n, kind)), a)[1]  # noqa: E731
    co = get(me.vertices, "co", len(me.vertices) * 3, np.float32).reshape(-1, 3)
    lv = get(me.loops, "vertex_index", nl, np.int32)
    no = get(me.corner_normals, "vector", nl * 3, np.float32).reshape(-1, 3)
    uv = get(me.uv_layers.active.data, "uv", nl * 2, np.float32).reshape(-1, 2)
    tri = get(me.loop_triangles, "loops", nt * 3, np.int32).reshape(-1, 3)
    face = get(me.loop_triangles, "polygon_index", nt, np.int32)
    piece = get(me.attributes["piece"].data, "value", len(me.polygons), np.int32)
    blob, views, accessors = bytearray(), [], []

    def add(a, kind, comp, target, bounds=False):
        while len(blob) % 4:
            blob.append(0)
        data = a.tobytes()
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data), "target": target})
        blob.extend(data)
        acc = {"bufferView": len(views) - 1, "componentType": comp, "count": a.size if kind == "SCALAR" else len(a), "type": kind}
        if bounds:
            acc["min"], acc["max"] = a.min(0).tolist(), a.max(0).tolist()
        accessors.append(acc)
        return len(accessors) - 1
    nodes, meshes, total = [], [], 0
    for index, name in enumerate(names):
        t = tri[piece[face] == index]
        if not len(t):
            continue
        at = co[lv[t.ravel()]] - np.array([4.0 * index, 0, 0], np.float32)
        rows = np.round(np.concatenate([at, no[t.ravel()], uv[t.ravel()]], 1), 6).astype(np.float32)
        rows, back = np.unique(rows, axis=0, return_inverse=True)
        pos = np.stack([-rows[:, 0], rows[:, 2], rows[:, 1]], 1).astype(np.float32)
        nor = np.stack([-rows[:, 3], rows[:, 5], rows[:, 4]], 1)
        nor = (nor / np.maximum(np.linalg.norm(nor, axis=1, keepdims=True), 1e-6)).astype(np.float32)
        tex = np.stack([rows[:, 6], 1 - rows[:, 7]], 1).astype(np.float32)
        glow = name == "lamp"
        meshes.append({"name": name, "primitives": [{"attributes": {"POSITION": add(pos, "VEC3", 5126, 34962, True), "NORMAL": add(nor, "VEC3", 5126, 34962), "TEXCOORD_0": add(tex, "VEC2", 5126, 34962)},
                                                     "indices": add(back.reshape(-1).astype(np.uint32), "SCALAR", 5125, 34963), "material": 1 if glow else 0}]})
        nodes.append({"name": name, "mesh": len(meshes) - 1})
        total += len(t)
    images = []
    for data in (picture(srgb(pics[0]), size, 90), picture(pics[1], size // 2, 88), picture(pics[2], size, 90)):
        while len(blob) % 4:
            blob.append(0)
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data)})
        blob.extend(data)
        images.append({"bufferView": len(views) - 1, "mimeType": "image/jpeg"})
    while len(blob) % 4:
        blob.append(0)
    look = {"name": "Container", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicRoughnessTexture": {"index": 1}, "metallicFactor": 1, "roughnessFactor": 1},
            "occlusionTexture": {"index": 1}, "normalTexture": {"index": 2}}
    lamp = {"name": "Lamp", "pbrMetallicRoughness": {"baseColorFactor": [.8, .82, .85, 1], "metallicFactor": 0, "roughnessFactor": .35}, "emissiveFactor": [1, 1, 1]}
    doc = {"asset": {"version": "2.0", "generator": "WRACKLINE tools/containers"}, "scene": 0, "scenes": [{"nodes": list(range(len(nodes)))}], "nodes": nodes, "meshes": meshes,
           "accessors": accessors, "bufferViews": views, "buffers": [{"byteLength": len(blob)}], "samplers": [{"magFilter": 9729, "minFilter": 9987}], "images": images,
           "textures": [{"source": i, "sampler": 0} for i in range(3)], "materials": [look, lamp] if "lamp" in names else [look]}
    text = json.dumps(doc, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, 12 + 8 + len(text) + 8 + len(blob)))
        f.write(struct.pack("<I4s", len(text), b"JSON") + text + struct.pack("<I4s", len(blob), b"BIN\0") + bytes(blob))
    print(f"  {path}: {total} triangles, {os.path.getsize(path) / 1e6:.1f} MB", flush=True)


def run(kind, out, size, samples):
    os.makedirs(out, exist_ok=True)
    ob, names = join(kind)
    unwrap(ob, size)
    write(os.path.join(out, kind + ".glb"), ob, names, bake(ob, size, samples), size)
