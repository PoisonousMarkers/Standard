"""Makes a game-ready robot: python ready.py <robot> [--size 2048] [--quick] [--nobake]
Builds the detailed machine and its light version from the same script, unwraps the light one, bakes colour, normals and
occlusion/roughness/metal on to it, and writes <robot>.glb and <robot>.json with joints, pieces and hit shapes.

What is special to a robot stands in g_<robot>.py:
  JOINTS  [(name, parent, place)]       place: a part's name (its pivot) or a point, in the kit's space (Z up, front -Y)
  MESHES  {part: (mesh, joint)}         every part of the build; "" leaves it out
  GLOW    {part: (mesh, joint)}         what the amber pieces of that part become
  LAMP    {part: (mesh, joint)}         and its lamps
  SHARE   [(from, to, matrix)]          `to` is a copy of `from` and uses the same place in the pictures
  HITS    [(part, joint, shape, middle, size[, turn])]
  MULTI   names of pieces that hang on several joints at once
  CHARGE  names of pieces that look like the rest but can be made to glow (dark in the file)
  LOW     settings for low.py; SCALE {part: factor} about the pivot; DENSE {part: factor} more or less picture for it
  prepare(P) may change the low or the detailed parts after they are built."""
import importlib
import json
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy  # noqa: E402
import bmesh  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402
from mathutils.bvhtree import BVHTree  # noqa: E402

OUT = "/home/user/w/out/ready"
C, D = bpy.context, bpy.data
GLOWS, LAMPS = ("amber", "red_cell"), ("lamp",)
MIRROR = Matrix.Diagonal((-1, 1, 1, 1))
T0 = time.time()


def say(*a):
    print(f"[{time.time() - T0:5.0f}s]", *a, flush=True)


def build(name, g):
    """Both versions, as {part: object} in the rest pose, and the pivots."""
    import rk
    mod = importlib.import_module("r_" + name)
    fl, sc = mod.SPEC.get("floating", False), mod.SPEC.get("scale", 1.)
    rk.begin(fl, sc)
    mod.build()
    import low
    low.right_way()
    high = rk.assemble("H_")
    low.on(**getattr(g, "LOW", {}))
    for k in [k for k in sys.modules if k.startswith("r_")]:
        importlib.reload(sys.modules[k])
    mod = sys.modules["r_" + name]
    rk.S.parts = {}
    rk.part("body")
    mod.build()
    low.tidy()
    lo = rk.assemble("L_")
    piv = {k[2:]: v.copy() for k, v in rk.PIV.items() if k.startswith("L_")}
    for P in (high, lo):
        for k, o in P.items():
            o.parent = None
            o.location = piv[k]
            f = getattr(g, "SCALE", {}).get(k)
            if f and o.type == "MESH":
                o.data.transform(Matrix.Scale(f, 4))
    if hasattr(g, "prepare"):
        g.prepare(high, lo, piv)
    copies = {b for _, b, _ in getattr(g, "SHARE", [])}
    alone = {k: o for k, o in lo.items() if o.type == "MESH" and k not in copies}
    for _ in range(3):                                      # what was brought out may now share a plane with something else
        n = settle(alone)
        say("faces brought out of a shared plane:", n)
        if n < 3:
            break
    C.view_layer.update()
    return high, lo, piv


def settle(P, by=.0008, near=4e-4):
    """Two faces in one plane flicker in the game. Of two shells that share a plane, the smaller one's face is brought out a hair."""
    T, own, plane = [], [], []                              # triangles in the kit's space, their shell, their normal
    shells = []                                             # (object, vertices, area)
    for k, o in P.items():
        me = o.data
        up = list(range(len(me.vertices)))

        def root(a):
            while up[a] != a:
                up[a] = up[up[a]]
                a = up[a]
            return a
        at = {}                                             # split corners at one point belong together
        for v in me.vertices:
            q = tuple(round(x, 5) for x in v.co)
            up[root(v.index)] = root(at.setdefault(q, v.index))
        for e in me.edges:
            up[root(e.vertices[0])] = root(e.vertices[1])
        me.calc_loop_triangles()
        num = {}
        for t in me.loop_triangles:
            a = root(t.vertices[0])
            if a not in num:
                num[a] = len(shells)
                shells.append([o, [], 0.])
            shells[num[a]][2] += t.area
            T += [me.vertices[i].co + o.location for i in t.vertices]
            own.append(num[a])
            plane.append(t.normal.copy())
        for v in me.vertices:
            if root(v.index) in num:
                shells[num[root(v.index)]][1].append(v.index)
    tree = BVHTree.FromPolygons(T, [(i, i + 1, i + 2) for i in range(0, len(T), 3)])
    move = {}
    for i, n in enumerate(plane):
        a, b, c = T[i * 3:i * 3 + 3]
        if n.length < .5:
            continue
        k = max(2, min(8, math.ceil(max((b - a).length, (c - b).length, (a - c).length) / .025)))
        for u, v in [((x + .5) / k, (y + .5) / k) for x in range(k) for y in range(k) if x + y < k] + [(.02, .02), (.96, .02), (.02, .96)]:
            q = a + (b - a) * u + (c - a) * v
            for at, m, o, d in tree.find_nearest_range(q, near):
                if own[o] == own[i] or plane[o].dot(n) < .999 or ((at - q) - n * (at - q).dot(n)).length > 2e-6:
                    continue
                small = min(own[o], own[i], key=lambda x: (shells[x][2], x))
                move.setdefault((small, tuple(round(x, 2) for x in n), round(q.dot(n), 3)), (n, q))
    for (s, _, _), (n, q) in move.items():
        o, vs, _ = shells[s]
        for i in vs:
            v = o.data.vertices[i]
            if abs((v.co + o.location - q).dot(n)) < near * 1.5:
                v.co += n * by
    return len(move)


