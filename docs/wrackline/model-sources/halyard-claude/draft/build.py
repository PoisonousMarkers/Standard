"""Builds the Halyard, bakes its paint and writes halyard.glb.

  python build.py OUT.glb SKELETON.glb [size]     SKELETON: any Halyard whose joints are to be kept (Codex v02)
Needs: pip install bpy numpy pillow. The reference's style_c.py, real.py and kit.py are found through STYLES_SRC.
"""
import io
import json
import struct
import sys
import time

import shape as H
import real as R
import bmesh
import bpy
import numpy as np
from PIL import Image, ImageDraw

out, skeleton = sys.argv[1], sys.argv[2]
SIZE = int(sys.argv[3]) if len(sys.argv) > 3 else 2048
D, C = bpy.data, bpy.context
T0 = time.time()


def say(*a):
    print(f"[{time.time() - T0:5.0f}s]", *a, flush=True)


# ---------------------------------------------------------------------------------------- shapes, one object for each piece
H.make()
objs = {}
for i, (name, p) in enumerate(R.S.parts.items()):
    bm = bmesh.new()
    me0 = p["objs"][0].data
    bpy.ops.object.select_all(action="DESELECT")
    for o in p["objs"]:
        o.select_set(True)
    C.view_layer.objects.active = p["objs"][0]
    bpy.ops.object.join()
    ob = C.view_layer.objects.active
    m = ob.modifiers.new("t", "TRIANGULATE")
    m.keep_custom_normals = True
    bpy.ops.object.modifier_apply(modifier="t")
    ob.name = name
    ob.location.x = i * 1.0           # apart, so no piece leaves its shade on another
    objs[name] = ob
    bm.free()
say("triangles", {k: len(o.data.polygons) for k, o in objs.items()}, sum(len(o.data.polygons) for o in objs.values()))

# ---------------------------------------------------------------------------------------- one sheet for all pieces
bpy.ops.object.select_all(action="DESELECT")
for o in objs.values():
    while o.data.uv_layers:
        o.data.uv_layers.remove(o.data.uv_layers[0])
    o.data.uv_layers.new(name="uv")
    o.select_set(True)
bpy.ops.object.mode_set(mode="EDIT")
bpy.ops.mesh.select_all(action="SELECT")
bpy.ops.uv.smart_project(angle_limit=np.radians(60), island_margin=0, area_weight=.2, scale_to_bounds=False)
bpy.ops.uv.select_all(action="SELECT")
bpy.ops.uv.average_islands_scale()
bpy.ops.uv.pack_islands(rotate=True, rotate_method="AXIS_ALIGNED", margin_method="FRACTION", margin=3.0 / SIZE, shape_method="CONCAVE")
bpy.ops.object.mode_set(mode="OBJECT")
area = sum(abs(np.cross(*(np.array([o.data.uv_layers[0].uv[l].vector for l in f.loop_indices])[1:] - np.array(o.data.uv_layers[0].uv[f.loop_indices[0]].vector)))) / 2
           for o in objs.values() for f in o.data.polygons)
real = sum(f.area for o in objs.values() for f in o.data.polygons)
say(f"sheet used {area:.0%}, {SIZE * (area / real) ** .5 / 1000 / H.K:.1f} pixels to the millimetre")


