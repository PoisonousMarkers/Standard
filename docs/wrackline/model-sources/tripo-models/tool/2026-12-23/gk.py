"""gk: from Tripo's dense one-material mesh to a game file. Runs in Blender's Python (pip install bpy).

Space while working: Blender metres, Z up, the model faces -Y (its left is +X), the same as the style C reference scripts.
Space of the game file: +Y up, front -Z, right +X. write() converts: X = -x, Y = z, Z = y (scale and offset in `space`).
"""
import io
import json
import math
import struct
import time

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree
from PIL import Image

D, C = bpy.data, bpy.context
T0 = time.time()


def say(*a):
    print(f"[{time.time() - T0:5.0f}s]", *a, flush=True)


# ------------------------------------------------------------------------------------------------ meshes in and out
def fresh():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def only(*obs):
    bpy.ops.object.select_all(action="DESELECT")
    for o in obs:
        o.select_set(True)
    C.view_layer.objects.active = obs[0]


def bm_of(ob):
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    return bm


def load(path, name="tripo"):
    """Tripo's decoded GLB as one welded, closed object with the material gk understands."""
    bpy.ops.import_scene.gltf(filepath=path)
    ob = next(o for o in C.selected_objects if o.type == "MESH")
    mw = ob.matrix_world.copy()
    ob.parent = None
    ob.matrix_world = Matrix.Identity(4)
    ob.data.transform(mw)
    for a in ("custom_normal",):
        if a in ob.data.attributes:
            ob.data.attributes.remove(ob.data.attributes[a])
    bm = bm_of(ob)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-6)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    for f in bm.faces:
        f.smooth = True
    bm.to_mesh(ob.data)
    bm.free()
    old = ob.data.materials[0]
    img = {}
    for n in old.node_tree.nodes:
        if n.type == "TEX_IMAGE":
            k = n.image.name.split("_")[0].lower()
            img["col" if k.startswith("col") else "orm" if k.startswith("orm") else "nrm"] = n.image
    ob.data.materials[0] = tripo_material(name, **img)
    ob.name = name
    say("loaded", name, stat(ob))
    return ob


def tripo_material(name, col, orm, nrm):
    """Colour, ORM and normal pictures; the vertex layers `fix` (colour, alpha = how much) and `fix2` (rough, metal) paint over them."""
    m = D.materials.new("T_" + name)
    m.use_nodes = True
    nt = m.node_tree
    N, L = nt.nodes.new, nt.links.new
    b = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")

    def tex(im, data):
        t = N("ShaderNodeTexImage")
        t.image = im
        im.colorspace_settings.name = "Non-Color" if data else "sRGB"
        return t.outputs[0]

    def mix(f, a, c):
        x = N("ShaderNodeMix")
        x.data_type = "RGBA"
        L(f, x.inputs[0])
        L(a, x.inputs[6])
        L(c, x.inputs[7])
        return x.outputs[2]
    f1, f2 = N("ShaderNodeVertexColor"), N("ShaderNodeVertexColor")
    f1.layer_name, f2.layer_name = "fix", "fix2"
    c = mix(f1.outputs[1], tex(col, False), f1.outputs[0])
    o = mix(f1.outputs[1], tex(orm, True), f2.outputs[0])
    s = N("ShaderNodeSeparateColor")
    L(o, s.inputs[0])
    L(c, b.inputs["Base Color"])
    L(s.outputs[1], b.inputs["Roughness"])
    L(s.outputs[2], b.inputs["Metallic"])
    nm = N("ShaderNodeNormalMap")
    L(tex(nrm, True), nm.inputs[1])
    L(nm.outputs[0], b.inputs["Normal"])
    m["col"], m["orm"] = c.node.name, o.node.name
    return m


def flat_material(name, colour, rough=.55, metal=0.0):
    """Plain material for what Tripo never saw: caps, sockets, seats."""
    name = "flat_" + name
    if name in D.materials:
        return D.materials[name]
    m = D.materials.new(name)
    m.use_nodes = True
    b = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    b.inputs["Base Color"].default_value = (*lin(colour), 1)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    return m