def triangles(ob):
    """Points, corner indices, corner normals and material names of a mesh, triangulated, in the kit's space."""
    m = ob.modifiers.new("t", "TRIANGULATE")
    m.keep_custom_normals = True
    dg = C.evaluated_depsgraph_get()
    me = D.meshes.new_from_object(ob.evaluated_get(dg), preserve_all_data_layers=True, depsgraph=dg)
    ob.modifiers.clear()
    n = len(me.polygons)
    co = np.empty(len(me.vertices) * 3, np.float32); me.vertices.foreach_get("co", co)
    ix = np.empty(n * 3, np.int32); me.loops.foreach_get("vertex_index", ix)
    no = np.empty(n * 9, np.float32); me.corner_normals.foreach_get("vector", no)
    mi = np.empty(n, np.int32); me.polygons.foreach_get("material_index", mi)
    names = [s.name if s else "" for s in me.materials]
    mats = np.array([names[i] if i < len(names) else "" for i in mi], dtype=object)
    D.meshes.remove(me)
    return co.reshape(-1, 3) + np.array(ob.location, np.float32), ix.reshape(-1, 3), no.reshape(-1, 3, 3), mats


def open_to(co, ix, dirs=32):
    """How much of the sky each triangle sees past its own piece, 0 to 1."""
    P = [Vector(p) for p in co]
    tree = BVHTree.FromPolygons(P, ix.tolist(), epsilon=0.)
    k = np.arange(dirs) + .5
    th, ph = np.arccos(1 - 2 * k / dirs), math.pi * (1 + 5 ** .5) * k
    way = [Vector(v) for v in np.stack([np.cos(ph) * np.sin(th), np.sin(ph) * np.sin(th), np.cos(th)], 1)]
    out = np.zeros(len(ix), np.float32)
    for i, t in enumerate(ix):
        a, b, c = (P[j] for j in t)
        n = (b - a).cross(c - a)
        if n.length > 1e-12:
            n.normalize()
            s = (a + b + c) / 3 + n * 2e-4
            up = [w for w in way if w.dot(n) > .1]
            out[i] = sum(tree.ray_cast(s, w)[0] is None for w in up) / max(1, len(up))
    return out


def islands(o):
    """Number of the picture island each triangle belongs to."""
    me = o.data
    uv = np.empty(len(me.loops) * 2, np.float32); me.uv_layers[0].uv.foreach_get("vector", uv)
    vi = np.empty(len(me.loops), np.int32); me.loops.foreach_get("vertex_index", vi)
    # corners at the same point (the mesh is split there or not) with the same place in the picture belong together
    co = np.empty(len(me.vertices) * 3, np.float32); me.vertices.foreach_get("co", co)
    key = np.concatenate([np.round(co.reshape(-1, 3)[vi], 5), np.round(uv.reshape(-1, 2), 5)], 1)
    _, k = np.unique(key, axis=0, return_inverse=True)
    k = k.reshape(-1, 3)
    up = list(range(k.max() + 1))

    def root(a):
        while up[a] != a:
            up[a] = up[up[a]]
            a = up[a]
        return a
    for a, b, c in k.tolist():
        a = root(a)
        up[root(b)] = a
        up[root(c)] = a
    return np.unique([root(a) for a in k[:, 0].tolist()], return_inverse=True)[1].reshape(-1)


def triangle_height(a, b, c):
    return (b - a).cross(c - a).length / max((b - a).length, (c - b).length, (a - c).length)