# ---------------------------------------------------------------------------------------- markings, painted instead of modelled
def lettering(text, y, z, size):
    """Picture of a marking, with the place it covers: (image, y0, z0, dy, dz)."""
    keep = list(D.objects)
    R.S.parts["_t"] = dict(objs=[], pivot=None, parent=None)
    R.S.current = "_t"
    ob = R.kit.text(text, (0, 0, 0), size, "mark", depth=0)
    me = ob.data
    v = np.array([(p.co.x, p.co.z) for p in me.vertices])
    lo, hi = v.min(0) - size * .1, v.max(0) + size * .1
    k = 64 / size * 2
    w, h = (np.ceil((hi - lo) * k)).astype(int)
    im = Image.new("L", (int(w), int(h)), 0)
    d = ImageDraw.Draw(im)
    for f in me.polygons:
        d.polygon([((v[i, 0] - lo[0]) * k, h - (v[i, 1] - lo[1]) * k) for i in f.vertices], fill=255)
    im = im.resize((int(w) // 2, int(h) // 2), Image.LANCZOS)
    for o in list(D.objects):
        if o not in keep:
            D.objects.remove(o)
    del R.S.parts["_t"]
    px = np.asarray(im, np.float32)[::-1] / 255
    b = D.images.new(text, px.shape[1], px.shape[0], float_buffer=True, is_data=True)
    b.pixels.foreach_set(np.dstack([px] * 3 + [np.ones_like(px)]).ravel())
    b.pack()
    return b, y, z, lo, hi


MARKS = {"shell": [(lettering("HALYARD 6.5 CT", -.040, .062, .0085), "#3B3D3E")], "graphite": [(lettering("SAFE  FIRE", .012, .0225, .0042), "#8D8F90")]}


# ---------------------------------------------------------------------------------------- the reference's own materials, read out as light
def graph(m):
    """Builds the picture's material and returns its colour, roughness, metal and shade as sockets."""
    lib = R.LIB[m.name]
    R._build(m, .22)
    nt = m.node_tree
    N, L = nt.nodes.new, nt.links.new
    b = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")

    def src(name):
        s = b.inputs[name]
        if s.is_linked:
            return s.links[0].from_socket
        n = N("ShaderNodeCombineXYZ") if name == "Base Color" else N("ShaderNodeValue")
        if name == "Base Color":
            for i in range(3):
                n.inputs[i].default_value = s.default_value[i]
        else:
            n.outputs[0].default_value = s.default_value
        return n.outputs[0]
    col = src("Base Color")
    for (img, y, z, lo, hi), ink in MARKS.get(m.name, []):
        tc, sep = N("ShaderNodeTexCoord"), N("ShaderNodeSeparateXYZ")
        L(tc.outputs["Object"], sep.inputs[0])

        def mth(op, *a):
            n = N("ShaderNodeMath")
            n.operation = op
            for i, v in enumerate(a):
                if isinstance(v, (int, float)):
                    n.inputs[i].default_value = v
                else:
                    L(v, n.inputs[i])
            return n.outputs[0]
        # reads left to right on both sides: seen from +X the gun's front (-Y) is on the left
        sx = mth("SIGN", sep.outputs[0])
        u = mth("DIVIDE", mth("SUBTRACT", mth("MULTIPLY", mth("SUBTRACT", sep.outputs[1], y), sx), float(lo[0])), float(hi[0] - lo[0]))
        v = mth("DIVIDE", mth("SUBTRACT", mth("SUBTRACT", sep.outputs[2], z), float(lo[1])), float(hi[1] - lo[1]))
        cb, tex, geo, gs = N("ShaderNodeCombineXYZ"), N("ShaderNodeTexImage"), N("ShaderNodeNewGeometry"), N("ShaderNodeSeparateXYZ")
        L(u, cb.inputs[0])
        L(v, cb.inputs[1])
        tex.image, tex.extension, tex.interpolation = img, "CLIP", "Cubic"
        L(cb.outputs[0], tex.inputs[0])
        L(geo.outputs["Normal"], gs.inputs[0])
        face = mth("MULTIPLY", mth("GREATER_THAN", mth("ABSOLUTE", gs.outputs[0]), .9), mth("GREATER_THAN", mth("ABSOLUTE", sep.outputs[0]), .0195 * H.W))
        mx = N("ShaderNodeMix")
        mx.data_type = "RGBA"
        L(mth("MULTIPLY", mth("MULTIPLY", tex.outputs[0], face), .95), mx.inputs[0])
        L(col, mx.inputs[6])
        mx.inputs[7].default_value = (*R.kit.lin(ink), 1)
        col = mx.outputs[2]
    ao = N("ShaderNodeAmbientOcclusion")
    ao.samples = 8
    ao.inputs["Distance"].default_value = .03
    orm = N("ShaderNodeCombineColor")
    L(ao.outputs["AO"], orm.inputs[0])
    L(src("Roughness") if not lib.get("emit") else N("ShaderNodeValue").outputs[0], orm.inputs[1])
    L(src("Metallic"), orm.inputs[2])
    e = N("ShaderNodeEmission")
    o = next(n for n in nt.nodes if n.type == "OUTPUT_MATERIAL")
    t = N("ShaderNodeTexImage")
    nt.nodes.active = t
    return dict(b=b, e=e, o=o, t=t, col=col, orm=orm.outputs[0], links=nt.links)


sc = C.scene
R.kit._cycles(8)
sc.render.bake.margin, sc.render.bake.margin_type = 6, "EXTEND"
mats = [m for m in D.materials if any(m.name in o.data.materials for o in objs.values())]
for m in mats:
    m["low"] = 0
g = {m.name: graph(m) for m in mats}
bpy.ops.object.select_all(action="DESELECT")
for o in objs.values():
    o.select_set(True)
C.view_layer.objects.active = objs["body"]


def bake(kind, what, samples):
    im = D.images.new(what, SIZE, SIZE, float_buffer=True, is_data=True)
    for q in g.values():
        q["t"].image = im
        if kind == "EMIT":
            q["links"].new(q[what], q["e"].inputs[0])
            q["links"].new(q["e"].outputs[0], q["o"].inputs[0])
        else:
            q["links"].new(q["b"].outputs[0], q["o"].inputs[0])
    sc.cycles.samples = samples
    bpy.ops.object.bake(type=kind, use_clear=True)
    a = np.empty(SIZE * SIZE * 4, np.float32)
    im.pixels.foreach_get(a)
    D.images.remove(im)
    say("baked", what)
    return a.reshape(SIZE, SIZE, 4)[::-1, :, :3]


def srgb(a):
    return np.where(a <= .0031308, a * 12.92, 1.055 * np.maximum(a, 1e-9) ** (1 / 2.4) - .055)


def picture(a, quality):
    f = io.BytesIO()
    Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8)).save(f, "JPEG", quality=quality, subsampling=0)
    return f.getvalue()