def lin(h):
    if not isinstance(h, str):
        return tuple(h)
    v = [int(h.lstrip("#")[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    return tuple(x / 12.92 if x <= .04045 else ((x + .055) / 1.055) ** 2.4 for x in v)


def coords(ob):
    a = np.empty(len(ob.data.vertices) * 3, np.float32)
    ob.data.vertices.foreach_get("co", a)
    return a.reshape(-1, 3)


def paint(ob, where, colour, rough=.55, metal=0.0, amount=1.0):
    """Paints over Tripo's picture on the vertices where(co, normal, picture_colour) is true. Colours in linear light."""
    me = ob.data
    for n in ("fix", "fix2"):
        if n not in me.color_attributes:
            me.color_attributes.new(n, "FLOAT_COLOR", "POINT")
            me.color_attributes[n].data.foreach_set("color", np.zeros(len(me.vertices) * 4, np.float32))
    co = coords(ob)
    no = np.empty_like(co).ravel()
    me.vertices.foreach_get("normal", no)
    k = np.asarray(where(co, no.reshape(-1, 3), lambda: picked(ob)), np.float32) * amount
    for n, v in (("fix", (*lin(colour), 1)), ("fix2", (1, rough, metal, 1))):
        a = np.empty(len(co) * 4, np.float32)
        me.color_attributes[n].data.foreach_get("color", a)
        a = a.reshape(-1, 4)
        a[k > 0] = np.array(v, np.float32)
        a[k > 0, 3] = k[k > 0]
        me.color_attributes[n].data.foreach_set("color", a.ravel())
    say("painted", ob.name, int((k > 0).sum()), "points")


def picked(ob):
    """Tripo's picture colour at every vertex (sRGB 0..1)."""
    me = ob.data
    t = D.images[next(n.image.name for n in me.materials[0].node_tree.nodes if n.type == "TEX_IMAGE" and n.image.colorspace_settings.name == "sRGB")]
    w, h = t.size
    px = np.empty(w * h * 4, np.float32)
    t.pixels.foreach_get(px)
    px = px.reshape(h, w, 4)
    uv, vi = np.empty(len(me.loops) * 2, np.float32), np.empty(len(me.loops), np.int32)
    me.uv_layers[0].uv.foreach_get("vector", uv)
    me.loops.foreach_get("vertex_index", vi)
    uv = uv.reshape(-1, 2) % 1
    out = np.zeros((len(me.vertices), 3), np.float32)
    out[vi] = px[np.minimum((uv[:, 1] * h).astype(int), h - 1), np.minimum((uv[:, 0] * w).astype(int), w - 1), :3]
    return out


def stat(ob):
    bm = bm_of(ob)
    r = dict(tris=sum(len(f.verts) - 2 for f in bm.faces), open=sum(not e.is_manifold for e in bm.edges))
    bm.free()
    c = coords(ob)
    if len(c):
        r.update(lo=c.min(0).round(4).tolist(), hi=c.max(0).round(4).tolist())
    return r


def dup(ob, name):
    n = ob.copy()
    n.data = ob.data.copy()
    n.name = n.data.name = name
    C.scene.collection.objects.link(n)
    return n


def islands(ob, least=200):
    """Splits into connected pieces, largest first. Crumbs below `least` triangles are dropped."""
    only(ob)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.separate(type="LOOSE")
    bpy.ops.object.mode_set(mode="OBJECT")
    obs = sorted(C.selected_objects, key=lambda o: -len(o.data.polygons))
    for o in obs[:]:
        if len(o.data.polygons) < least:
            say("dropped a crumb of", len(o.data.polygons))
            obs.remove(o)
            D.objects.remove(o)
    return obs


def join(obs, name):
    only(*obs)
    if len(obs) > 1:
        bpy.ops.object.join()
    obs[0].name = name
    return obs[0]


def bvh_of(obs):
    V, F = [], []
    for o in obs:
        b = len(V)
        V += [o.matrix_world @ v.co for v in o.data.vertices]
        F += [[b + i for i in f.vertices] for f in o.data.polygons]
    return BVHTree.FromPolygons(V, F), np.array(V)


RIGHT_ANGLES = []
for _p in ((0, 1, 2), (0, 2, 1), (1, 0, 2), (1, 2, 0), (2, 0, 1), (2, 1, 0)):
    for _s in range(8):
        _m = np.zeros((3, 3))
        for _i, _q in enumerate(_p):
            _m[_i, _q] = -1 if _s >> _i & 1 else 1
        if np.linalg.det(_m) > 0:
            RIGHT_ANGLES.append(_m)


def fit(ob, refs, turns=None, points=3000, rounds=40, trim=.85, per_axis=True, shear=False):
    """Lays ob over the reference objects: tries right-angle turns, then nearest-point fitting with a scale for each axis."""
    bvh, R = bvh_of(refs)
    co = coords(ob).astype(np.float64)
    rng = np.random.default_rng(0)
    S = co[rng.choice(len(co), min(points, len(co)), False)]
    best = None

    def step(q, s, t, n, tr):
        for _ in range(n):
            p = q * s + t
            near = np.array([bvh.find_nearest(x)[0] for x in p])
            d = np.linalg.norm(near - p, axis=1)
            k = d <= np.quantile(d, tr)
            if per_axis:
                for i in range(3):
                    A = np.stack([q[k, i], np.ones(k.sum())], 1)
                    s[i], t[i] = np.linalg.lstsq(A, near[k, i], rcond=None)[0]
            else:
                qc, nc = q[k] - q[k].mean(0), near[k] - near[k].mean(0)
                s[:] = (qc * nc).sum() / (qc * qc).sum()
                t[:] = near[k].mean(0) - s * q[k].mean(0)
        return d
    for r in turns if turns is not None else RIGHT_ANGLES:
        q, full = S @ r.T, co @ r.T
        s = np.ptp(R, axis=0) / np.ptp(full, axis=0)
        if s.max() / s.min() > 1.8:
            continue
        t = (R.max(0) + R.min(0)) / 2 - s * (full.max(0) + full.min(0)) / 2
        d = step(q[:700], s, t, 8, trim)
        # points of the reference far from the model count too, or a mirrored fit looks as good
        if best is None or np.mean(d) < best[0]:
            best = (np.mean(d), r, s.copy(), t.copy())
    _, r, s, t = best
    d = step(S @ r.T, s, t, rounds, trim)
    m = np.eye(4)
    m[:3, :3], m[:3, 3] = np.diag(s) @ r, t
    ob.data.transform(Matrix(m.tolist()))
    ob.data.update()
    say("fitted", ob.name, "scale", s.round(3).tolist(), "mm off: middle", round(np.median(d) * 1000, 2), "worst tenth", round(np.quantile(d, .9) * 1000, 2))
    return m


# ------------------------------------------------------------------------------------------------ cutters
def _new(name, bm, mat):
    me = D.meshes.new(name)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    ob = D.objects.new(name, me)
    C.scene.collection.objects.link(ob)
    me.materials.append(mat or flat_material("inner", "#2E3032", .6))
    return ob


def box(lo, hi, mat=None, name="box", bevel=0):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1)
    for v in bm.verts:
        v.co = [lo[i] + (v.co[i] + .5) * (hi[i] - lo[i]) for i in range(3)]
    if bevel:
        bmesh.ops.bevel(bm, geom=bm.edges[:], offset=bevel, segments=1, affect="EDGES")
    return _new(name, bm, mat)


def prism(pts, axis, a, b, mat=None, name="prism"):
    """Closed outline pushed along an axis from a to b. pts are the other two coordinates in x, y, z order."""
    i = "xyz".index(axis)

    def at(p, w):
        q = list(p)
        q.insert(i, w)
        return q
    bm = bmesh.new()
    A, B = [bm.verts.new(at(p, a)) for p in pts], [bm.verts.new(at(p, b)) for p in pts]
    bm.faces.new(A)
    bm.faces.new(B[::-1])
    for k in range(len(pts)):
        j = (k + 1) % len(pts)
        bm.faces.new((A[k], B[k], B[j], A[j]))
    return _new(name, bm, mat)


def lathe(profile, origin, direction, mat=None, seg=32, name="lathe"):
    """Profile of (radius, height) turned round a line. Closed when it starts and ends at radius 0 or returns to its start."""
    q = Vector(direction).to_track_quat("Z", "Y").to_matrix().to_4x4()
    m = Matrix.Translation(origin) @ q
    loop = profile[0] == profile[-1]
    pr = profile[:-1] if loop else profile
    bm = bmesh.new()
    rings = [[bm.verts.new(m @ Vector((r * math.cos(2 * math.pi * k / seg), r * math.sin(2 * math.pi * k / seg), h))) for k in range(seg)] if r > 1e-9 else [bm.verts.new(m @ Vector((0, 0, h)))] for r, h in pr]
    for i in range(len(rings) - (0 if loop else 1)):
        a, b = rings[i], rings[(i + 1) % len(rings)]
        for k in range(seg):
            j = (k + 1) % seg
            v = [a[k % len(a)], a[j % len(a)], b[j % len(b)], b[k % len(b)]]
            v = list(dict.fromkeys(v))
            if len(v) > 2:
                bm.faces.new(v)
    return _new(name, bm, mat)


def cyl(r, a, b, mat=None, seg=32, name="cyl"):
    a, b = Vector(a), Vector(b)
    h = (b - a).length
    return lathe([(0, 0), (r, 0), (r, h), (0, h)], a, b - a, mat, seg, name)


def boo(ob, tool, op, keep=False):
    """INTERSECT, DIFFERENCE or UNION with a closed tool. New faces keep the tool's material."""
    m = ob.modifiers.new("b", "BOOLEAN")
    m.operation, m.solver, m.object = op, "MANIFOLD", tool
    m.material_mode = "TRANSFER"
    only(ob)
    bpy.ops.object.modifier_apply(modifier="b")
    if not keep:
        D.objects.remove(tool)
    return ob


# ------------------------------------------------------------------------------------------------ light version
def low(ob, tris, name, angle=38):
    """Fewer triangles by collapsing edges, tidy, shaded with hard edges above `angle` degrees."""
    n = dup(ob, name)
    for a in ("fix", "fix2"):
        if a in n.data.color_attributes:
            n.data.color_attributes.remove(n.data.color_attributes[a])
    have = stat(n)["tris"]
    if have > tris:
        m = n.modifiers.new("d", "DECIMATE")
        m.ratio = tris / have
        m.use_collapse_triangulate = True
        only(n)
        bpy.ops.object.modifier_apply(modifier="d")
    tidy(n, angle)
    return n


def tidy(n, angle=38):
    bm = bm_of(n)
    bmesh.ops.dissolve_degenerate(bm, dist=2e-5, edges=bm.edges)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    for f in bm.faces:
        f.smooth = True
    for e in bm.edges:
        e.smooth = not (len(e.link_faces) == 2 and e.calc_face_angle(0) > math.radians(angle))
    bm.to_mesh(n.data)
    bm.free()
    return n


def unwrap(obs, size=2048, gap=5, weight=None, cost=2.0, seam=2.0):
    """One sheet for all objects, by xatlas (pip install xatlas). weight: {object name: relative picture density}.
    The first unwrap of a shape is used by all its mirrored copies in write()."""
    import xatlas
    at = xatlas.Atlas()
    for o in obs:
        me = o.data
        k = (weight or {}).get(o.name, 1.0)
        vi = np.empty(len(me.loops), np.int32)
        me.loops.foreach_get("vertex_index", vi)
        no = np.empty(len(me.vertices) * 3, np.float32)
        me.vertices.foreach_get("normal", no)
        at.add_mesh(coords(o) * k, vi.reshape(-1, 3).astype(np.uint32), no.reshape(-1, 3))
    co, po = xatlas.ChartOptions(), xatlas.PackOptions()
    co.max_cost, co.normal_seam_weight, co.max_iterations = cost, seam, 2
    po.resolution, po.padding, po.bilinear, po.bruteForce, po.create_image = size, gap, True, True, False
    # find the density that still fits one sheet
    area = sum((weight or {}).get(o.name, 1.0) ** 2 * p.area for o in obs for p in o.data.polygons)
    dens, tried = size * (.60 / area) ** .5, 0
    at.generate(co, po)
    while True:
        po.texels_per_unit = dens
        at2 = at
        at.generate(co, po)
        if at.atlas_count == 1 and max(at.width, at.height) <= size:
            break
        dens *= .965
        tried += 1
    a = 0
    for i, o in enumerate(obs):
        vmap, idx, uv = at[i]
        me = o.data
        while me.uv_layers:
            me.uv_layers.remove(me.uv_layers[0])
        l = me.uv_layers.new(name="uv")
        uv = uv * [at.width / size, at.height / size]
        # xatlas keeps the order of triangles and corners
        l.uv.foreach_set("vector", uv[idx.ravel()].astype(np.float32).ravel())
        u = uv[idx]
        e, f = u[:, 1] - u[:, 0], u[:, 2] - u[:, 0]
        a += np.abs(e[:, 0] * f[:, 1] - e[:, 1] * f[:, 0]).sum() / 2
    say(f"sheet used {a:.0%}, {dens / 1000:.2f} pixels to the millimetre, {at.chart_count} patches, {tried} tries")


# ------------------------------------------------------------------------------------------------ pictures
def bake(pairs, size=2048, reach=.004, ao=.05, samples=(8, 48, 8), apart=4.0):
    """pairs: [(light object, [dense objects])]. Returns colour (sRGB), ORM and normal as uint8 arrays, top row first."""
    rc = lambda o: reach.get(o.name, reach[None]) if isinstance(reach, dict) else reach     # one reach, or one for each light object
    sc = C.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.render.bake.margin = 0          # a margin would paint over the neighbours baked before; one() grows all patches together at the end
    sc.world = sc.world or D.worlds.new("w")
    sc.world.light_settings.distance = ao
    keep = {}
    for i, (lo, his) in enumerate(pairs):
        for o in [lo] + his:
            keep[o] = o.matrix_world.copy()
            o.matrix_world = Matrix.Translation((i * apart, 0, 0)) @ o.matrix_world
            o.hide_render = False
    others = [o for o in sc.objects if o not in keep and not o.hide_render]
    for o in others:
        o.hide_render = True
    lowmat = D.materials.new("bake_target")
    lowmat.use_nodes = True
    node = lowmat.node_tree.nodes.new("ShaderNodeTexImage")
    lowmat.node_tree.nodes.active = node
    old = {}
    for lo, _ in pairs:
        old[lo] = [m for m in lo.data.materials], np.array([p.material_index for p in lo.data.polygons], np.int32)
        lo.data.materials.clear()
        lo.data.materials.append(lowmat)
    mats = {m for _, his in pairs for h in his for m in h.data.materials if m}
    back = {}
    for m in mats:
        nt = m.node_tree
        out = next(n for n in nt.nodes if n.type == "OUTPUT_MATERIAL")
        b = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
        e = nt.nodes.new("ShaderNodeEmission")
        back[m] = (nt, out, b, e)

    def source(m, what):
        nt, out, b, e = back[m]
        if "col" in m:
            return nt.nodes[m[what]].outputs[2]
        n = nt.nodes.new("ShaderNodeCombineColor")
        if what == "col":
            v = b.inputs["Base Color"].default_value[:3]
        else:
            v = (1, b.inputs["Roughness"].default_value, b.inputs["Metallic"].default_value)
        for i in range(3):
            n.inputs[i].default_value = v[i]
        return n.outputs[0]

    def one(kind, what, n, res):
        im = D.images.new("bake_" + (what or kind), res, res, alpha=True, float_buffer=True, is_data=True); im.generated_color = (0, 0, 0, 0)
        node.image = im
        for m in mats:
            nt, out, b, e = back[m]
            if kind == "EMIT":
                nt.links.new(source(m, what), e.inputs[0])
                nt.links.new(e.outputs[0], out.inputs[0])
            else:
                nt.links.new(b.outputs[0], out.inputs[0])
        sc.cycles.samples = n
        first = True
        for lo, his in pairs:
            bpy.ops.object.select_all(action="DESELECT")
            for h in his:
                h.select_set(True)
            lo.select_set(True)
            C.view_layer.objects.active = lo
            bpy.ops.object.bake(type=kind, use_clear=first, use_selected_to_active=True, cage_extrusion=rc(lo), max_ray_distance=rc(lo) * 4)
            first = False
        a = np.empty(res * res * 4, np.float32)
        im.pixels.foreach_get(a)
        D.images.remove(im)
        say("baked", what or kind)
        a = a.reshape(res, res, 4)[::-1]
        from scipy.ndimage import distance_transform_edt
        hit = a[:, :, 3] > .5
        if kind == "NORMAL": hit = one.hit           # Blender clears this picture to "flat" with full alpha
        else: one.hit = hit
        say("  covered", round(float(hit.mean()), 3))
        j = distance_transform_edt(~hit, return_distances=False, return_indices=True)
        return a[j[0], j[1], :3].copy()
    col = one("EMIT", "col", samples[0], size)
    orm = one("EMIT", "orm", samples[0], size)
    nrm = one("NORMAL", None, samples[2], size)
    sh = one("AO", None, samples[1], size // 2)
    sh = np.asarray(Image.fromarray((np.clip(sh[:, :, 0], 0, 1) * 255).astype(np.uint8)).resize((size, size), Image.BICUBIC), np.float32) / 255
    orm[:, :, 0] = sh
    for o, m in keep.items():
        o.matrix_world = m
    for o in others:
        o.hide_render = False
    for lo, (ms, idx) in old.items():
        lo.data.materials.clear()
        for m in ms:
            lo.data.materials.append(m)
        lo.data.polygons.foreach_set("material_index", idx)
    for nt, out, b, e in back.values():
        nt.links.new(b.outputs[0], out.inputs[0])
    col = np.where(col <= .0031308, col * 12.92, 1.055 * np.maximum(col, 1e-9) ** (1 / 2.4) - .055)
    return {k: (np.clip(v, 0, 1) * 255 + .5).astype(np.uint8) for k, v in dict(albedo=col, orm=orm, normal=nrm).items()}


def jpeg(a, quality):
    f = io.BytesIO()
    Image.fromarray(a).save(f, "JPEG", quality=quality, subsampling=0)
    return f.getvalue()


# ------------------------------------------------------------------------------------------------ the game file
def _mat(n):
    if "matrix" in n:
        return np.array(n["matrix"], float).reshape(4, 4).T
    m = np.eye(4)
    x, y, z, w = n.get("rotation", (0, 0, 0, 1))
    m[:3, :3] = [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                 [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]
    m[:3, :3] = m[:3, :3] @ np.diag(n.get("scale", (1, 1, 1)))
    m[:3, 3] = n.get("translation", (0, 0, 0))
    return m


def skeleton(path, move=None, add=None):
    """Joints of an existing game file with their turns kept. move: {name: (X, Y, Z)} in game metres. add: [(name, parent, (X, Y, Z))]."""
    b = open(path, "rb").read()
    n = struct.unpack("<I", b[12:16])[0]
    old = json.loads(b[20:20 + n])
    nodes = [dict(q) for q in old["nodes"]]
    par = {c: i for i, q in enumerate(nodes) for c in q.get("children", [])}

    def world(i):
        m = _mat(nodes[i])
        return world(par[i]) @ m if i in par else m
    joints = old["skins"][0]["joints"]
    W = {nodes[j]["name"]: world(j) for j in joints}
    P = {}
    for j in joints:
        p = par.get(j)
        P[nodes[j]["name"]] = nodes[p]["name"] if p in joints else None
    for k, v in (move or {}).items():
        W[k][:3, 3] = v
    for k, p, v in add or []:
        W[k] = W[p].copy()
        W[k][:3, 3] = v
        P[k] = p
    return dict(world=W, parent=P, name=old["skins"][0].get("name", "rig"))


def write(path, skel, pieces, pics, name, scale=1.0, offset=(0, 0, 0), glow=None):
    """pieces: [(name, object, joint, matrix or None, material key or None)]. glow: {key: dict(color=(r, g, b), strength=2)}.
    A piece without a key uses the picture set. A mirrored matrix is fine, the triangles are turned the right way round."""
    order = []

    def walk(j):
        order.append(j)
        for k, p in skel["parent"].items():
            if p == j:
                walk(k)
    for j, p in skel["parent"].items():
        if p is None:
            walk(j)
    idx = {j: i for i, j in enumerate(order)}
    nodes = []
    for j in order:
        w, p = skel["world"][j], skel["parent"][j]
        m = np.linalg.inv(skel["world"][p]) @ w if p else w
        q = Matrix(m[:3, :3].tolist()).to_quaternion()
        nd = dict(name=j, translation=[round(float(x), 7) for x in m[:3, 3]])
        if abs(q.w) < .999999:
            nd["rotation"] = [q.x, q.y, q.z, q.w]
        ch = [idx[k] for k in order if skel["parent"][k] == j]
        if ch:
            nd["children"] = ch
        nodes.append(nd)
    js = dict(asset=dict(version="2.0", generator="gk"), scene=0, nodes=nodes, meshes=[], accessors=[], bufferViews=[], images=[], textures=[], samplers=[dict(magFilter=9729, minFilter=9987)], materials=[])
    blob = bytearray()

    def put(data, target=None):
        while len(blob) % 4:
            blob.append(0)
        js["bufferViews"].append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data), **({"target": target} if target else {})})
        blob.extend(data)
        return len(js["bufferViews"]) - 1

    def acc(a, kind, comp, target=None, bounds=False):
        js["accessors"].append({"bufferView": put(a.tobytes(), target), "componentType": comp, "count": len(a), "type": kind, **({"min": a.min(0).tolist(), "max": a.max(0).tolist()} if bounds else {})})
        return len(js["accessors"]) - 1
    ibm = np.stack([np.linalg.inv(skel["world"][j]).T for j in order]).astype(np.float32)
    js["skins"] = [dict(name=skel["name"], joints=list(range(len(order))), inverseBindMatrices=acc(ibm.reshape(-1, 16), "MAT4", 5126))]
    for i, (k, data) in enumerate(pics.items()):
        js["images"].append(dict(name=f"{name}_{k}", mimeType="image/jpeg", bufferView=put(data)))
        js["textures"].append(dict(sampler=0, source=i))
    js["materials"].append(dict(name=name, pbrMetallicRoughness=dict(baseColorTexture=dict(index=0), metallicRoughnessTexture=dict(index=1), metallicFactor=1, roughnessFactor=1),
                                occlusionTexture=dict(index=1), normalTexture=dict(index=2)))
    mats = {None: 0}
    for k, g in (glow or {}).items():
        mats[k] = len(js["materials"])
        js["materials"].append(dict(name=k, pbrMetallicRoughness=dict(baseColorFactor=[*g.get("base", g["color"]), 1], metallicFactor=0, roughnessFactor=.5), emissiveFactor=list(g["color"]),
                                    extensions=dict(KHR_materials_emissive_strength=dict(emissiveStrength=g.get("strength", 2)))))
        js["extensionsUsed"] = ["KHR_materials_emissive_strength"]
    roots = [idx[j] for j, p in skel["parent"].items() if p is None]
    G = np.array([[-scale, 0, 0, offset[0]], [0, 0, scale, offset[1]], [0, scale, 0, offset[2]], [0, 0, 0, 1]], float)
    total, report = 0, []
    for pname, ob, joint, mtx, key in pieces:
        me = ob.data
        M = G @ np.array((mtx or Matrix.Identity(4)) @ ob.matrix_world)
        n = len(me.loops)
        assert n == 3 * len(me.polygons), pname + " is not triangulated"
        co, no, uv, vi = coords(ob), np.empty(n * 3, np.float32), np.zeros(n * 2, np.float32), np.empty(n, np.int32)
        me.corner_normals.foreach_get("vector", no)
        if me.uv_layers:
            me.uv_layers[0].uv.foreach_get("vector", uv)
        me.loops.foreach_get("vertex_index", vi)
        p = co[vi] @ M[:3, :3].T + M[:3, 3]
        q = no.reshape(-1, 3) @ np.linalg.inv(M[:3, :3])
        q /= np.maximum(np.linalg.norm(q, axis=1, keepdims=True), 1e-9)
        t = uv.reshape(-1, 2).copy()
        t[:, 1] = 1 - t[:, 1]
        rows = np.hstack([p, q, t]).astype(np.float32)
        _, first, ix = np.unique(np.round(rows, 5), axis=0, return_index=True, return_inverse=True)
        rows, tri = rows[first], ix.ravel().reshape(-1, 3)
        if np.linalg.det(M[:3, :3]) < 0:
            tri = tri[:, ::-1]
        a, b, c = (rows[tri[:, i], :3] for i in range(3))
        tri = tri[np.linalg.norm(np.cross(b - a, c - a), axis=1) > 1e-12]
        tri = tri.astype(np.uint16 if len(rows) < 65536 else np.uint32)
        total += len(tri)
        j = np.zeros((len(rows), 4), np.uint8)
        j[:, 0] = idx[joint]
        w = np.zeros((len(rows), 4), np.float32)
        w[:, 0] = 1
        js["meshes"].append(dict(name=pname, primitives=[dict(attributes=dict(
            POSITION=acc(rows[:, :3].copy(), "VEC3", 5126, 34962, True), NORMAL=acc(rows[:, 3:6].copy(), "VEC3", 5126, 34962), TEXCOORD_0=acc(rows[:, 6:].copy(), "VEC2", 5126, 34962),
            JOINTS_0=acc(j, "VEC4", 5121, 34962), WEIGHTS_0=acc(w, "VEC4", 5126, 34962)), indices=acc(tri.ravel(), "SCALAR", 5123 if tri.dtype == np.uint16 else 5125, 34963), material=mats[key])]))
        js["nodes"].append(dict(name=pname, mesh=len(js["meshes"]) - 1, skin=0))
        roots.append(len(js["nodes"]) - 1)
        report.append((pname, joint, len(tri), rows[:, :3].min(0).round(4).tolist(), rows[:, :3].max(0).round(4).tolist()))
    js["scenes"] = [dict(nodes=roots)]
    while len(blob) % 4:
        blob.append(0)
    js["buffers"] = [dict(byteLength=len(blob))]
    head = json.dumps(js, separators=(",", ":")).encode()
    head += b" " * (-len(head) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, 28 + len(head) + len(blob)) + struct.pack("<I4s", len(head), b"JSON") + head + struct.pack("<I4s", len(blob), b"BIN\0") + bytes(blob))
    for r in report:
        print("   ", *r)
    say(f"{path}: {total} triangles, {28 + len(head) + len(blob):,} bytes")