def seen(co, ix, dirs=90):
    """Which triangles can be seen at all from outside, past the rest of the same piece."""
    P = [Vector(p) for p in co]
    tree = BVHTree.FromPolygons(P, ix.tolist(), epsilon=0.)
    k = np.arange(dirs) + .5
    th, ph = np.arccos(1 - 2 * k / dirs), math.pi * (1 + 5 ** .5) * k
    way = [Vector(v) for v in np.stack([np.cos(ph) * np.sin(th), np.sin(ph) * np.sin(th), np.cos(th)], 1)]
    out = np.zeros(len(ix), bool)
    for i, t in enumerate(ix):
        a, b, c = (P[j] for j in t)
        n = (b - a).cross(c - a)
        if n.length < 1e-10:
            continue
        n.normalize()
        # a point every centimetre and a half: a long thin face may be open only in its middle
        k = max(3, min(24, math.ceil(max((b - a).length, (c - b).length, (a - c).length) / .015)))
        w0 = max(1, math.ceil(k * 2 * triangle_height(a, b, c) / max((b - a).length, (c - b).length, (a - c).length)))
        q3 = [(a, b, c), (b, c, a), (c, a, b)][max(range(3), key=lambda e: ((b - a).length, (c - b).length, (a - c).length)[e])]
        for u, v in [((i + .5) / k, (j + .5) / w0) for j in range(w0) for i in range(k)] + [(.01, .02), (.99, .02), (.5, .985)]:
            q = q3[0].lerp(q3[1], u).lerp(q3[2], v * .96 + .02)
            s = q + n * 2e-4
            if any(w.dot(n) > .03 and tree.ray_cast(s, w)[0] is None for w in way):
                out[i] = True
                break
    return out


def mesh_of(name, co, ix, no):
    used, back = np.unique(ix, return_inverse=True)
    me = D.meshes.new(name)
    me.from_pydata(co[used].tolist(), [], back.reshape(-1, 3).tolist())
    me.polygons.foreach_set("use_smooth", np.ones(len(ix), bool))
    me.normals_split_custom_set(no.reshape(-1, 3).tolist())
    me.update()
    ob = D.objects.new(name, me)
    C.scene.collection.objects.link(ob)
    return ob


def only(*obs):
    for o in C.scene.objects:
        o.select_set(False)
    for o in obs:
        o.hide_set(False)
        o.select_set(True)
    C.view_layer.objects.active = obs[-1]


def unwrap(low, dense, size):
    obs = list(low.values())
    for o in obs:
        o.data.uv_layers.new(name="uv")
        only(o)
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.uv.smart_project(angle_limit=math.radians(58), island_margin=0, area_weight=.4, correct_aspect=False, scale_to_bounds=False)
        bpy.ops.object.mode_set(mode="OBJECT")
    # one scale for all: UV area against real area
    for k, o in low.items():
        me = o.data
        uv = np.empty(len(me.loops) * 2, np.float32); me.uv_layers[0].uv.foreach_get("vector", uv)
        uv = uv.reshape(-1, 3, 2)
        a, b = uv[:, 1] - uv[:, 0], uv[:, 2] - uv[:, 0]
        ua = np.abs(a[:, 0] * b[:, 1] - a[:, 1] * b[:, 0]).sum() / 2
        ra = sum(p.area for p in me.polygons)
        f = math.sqrt(ra / max(ua, 1e-12)) * dense.get(k, 1.) * .1
        # what lies deep inside gets a coarser picture, so that the outside gets a finer one
        co = np.empty(len(me.vertices) * 3, np.float32); me.vertices.foreach_get("co", co)
        ix = np.empty(len(me.loops), np.int32); me.loops.foreach_get("vertex_index", ix)
        co, ix = co.reshape(-1, 3), ix.reshape(-1, 3)
        isle, ar = islands(o), np.linalg.norm(np.cross(co[ix[:, 1]] - co[ix[:, 0]], co[ix[:, 2]] - co[ix[:, 0]]), axis=1) + 1e-12
        sky = np.bincount(isle, open_to(co, ix) * ar) / np.bincount(isle, ar)
        t = np.clip(sky / .40, 0, 1)
        fine = (.42 + .58 * t * t * (3 - 2 * t))[isle]
        me.uv_layers[0].uv.foreach_set("vector", (uv * f * fine[:, None, None]).ravel())
        o["fine"] = float((fine * ar).sum() / ar.sum())
    only(*obs)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.select_all(action="SELECT")
    bpy.ops.uv.pack_islands(rotate=True, rotate_method="CARDINAL", scale=True, margin_method="FRACTION", margin=2. / size, shape_method="CONCAVE")
    bpy.ops.object.mode_set(mode="OBJECT")
    fill = 0
    for o in obs:
        uv = np.empty(len(o.data.loops) * 2, np.float32); o.data.uv_layers[0].uv.foreach_get("vector", uv)
        uv = uv.reshape(-1, 3, 2)
        a, b = uv[:, 1] - uv[:, 0], uv[:, 2] - uv[:, 0]
        fill += np.abs(a[:, 0] * b[:, 1] - a[:, 1] * b[:, 0]).sum() / 2
    area = sum(p.area * (o.get("fine", 1.) * dense.get(k, 1.)) ** 2 for k, o in low.items() for p in o.data.polygons)
    say(f"pictures filled {fill:.0%}, {math.sqrt(fill / area) * size / 100:.1f} dots a centimetre outside")