pics = {"halyard_albedo": picture(srgb(bake("EMIT", "col", 8)), 93), "halyard_orm": picture(bake("EMIT", "orm", 8), 90), "halyard_normal": picture(bake("NORMAL", "normal", 4), 93)}

# ---------------------------------------------------------------------------------------- the file: same joints as the skeleton file, new meshes
raw = open(skeleton, "rb").read()
n = struct.unpack("<I", raw[12:16])[0]
old, bin0 = json.loads(raw[20:20 + n]), raw[28 + n:]
skin = old["skins"][0]
acc = old["accessors"][skin["inverseBindMatrices"]]
view = old["bufferViews"][acc["bufferView"]]
ibm = bin0[view.get("byteOffset", 0) + acc.get("byteOffset", 0):][:64 * acc["count"]]
names = [old["nodes"][j]["name"] for j in skin["joints"]]
keep = [i for i, q in enumerate(old["nodes"]) if "mesh" not in q]
new = {i: k for k, i in enumerate(keep)}
nodes = [{**old["nodes"][i], **({"children": [new[c] for c in old["nodes"][i]["children"] if c in new]} if "children" in old["nodes"][i] else {})} for i in keep]
js = dict(asset=dict(version="2.0", generator="halyard build.py"), scene=0, nodes=nodes, meshes=[], accessors=[], bufferViews=[], images=[], textures=[], samplers=[dict(magFilter=9729, minFilter=9987)],
          skins=[dict(name=skin["name"], joints=[new[j] for j in skin["joints"]], inverseBindMatrices=0)])
blob = bytearray()


def put(data, target=None):
    while len(blob) % 4:
        blob.append(0)
    js["bufferViews"].append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data), **({"target": target} if target else {})})
    blob.extend(data)
    return len(js["bufferViews"]) - 1


def accessor(a, kind, comp, target, bounds=False):
    js["accessors"].append({"bufferView": put(a.tobytes(), target), "componentType": comp, "count": len(a), "type": kind,
                            **({"min": a.min(0).tolist(), "max": a.max(0).tolist()} if bounds else {})})
    return len(js["accessors"]) - 1