def rewire(kind, reach):
    """Every material gives out what one picture stores."""
    for m in D.materials:
        if not m.use_nodes or m.get("target"):
            continue
        nt = m.node_tree
        out = next((n for n in nt.nodes if n.type == "OUTPUT_MATERIAL"), None)
        b = next((n for n in nt.nodes if n.type == "BSDF_PRINCIPLED"), None)
        if not out or not b:
            continue
        if kind == "normal":
            nt.links.new(b.outputs[0], out.inputs[0])
            continue
        e = nt.nodes.get("give") or nt.nodes.new("ShaderNodeEmission")
        e.name = "give"

        def feed(src, dst):
            if src.is_linked:
                nt.links.new(src.links[0].from_socket, dst)
            else:
                v = src.default_value
                dst.default_value = v if isinstance(v, float) or not hasattr(dst.default_value, "__len__") else tuple(v)
        if kind == "colour":
            for li in list(e.inputs[0].links):
                nt.links.remove(li)
            feed(b.inputs["Base Color"], e.inputs[0])
        else:
            c = nt.nodes.get("orm") or nt.nodes.new("ShaderNodeCombineColor")
            c.name = "orm"
            ao = nt.nodes.get("shade") or nt.nodes.new("ShaderNodeAmbientOcclusion")
            ao.name, ao.samples = "shade", 12
            ao.inputs["Distance"].default_value = reach
            nt.links.new(ao.outputs["AO"], c.inputs[0])
            feed(b.inputs["Roughness"], c.inputs[1])
            feed(b.inputs["Metallic"], c.inputs[2])
            nt.links.new(c.outputs[0], e.inputs[0])
        nt.links.new(e.outputs[0], out.inputs[0])


def spread(img, hit, steps):
    """Runs the edge of each island outwards, so that no seam shows when the picture is seen from far."""
    img, hit = img.copy(), hit.copy()
    for _ in range(steps):
        if hit.all():
            break
        tot, w = np.zeros_like(img), np.zeros(hit.shape, np.float32)
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            h = np.roll(hit, (dy, dx), (0, 1))
            tot += np.roll(img, (dy, dx), (0, 1)) * h[..., None]
            w += h
        new = ~hit & (w > 0)
        img[new] = tot[new] / w[new, None]
        hit |= new
    return img


def report(low, bad, big):
    """Says where the light machine has a face that the detailed one does not."""
    for k, o in low.items():
        me = o.data
        uv = np.empty(len(me.loops) * 2, np.float32); me.uv_layers[0].uv.foreach_get("vector", uv)
        m = uv.reshape(-1, 3, 2).mean(1)
        i = np.clip((m * big).astype(int), 0, big - 1)
        off = bad[i[:, 1], i[:, 0]]
        ar = np.array([p.area for p in me.polygons]) * off
        if ar.sum() > .004:
            t = np.argsort(-ar)[:4]
            say(f"  no detail under {ar.sum():.3f} m2 of {k}:", "; ".join(f"{ar[j] * 1e4:.0f} cm2 at " + ",".join(f"{x:.2f}" for x in me.polygons[j].center) + " facing " + ",".join(f"{x:.1f}" for x in me.polygons[j].normal) for j in t))