js["accessors"].append(dict(bufferView=put(ibm), componentType=5126, count=acc["count"], type="MAT4"))
roots = [k for k in range(len(nodes)) if not any(k in q.get("children", []) for q in nodes)]
WHERE = {"body": "receiver", "bolt": "bolt", "barrel": "receiver", "sight": "sight", "magazine": "magazine"}
total = 0
for name, o in objs.items():
    me = o.data
    k = len(me.loops)
    co, no, uv, vi = np.empty(len(me.vertices) * 3, np.float32), np.empty(k * 3, np.float32), np.empty(k * 2, np.float32), np.empty(k, np.int32)
    me.vertices.foreach_get("co", co)
    me.corner_normals.foreach_get("vector", no)
    me.uv_layers[0].uv.foreach_get("vector", uv)
    me.loops.foreach_get("vertex_index", vi)
    p = co.reshape(-1, 3)[vi]
    # half a turn about the upright axis, then metres of the game file: X = -x, Y = z, Z = y
    p = np.stack([-p[:, 0] * H.K, p[:, 2] * H.K + H.OZ, p[:, 1] * H.K + H.OY], 1)
    q = no.reshape(-1, 3)
    q = np.stack([-q[:, 0], q[:, 2], q[:, 1]], 1)
    q /= np.maximum(np.linalg.norm(q, axis=1, keepdims=True), 1e-9)
    t = uv.reshape(-1, 2).copy()
    t[:, 1] = 1 - t[:, 1]
    rows = np.hstack([p, q, t]).astype(np.float32)
    _, first, idx = np.unique(np.round(rows, 5), axis=0, return_index=True, return_inverse=True)
    rows, idx = rows[first], idx.ravel().astype(np.uint16 if len(first) < 65536 else np.uint32)
    tri = idx.reshape(-1, 3)
    a, b, c = (rows[tri[:, i], :3] for i in range(3))
    ok = np.linalg.norm(np.cross(b - a, c - a), axis=1) > 1e-12
    tri = tri[ok]
    total += len(tri)
    j = np.zeros((len(rows), 4), np.uint8)
    j[:, 0] = names.index(WHERE[name])
    w = np.zeros((len(rows), 4), np.float32)
    w[:, 0] = 1
    js["meshes"].append(dict(name=name, primitives=[dict(attributes=dict(
        POSITION=accessor(rows[:, :3].copy(), "VEC3", 5126, 34962, True), NORMAL=accessor(rows[:, 3:6].copy(), "VEC3", 5126, 34962), TEXCOORD_0=accessor(rows[:, 6:].copy(), "VEC2", 5126, 34962),
        JOINTS_0=accessor(j, "VEC4", 5121, 34962), WEIGHTS_0=accessor(w, "VEC4", 5126, 34962)), indices=accessor(tri.ravel(), "SCALAR", 5123 if idx.dtype == np.uint16 else 5125, 34963), material=0)]))
    js["nodes"].append(dict(name=name, mesh=len(js["meshes"]) - 1, skin=0))
    roots.append(len(js["nodes"]) - 1)
js["scenes"] = [dict(nodes=roots)]
for i, (name, data) in enumerate(pics.items()):
    js["images"].append(dict(name=name, mimeType="image/jpeg", bufferView=put(data)))
    js["textures"].append(dict(sampler=0, source=i))
js["materials"] = [dict(name="Halyard", pbrMetallicRoughness=dict(baseColorTexture=dict(index=0), metallicRoughnessTexture=dict(index=1), metallicFactor=1, roughnessFactor=1),
                        occlusionTexture=dict(index=1), normalTexture=dict(index=2))]
while len(blob) % 4:
    blob.append(0)
js["buffers"] = [dict(byteLength=len(blob))]
head = json.dumps(js, separators=(",", ":")).encode()
head += b" " * (-len(head) % 4)
with open(out, "wb") as f:
    f.write(struct.pack("<4sII", b"glTF", 2, 28 + len(head) + len(blob)) + struct.pack("<I4s", len(head), b"JSON") + head + struct.pack("<I4s", len(blob), b"BIN\0") + bytes(blob))
say(f"{out}: {total} triangles, {28 + len(head) + len(blob):,} bytes")