def bake(low, high, size, over, samples, reach, cage, depth):
    sc = C.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.use_denoising = False
    sc.render.use_motion_blur = False
    sc.cycles.max_bounces = 0
    m = D.materials.new("target")
    m["target"] = 1
    m.use_nodes = True
    node = m.node_tree.nodes.new("ShaderNodeTexImage")
    m.node_tree.nodes.active = node
    for o in C.scene.objects:
        o.hide_render = True
    # every part goes to a place of its own on a wide grid (level, as the grime depends on height), so that one bake does them all
    # and no ray meets another part
    side, copies = math.ceil(math.sqrt(len(low))), []
    for i, (k, o) in enumerate(low.items()):
        by = Vector(((i % side - side / 2) * 4., (i // side - side / 2) * 4., 0))
        high[k].location += by
        high[k].hide_render = False
        q = o.copy()
        q.data = o.data.copy()
        q.data.transform(Matrix.Translation(q.location + by))
        q.location = (0, 0, 0)
        q.data.materials.clear()
        q.data.materials.append(m)
        C.scene.collection.objects.link(q)
        copies.append(q)
    C.view_layer.update()
    only(*[high[k] for k in low])                            # one object on each side: every ray is tried on every selected object
    bpy.ops.object.join()
    rich = C.view_layer.objects.active
    only(*copies)
    bpy.ops.object.join()
    whole = C.view_layer.objects.active
    whole.hide_render = False
    res, bad = {}, {}

    def shoot(kind, over, smp, out, far):
        """One bake: rays start `out` above the light surface and go `far` at most. Returns the picture and which dots found something."""
        big = size * over
        im = D.images.new(kind, big, big, alpha=True, float_buffer=True)
        im.colorspace_settings.name = "Non-Color"
        im.generated_color = (0, 0, 0, 0)
        node.image = im
        rewire(kind, reach)
        sc.cycles.samples = smp
        only(rich, whole)
        bpy.ops.object.bake(type="NORMAL" if kind == "normal" else "EMIT", use_selected_to_active=True, use_cage=True, cage_extrusion=out, max_ray_distance=far,
                            use_clear=False, margin=0, normal_space="TANGENT")
        a = np.empty(big * big * 4, np.float32)
        im.pixels.foreach_get(a)
        a = a.reshape(big, big, 4)
        hit = a[..., 3] > .5
        a = a[..., :3].copy()
        D.images.remove(im)
        if kind == "normal":
            hit &= np.abs(a - .5).sum(-1) > .01
            bad[out] = hit & (a[..., 2] < .52)               # the ray met the back of something: nothing of the detailed one is there
            if out == cage:
                report(low, bad[out] | ~hit, big)
        else:
            hit &= a.sum(-1) > 0
        return a, hit & ~bad[out]

    for kind, over, smp in (("normal", over, 1), ("colour", over, 1), ("orm", over, max(1, samples * 2 // over ** 2))):
        big = size * over
        a, hit = shoot(kind, over, smp, cage, depth)
        # where the detailed one has a face right here, that face counts, and not a neighbour that stands a few millimetres in front of it
        n, near = shoot(kind, over, smp, .0016, .0032)
        a[near] = n[near]
        hit |= near
        del n
        rgb = spread(a, hit, 3)
        ok = spread(hit[..., None].astype(np.float32), hit, 3)[..., 0] > 0
        w = ok.astype(np.float32)
        w = w.reshape(size, over, size, over).sum((1, 3))
        s = (rgb * ok[..., None]).reshape(size, over, size, over, 3).sum((1, 3)) / np.maximum(w, 1)[..., None]
        s = spread(s, w > 0, 24)
        if kind == "normal":
            v = s * 2 - 1
            v[(np.abs(s).sum(-1) < .01)] = (0, 0, 1)
            v /= np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-5)
            s = v * .5 + .5
        if kind == "colour":
            s = np.where(s <= .0031308, s * 12.92, 1.055 * np.maximum(s, 1e-6) ** (1 / 2.4) - .055)
        res[kind] = (np.clip(s, 0, 1)[::-1] * 255 + .5).astype(np.uint8)
        say("baked", kind)
    D.objects.remove(whole)
    return res


# ------------------------------------------------------------------------------------------------ the file
def game(v):
    """Kit space (Z up, front -Y, left +X) to the game's (Y up, front -Z, right +X)."""
    v = np.asarray(v, np.float32)
    return np.stack([-v[..., 0], v[..., 2], v[..., 1]], -1)


def write(path, joints, pieces, images, note):
    """joints: [(name, parent index, place)]; pieces: [(name, joint, points, normals, uvs, material)] by corner; all in game space."""
    blob, views, acc = bytearray(), [], []

    def view(data, target=None):
        while len(blob) % 4:
            blob.append(0)
        views.append(dict(buffer=0, byteOffset=len(blob), byteLength=len(data), **({"target": target} if target else {})))
        blob.extend(data)
        return len(views) - 1

    def add(a, comp, typ, target, **k):
        acc.append(dict(bufferView=view(a.tobytes(), target), componentType=comp, count=len(a), type=typ, **k))
        return len(acc) - 1
    nodes = []
    for n, p, at in joints:
        t = np.array(at) - (np.array(joints[p][2]) if p >= 0 else 0)
        nodes.append(dict(name=n, translation=[round(float(x), 6) for x in t]))
    for i, (n, p, at) in enumerate(joints):
        if p >= 0:
            nodes[p].setdefault("children", []).append(i)
    inv = np.stack([np.eye(4, dtype=np.float32) for _ in joints])
    for i, (n, p, at) in enumerate(joints):
        inv[i, 3, :3] = -np.array(at)
    skin = dict(joints=list(range(len(joints))), skeleton=0, inverseBindMatrices=add(inv, 5126, "MAT4", None), name="rig")
    names = {n: i for i, (n, _, _) in enumerate(joints)}
    mats, order = [], {}
    tex = {}
    for k, data, mime in images:
        tex[k] = len(tex)
    for name, d in note["materials"].items():
        order[name] = len(mats)
        mats.append(dict(name=name, **d))
    meshes, tris, top = [], 0, [0]
    for name, joint, p, n, uv, mat in pieces:
        jn = np.array([names[x] for x in joint], np.uint8) if not isinstance(joint, str) else np.full(len(p), names[joint], np.uint8)
        key = np.concatenate([np.round(p, 5), np.round(n, 3), np.round(uv, 5), jn[:, None]], 1)
        _, first, back = np.unique(key, axis=0, return_index=True, return_inverse=True)
        back = back.reshape(-1).astype(np.uint32)
        p, n, uv = p[first].astype(np.float32), n[first].astype(np.float32), uv[first].astype(np.float32)
        n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-8)
        j = np.zeros((len(p), 4), np.uint8); j[:, 0] = jn[first]
        w = np.zeros((len(p), 4), np.float32); w[:, 0] = 1
        prim = dict(attributes=dict(POSITION=add(p, 5126, "VEC3", 34962, min=p.min(0).tolist(), max=p.max(0).tolist()), NORMAL=add(n, 5126, "VEC3", 34962),
                                    TEXCOORD_0=add(uv, 5126, "VEC2", 34962), JOINTS_0=add(j, 5121, "VEC4", 34962), WEIGHTS_0=add(w, 5126, "VEC4", 34962)),
                    indices=add(back, 5125, "SCALAR", 34963), material=order[mat])
        meshes.append(dict(name=name, primitives=[prim]))
        nodes.append(dict(name=name, mesh=len(meshes) - 1, skin=0))
        top.append(len(nodes) - 1)
        tris += len(back) // 3
    ims = [dict(bufferView=view(data), mimeType=mime, name=k) for k, data, mime in images]
    g = dict(asset=dict(version="2.0", generator="WRACKLINE ready.py"), scene=0, scenes=[dict(nodes=top)], nodes=nodes, meshes=meshes, skins=[skin], materials=mats, accessors=acc,
             bufferViews=views, buffers=[dict(byteLength=len(blob))], extensionsUsed=["KHR_materials_emissive_strength"])
    if ims:
        g.update(images=ims, textures=[dict(source=i, sampler=0) for i in range(len(ims))], samplers=[dict(magFilter=9729, minFilter=9987, wrapS=10497, wrapT=10497)])
    js = json.dumps(g, separators=(",", ":")).encode()
    js += b" " * (-len(js) % 4)
    blob.extend(b"\0" * (-len(blob) % 4))
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 28 + len(js) + len(blob)) + struct.pack("<II", len(js), 0x4E4F534A) + js + struct.pack("<II", len(blob), 0x004E4942) + bytes(blob))
    return tris


MATERIALS = {
    "Ceramic": dict(pbrMetallicRoughness=dict(baseColorTexture=dict(index=0), metallicRoughnessTexture=dict(index=2)), normalTexture=dict(index=1), occlusionTexture=dict(index=2)),
    "Radiator": dict(emissiveFactor=[1, .26, .008], extensions=dict(KHR_materials_emissive_strength=dict(emissiveStrength=2)), pbrMetallicRoughness=dict(baseColorFactor=[1, .26, .008, 1], metallicFactor=.25, roughnessFactor=.41)),
    "Emitter": dict(emissiveFactor=[1, .045, .012], extensions=dict(KHR_materials_emissive_strength=dict(emissiveStrength=2)), pbrMetallicRoughness=dict(baseColorFactor=[1, .045, .012, 1], metallicFactor=.1, roughnessFactor=.35)),
    "Status": dict(emissiveFactor=[.74, .87, 1], extensions=dict(KHR_materials_emissive_strength=dict(emissiveStrength=1.35)), pbrMetallicRoughness=dict(baseColorFactor=[.74, .87, 1, 1], metallicFactor=.54, roughnessFactor=.39)),
}

MATERIALS["Charge"] = dict(MATERIALS["Ceramic"], emissiveFactor=[1, .045, .012], extensions=dict(KHR_materials_emissive_strength=dict(emissiveStrength=0)))


def lines(res):
    """Narrow grooves, slots and joints a little darker in the colour picture too. The occlusion picture only dims light from the sky,
    so in the sun a line a few dots wide all but vanished. Only what is narrower than a dozen dots: broad shade stays with the light."""
    from PIL import Image, ImageFilter
    if len(res["orm"]) < 512:
        return res
    k = 13 if len(res["orm"]) > 1024 else 7
    ao = Image.fromarray(res["orm"][..., 0].copy()).filter(ImageFilter.MedianFilter(3))
    full = np.array(ao.filter(ImageFilter.MaxFilter(k)).filter(ImageFilter.MinFilter(k)), np.float32)
    deep = np.clip((full - np.array(ao, np.float32) - 55) / 100, 0, 1)
    deep = np.array(Image.fromarray((deep * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(.5)), np.float32) / 255
    deep = np.clip(deep * 1.15, 0, 1)
    c = res["colour"] * (1 - .62 * deep)[..., None]
    return dict(res, colour=np.clip(c, 0, 255).astype(np.uint8))


def encoded(res, q=94):
    import io
    from PIL import Image
    out = []
    for k in ("colour", "normal", "orm"):
        b = io.BytesIO()
        if k == "normal":
            Image.fromarray(res[k]).save(b, "PNG", compress_level=6)
            out.append((k, b.getvalue(), "image/png"))
        else:
            Image.fromarray(res[k]).save(b, "JPEG", quality=q, subsampling=0)
            out.append((k, b.getvalue(), "image/jpeg"))
    return out


def main():
    name = sys.argv[1]
    opt = lambda k, d: type(d)(sys.argv[sys.argv.index(k) + 1]) if k in sys.argv else d  # noqa: E731
    size, quick = opt("--size", 2048), "--quick" in sys.argv
    if quick:
        size = 1024
    g = importlib.import_module("g_" + name)
    os.makedirs(OUT, exist_ok=True)
    high, lo, piv = build(name, g)
    say("built")
    shared = {b: (a, m) for a, b, m in getattr(g, "SHARE", [])}
    # what each part turns into
    pieces, atlas, plain = [], {}, []
    gone = 0
    for part, o in lo.items():
        if part in shared or o.type != "MESH" or not g.MESHES.get(part, ("", ""))[0]:
            if part not in shared and o.type == "MESH" and part not in g.MESHES:
                raise SystemExit(f"part {part} has no mesh name in g_{name}.py")
            continue
        co, ix, no, mats = triangles(o)
        ok = seen(co, ix)
        gone += int((~ok).sum())
        glow = np.array([m.startswith(GLOWS) for m in mats])
        lamp = np.array([m.startswith(LAMPS) for m in mats])
        for sel, table, mat in ((glow, getattr(g, "GLOW", {}), "Radiator"), (lamp, getattr(g, "LAMP", {}), "Status")):
            if sel.any() and part in table:
                s = sel & ok
                plain.append((part, table[part], mat, co, ix[s], no[s]))
                ok = ok & ~sel
        body = ok
        if body.any():
            atlas[part] = mesh_of("A_" + part, co, ix[body], no[body])
    say("hidden triangles left out:", gone)
    for o in list(lo.values()):
        D.objects.remove(o)
    if "--reuse" in sys.argv:                                # the unwrap of last time, from its file: packing does not always come out the same
        kept = np.load(f"{OUT}/{name}_uv.npz")
        for k, o in atlas.items():
            assert k in kept and len(kept[k]) == len(o.data.loops) * 2, f"{k} has changed since the pictures were made: bake again"
            (o.data.uv_layers or [o.data.uv_layers.new()])[0].uv.foreach_set("vector", kept[k])
    else:
        unwrap(atlas, getattr(g, "DENSE", {}), size)
        kept = {k: np.empty(len(o.data.loops) * 2, np.float32) for k, o in atlas.items()}
        for k, o in atlas.items():
            o.data.uv_layers[0].uv.foreach_get("vector", kept[k])
        if "--nobake" not in sys.argv:
            np.savez(f"{OUT}/{name}_uv.npz", **kept)
    if "--reuse" in sys.argv:
        from PIL import Image
        res = {k: np.array(Image.open(f"{OUT}/{name}_{k}.png")) for k in ("colour", "normal", "orm")}
    elif "--nobake" in sys.argv:
        res = {k: np.full((64, 64, 3), c, np.uint8) for k, c in (("colour", (150, 150, 145)), ("normal", (128, 128, 255)), ("orm", (255, 120, 0)))}
    else:
        res = bake(atlas, high, size, 1 if quick else 2, 1 if quick else 2, getattr(g, "SHADE", .22), getattr(g, "CAGE", .010), getattr(g, "DEPTH", .045))
        from PIL import Image
        for k, a in res.items():
            Image.fromarray(a).save(f"{OUT}/{name}_{k}.png", compress_level=1)
    res = lines(res)

    def out(meshname, joint, co, ix, no, uv, mat, m=None):
        p, n = co[ix], no
        if m is not None:
            a = np.array(m, np.float32)
            p, n = p @ a[:3, :3].T + a[:3, 3], n @ np.linalg.inv(a[:3, :3])
            if np.linalg.det(a[:3, :3]) < 0:
                p, n, uv = p[:, ::-1], n[:, ::-1], uv[:, ::-1]
        uv = np.stack([uv[..., 0], 1 - uv[..., 1]], -1)
        pieces.append((meshname, joint, game(p).reshape(-1, 3), game(n).reshape(-1, 3), uv.reshape(-1, 2), mat))
    targets = {}
    for b, (a, m) in shared.items():
        targets.setdefault(a, []).append((b, m))
    for part, o in atlas.items():
        co, ix, no, _ = triangles(o)
        uv = np.empty(len(ix) * 6, np.float32); o.data.uv_layers[0].uv.foreach_get("vector", uv)
        uv = uv.reshape(-1, 3, 2)
        for q, m in [(part, None)] + targets.get(part, []):
            out(*g.MESHES[q], co, ix, no, uv, "Charge" if g.MESHES[q][0] in getattr(g, "CHARGE", ()) else "Ceramic", m)
    for part, (mn, jn), mat, co, ix, no in plain:
        red = mat == "Radiator" and mn in getattr(g, "RED", ())
        table = g.GLOW if mat == "Radiator" else g.LAMP
        for q, m in [(part, None)] + targets.get(part, []):
            out(*table[q], co, ix, no, np.zeros((len(ix), 3, 2), np.float32), "Emitter" if red else mat, m)
    at = {}
    joints = []
    for n, p, place in g.JOINTS:
        v = piv[place] if isinstance(place, str) else Vector(place)
        at[n] = len(joints)
        joints.append((n, at[p] if p else -1, game(np.array(v)).tolist()))
    # one mesh for each name and material
    merged = {}
    for mn, jn, p, n, uv, mat in pieces:
        many = mn in getattr(g, "MULTI", ())                  # one piece on several joints, such as a belt
        k = (mn, "" if many else jn, mat)
        v = (np.array([jn] * len(p), dtype=object) if many else np.zeros(0), p, n, uv)
        merged[k] = tuple(np.concatenate([x, y]) for x, y in zip(merged[k], v)) if k in merged else v
    pieces = [(mn, jn or v[0], *v[1:], mat) for (mn, jn, mat), v in sorted(merged.items(), key=lambda x: x[0])]
    tris = write(f"{OUT}/{name}.glb", joints, pieces, encoded(res), dict(materials={a: b for a, b in MATERIALS.items() if any(p[5] == a for p in pieces)}))
    lo_, hi_ = np.min([p[2].min(0) for p in pieces], 0), np.max([p[2].max(0) for p in pieces], 0)
    r = lambda v: [round(float(x), 4) for x in v]  # noqa: E731
    info = dict(space="metres, +Y up, front -Z, +X is the right side", size=r(hi_ - lo_), box_min=r(lo_), box_max=r(hi_), triangles=tris,
                joints=[dict(name=n, parent=joints[p][0] if p >= 0 else None, at=r(a)) for n, p, a in joints],
                meshes=[dict(name=mn, joint=jn if isinstance(jn, str) else sorted(set(jn)), material=mat, triangles=len(p) // 3, box_min=r(p.min(0)), box_max=r(p.max(0))) for mn, jn, p, n, uv, mat in pieces],
                hits=hits(g, dict((n, a) for n, _, a in joints)), **getattr(g, "NOTES", {}))
    if getattr(g, "SCARS", None):
        import scar
        torn = [t for a in g.SCARS for t in scar.tear(*a)]
        torn = [(mn, jn, game(p).reshape(-1, 3), game(n).reshape(-1, 3), uv.reshape(-1, 2), mat) for mn, jn, p, n, uv, mat in torn]
        used = {t[5] for t in torn}
        k = write(f"{OUT}/{name}_damage.glb", joints, torn, [], dict(materials={a: b for a, b in scar.MATERIALS.items() if a in used}))
        info["damage"] = dict(file=name + "_damage.glb", triangles=k, meshes=sorted({t[0] for t in torn}))
        say("torn mounts:", k, "triangles")
    with open(f"{OUT}/{name}.json", "w") as f:
        f.write(json.dumps(info, indent=1))
    say(name, "done:", tris, "triangles,", len(pieces), "pieces,", len(joints), "joints,", os.path.getsize(f"{OUT}/{name}.glb") // 1024, "KB")


def hits(g, at):
    """Hit shapes: `at` from the joint, `size` full, in the game's axes."""
    out = []
    for h in getattr(g, "HITS", []):
        part, joint, shape, middle, size = h[:5]
        p = game(np.array(middle)) - np.array(at[joint])
        d = dict(part=part, joint=joint, shape=shape, at=[round(float(x), 4) for x in p], size=[round(float(x), 4) for x in (size[0], size[2], size[1])])
        if len(h) > 5:                                       # degrees about the game's X, Y, Z
            d["turn"] = h[5]
        out.append(d)
    return out


if __name__ == "__main__":
    main()
