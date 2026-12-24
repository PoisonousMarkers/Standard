"""The light version of a drawn gun, for the game.

The guns are scripts (guns_c.py, parts_*.py), so the same script can be run twice: once as it is, which gives the
dense gun the pictures are painted from, and once inside light(), where the building blocks are cheaper: round
things get the sides their size needs, only wide bevels stay, and small cuts, words and tiny pieces are left to the
pictures. Every solid carries the number of its making (ob["made"]), which is the same in both runs, so export_guns.py
can paint each light solid from its own dense one and nothing of its neighbours gets in between.
"""
import contextlib
import math
import sys

import bpy  # first: the next ones come with it
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from mathutils.geometry import delaunay_2d_cdt

import kit
import real as R
import style_c

ROUND = .00008      # metres a side of a round thing may lie inside the true circle
PROFILE = .0002    # the same for the outline of a turned piece
BEVEL = .0018       # narrower bevels are left to the picture
SCREW = .0030       # smaller screws are left to the picture
STANDS = .0013      # pieces that stand out less than this are left to the picture
SMALL = .016        # if they are no longer than this
CUT = .7            # how much of the limits in cut() a groove must reach to be left standing


def fine(gun):
    """How much is left to the picture. A small gun can afford its narrow bevels and its grooves."""
    global BEVEL, SCREW, CUT
    BEVEL, SCREW, CUT = (.0009, .0018, .36) if gun == "small" else (.0018, .0030, .7)


def modules():
    """Everything that may hold one of the building blocks under its own name."""
    return [m for n, m in list(sys.modules.items()) if m and n in ("kit", "real", "style_c", "guns_c", "parts_kit", "parts_halyard", "parts_halyard_b", "parts_scupper", "parts_scupper_b", "parts_bodkin", "parts_more", "parts_more_b")]


def swap(old, new):
    for m in modules():
        for k, v in list(vars(m).items()):
            if v is old:
                setattr(m, k, new)


@contextlib.contextmanager
def swapped(pairs):
    for a, b in pairs:
        swap(a, b)
    try:
        yield
    finally:
        for a, b in pairs:
            swap(b, a)


def numbered():
    """A kit._finish that numbers what it makes."""
    made, n = kit._finish, [0]

    def finish(*a, **k):
        ob = made(*a, **k)
        ob["made"] = n[0]
        n[0] += 1
        return ob
    return made, finish


def sides(r, most):
    if r <= ROUND * 2:
        return min(most, 6)
    n = math.ceil(math.pi / math.acos(1 - ROUND / r))
    n = max(8, n + n % 2)
    return min(most, n)


def thin(p, tol):
    """Outline without the points that lie within tol of it (Douglas and Peucker)."""
    if len(p) < 3:
        return p
    a, b = np.array(p[0]), np.array(p[-1])
    d, q = b - a, np.array(p) - a
    long = np.linalg.norm(d)
    off = np.abs(q[:, 0] * d[1] - q[:, 1] * d[0]) / long if long > 1e-9 else np.linalg.norm(q, axis=1)
    k = int(off.argmax())
    return [p[0], p[-1]] if off[k] <= tol else thin(p[:k + 1], tol)[:-1] + thin(p[k:], tol)


def folded(me):
    """The flat faces whose outline crosses itself: their triangles are larger than they are."""
    me.calc_loop_triangles()
    area = [0.0] * len(me.polygons)
    for t in me.loop_triangles:
        area[t.polygon_index] += t.area
    return [f.index for f in me.polygons if len(f.vertices) > 4 and area[f.index] > f.area * 1.001 + 1e-10]


def mend(ob, drawn=False):
    """The solver sometimes splits a flat face with a hole in it along a line through the hole. Such a face and the ones in the
    same plane beside it are filled again with triangles from their common outline. `drawn`: the outline was drawn crossed;
    then the part it goes round the other way keeps facing the other way, or a later cut goes wrong."""
    me = ob.data
    bad = folded(me)
    if not bad:
        return ob
    corner = [tuple(n.vector) for n in me.corner_normals]
    at = [v.co.copy() for v in me.vertices]
    faces = {f.index: ([*f.vertices], [corner[i] for i in f.loop_indices], f.material_index) for f in me.polygons}
    facing = {f.index: (f.normal.copy(), f.area) for f in me.polygons}

    def lines(i):
        ids = faces[i][0]
        return [tuple(sorted(k)) for k in zip(ids, ids[1:] + ids[:1])]
    for start in bad:
        if start not in faces:
            continue
        beside = {}
        for i in faces:
            for k in lines(i):
                beside.setdefault(k, []).append(i)
        n, o = facing[start][0], at[faces[start][0][0]]
        group, todo = {start}, [start]
        while todo:
            for k in lines(todo.pop()):
                for g in beside[k]:
                    if g not in group and abs(facing[g][0].dot(n)) > .9999 and all(abs((at[i] - o).dot(n)) < 2e-6 for i in faces[g][0]):
                        group.add(g)
                        todo.append(g)
        n = facing[max(group, key=lambda g: facing[g][1])][0]          # a crossed outline can even face the wrong way
        around = [k for g in group for k in zip(faces[g][0], faces[g][0][1:] + faces[g][0][:1])]
        rim = [k for k in around if k[::-1] not in around]
        ids = sorted({i for k in rim for i in k})
        u = n.orthogonal().normalized()
        w = n.cross(u)
        flat = {i: Vector(((at[i] - o).dot(u), (at[i] - o).dot(w))) for i in ids}
        points, edges, fill, came, whose, _ = delaunay_2d_cdt([flat[i] * 1000 for i in ids], [(ids.index(i), ids.index(j)) for i, j in rim], [], 0, 1e-4)
        here = []
        for p, same in zip(points, came):          # a corner of the outline, or a new point where two of its lines cross
            if not same:
                p = p / 1000
                flat[len(at)] = p
                at.append(o + u * p.x + w * p.y)
            here.append(ids[same[0]] if same else len(at) - 1)
        look = {i: c for g in group if facing[g][0].dot(n) > 0 for i, c in zip(*faces[g][:2])}
        material = faces[start][2]
        for r, (i, j) in enumerate(rim):          # the face across a line gets the points that are new on the line
            on = {here[v] for e, r_ in zip(edges, whose) if r in r_ for v in e} - {i, j}
            for g in beside[min(i, j), max(i, j)]:
                if g in group or not on:
                    continue
                ring, normals, m = faces[g]
                k = next(k for k in range(len(ring)) if {ring[k], ring[(k + 1) % len(ring)]} == {i, j})
                more = sorted(on, key=lambda v: (at[v] - at[ring[k]]).length)
                faces[g] = ring[:k + 1] + more + ring[k + 1:], normals[:k + 1] + [normals[k]] * len(more) + normals[k + 1:], m
        for g in group:
            del faces[g]
        for t in fill:
            t = [here[i] for i in t]
            x, y = sum((flat[i] for i in t), Vector((0, 0))) / 3
            turns = sum((1 if b.y > a.y else -1) for a, b in ((flat[i], flat[j]) for i, j in rim)
                        if (a.y > y) != (b.y > y) and x < a.x + (y - a.y) / (b.y - a.y) * (b.x - a.x))
            if turns:
                key = max(facing) + 1
                way = -1 if drawn and turns < 0 else 1
                faces[key], facing[key] = (t[::way], [look.get(i, tuple(n * way)) for i in t[::way]], material), (n * way, 0)
    faces = list(faces.values())
    out = bpy.data.meshes.new(me.name)
    out.from_pydata(at, [], [f[0] for f in faces])
    for m in me.materials:
        out.materials.append(m)
    out.polygons.foreach_set("material_index", [f[2] for f in faces])
    out.polygons.foreach_set("use_smooth", [True] * len(faces))
    out.normals_split_custom_set([c for f in faces for c in f[1]])
    ob.data = out
    return ob


def straighten(ob):
    """Cuts and bevels sometimes leave a large flat face with normals that lean or even point inwards: smears and black fans on it.
    Then every corner gets the normal of the one large plane at that point, or the mean of the faces round it where there is none."""
    me = ob.data
    n = len(me.polygons)
    facing, area = np.empty(n * 3), np.empty(n)
    me.polygons.foreach_get("normal", facing)
    me.polygons.foreach_get("area", area)
    facing = facing.reshape(n, 3)
    now = np.array([c.vector for c in me.corner_normals])
    round_, corners = {}, []
    for f in me.polygons:
        for k in f.loop_indices:
            q = tuple(round(c * 1e6) for c in me.vertices[me.loops[k].vertex_index].co)
            round_.setdefault(q, []).append(f.index)
            corners.append((k, f.index, q))

    def normal(f, q):
        """The normal at q seen from face f, and whether f is part of a large plane, which then keeps its own."""
        near = np.array([g for g in round_[q] if facing[g] @ facing[f] > .64])
        planes = []
        for g in near[np.argsort(-area[near])]:
            for p in planes:
                if p[0] @ facing[g] > .9998:
                    p[1] += area[g]
                    break
            else:
                planes.append([facing[g], area[g]])

        def flat(p):                                        # large, and not one facet of something round
            return p[1] > 1e-5 and not any(o is not p and o[0] @ p[0] > .94 and o[1] > .15 * p[1] for o in planes)
        own = next(p for p in planes if p[0] @ facing[f] > .9998)
        if flat(own):
            return own[0], True
        top = max(planes, key=lambda p: p[1])
        if top[1] > 4 * own[1] and flat(top):               # a bevel rolls over into the plane beside it
            return top[0], False
        mean = sum((p[0] * p[1] for p in planes if p[0] @ facing[f] > .766), np.zeros(3))
        long = np.linalg.norm(mean)
        return (mean / long if long > 1e-14 else facing[f]), False
    new, wrong = now.copy(), False
    for k, f, q in corners:
        new[k], flat = normal(f, q)
        wrong |= bool(flat and now[k] @ new[k] < .985)
    if wrong:
        me.polygons.foreach_set("use_smooth", [True] * n)
        me.normals_split_custom_set(new.tolist())
    return ob


def triangles(ob, least=4, drawn=False):
    """Faces of `least` corners and more become triangles."""
    mend(ob, drawn)
    t = ob.modifiers.new("t", "TRIANGULATE")
    t.min_vertices, t.ngon_method, t.keep_custom_normals = least, "CLIP", True
    return R._apply(ob)


def mostly_back(bm):
    """Whether a solid shows the backs of its faces to someone who looks at it from outside."""
    tree = BVHTree.FromBMesh(bm)
    rng = np.random.default_rng(1)
    ways = rng.normal(size=(300, 3))
    front = back = 0
    for i, v in enumerate(ways / np.linalg.norm(ways, axis=1)[:, None]):
        v = Vector(v)
        at, n, _, _ = tree.ray_cast(bm.faces[i * 7 % len(bm.faces)].calc_center_median() + v * 2, -v)
        if at is not None:
            front, back = front + (n.dot(v) > 0), back + (n.dot(v) < 0)
    return back > 3 * front


def outward(ob):
    """Turns closed pieces the right way out that were drawn inside out."""
    import bmesh
    me = ob.data
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.faces.ensure_lookup_table()
    wrong, seen = [], set()
    if bm.calc_volume(signed=True) < 0 and mostly_back(bm):
        wrong = seen = {f.index for f in bm.faces}
    for start in bm.faces:
        if start.index in seen:
            continue
        piece, todo = [], [start]
        seen.add(start.index)
        while todo:
            f = todo.pop()
            piece.append(f)
            for e in f.edges:
                for g in e.link_faces:
                    if g.index not in seen:
                        seen.add(g.index)
                        todo.append(g)
        middle = piece[0].verts[0].co
        volume = sum((f.verts[0].co - middle).dot((f.verts[i].co - middle).cross(f.verts[i + 1].co - middle)) for f in piece for i in range(1, len(f.verts) - 1))
        edges = {e for f in piece for e in f.edges}
        if volume < 0 and sum(not e.is_manifold for e in edges) < .1 * len(edges):
            wrong += [f.index for f in piece]
    bm.free()
    if not wrong:
        return
    normals = [tuple(n.vector) for n in me.corner_normals]
    for i in wrong:
        f = me.polygons[i]
        was = {me.loops[k].vertex_index: normals[k] for k in f.loop_indices}
        f.flip()
        for k in f.loop_indices:
            normals[k] = tuple(-c for c in was[me.loops[k].vertex_index])
    me.normals_split_custom_set(normals)


def size(ob):
    """Its three measures, smallest first, however it is turned."""
    c = np.array([v.co for v in ob.data.vertices])
    if len(c) < 2:
        return np.zeros(3)
    c = c - c.mean(0)
    edges = np.array([c[e.vertices[0]] - c[e.vertices[1]] for e in ob.data.edges])
    a = edges[np.argmax((edges ** 2).sum(1))]
    a = a / np.linalg.norm(a)                       # along its longest edge
    b = edges - np.outer(edges @ a, a)
    b = b[np.argmax((b ** 2).sum(1))]
    b = b / max(np.linalg.norm(b), 1e-9)
    turned = np.ptp(c @ np.stack([a, b, np.cross(a, b)], 1), axis=0)
    return np.sort(min(turned, np.ptp(c, axis=0), key=np.prod))


def light():
    """Context in which the drawing scripts build the light gun."""
    made, finish_ = numbered()
    lathe0, rod0, torus0, loft0, ball0, text0 = kit.lathe, kit.rod, kit.torus, kit.loft, kit.ball, kit.text
    bevel0, cut0, screw0, disc0, cable0 = R.finish, R.cut, R.screw, R.disc, kit.cable
    import guns_c as G
    import parts_kit as P
    capsules = [(m, m.capsule) for m in (G, P)]

    def lathe(profile, loc, axis, material, seg=32, bevel=0.0, angle=35):
        p = thin([tuple(q) for q in profile], PROFILE if len(profile) < 24 else 2 * PROFILE)
        if len(p) < 3 and tuple(profile[0]) == tuple(profile[-1]):
            p = profile
        return lathe0(p, loc, axis, material, sides(max(r for r, _ in p), seg), 0, 40)

    def rod(p1, p2, r, material, r2=None, seg=20, bevel=0.0):
        return rod0(p1, p2, r, material, r2, sides(max(r, r2 or 0), seg), 0)

    def torus(loc, axis, big, r, material, seg=40, rseg=10, squash=1.0):
        return torus0(loc, axis, big, r, material, min(seg, max(14, sides(big, seg))), 6, squash)

    def loft(sections, material, seg=20, axis_up=(0, 1, 0), power=2.0):
        return loft0(sections, material, min(seg, 8), axis_up, power)

    def cable(pts, r, material="rubber", res=6):
        return cable0(pts, r, material, min(res, 3))

    def ball(loc, r, material, scale=(1, 1, 1), rot=(0, 0, 0), seg=20):
        return ball0(loc, r, material, scale, rot, min(seg, 12))

    def text(*a, **k):
        ob = text0(*a, **k)
        ob["paint"] = True
        return ob

    def finish(ob, bevel=.003, seg=2, angle=32):
        """real.finish() with one step to a bevel."""
        if bevel >= BEVEL:
            m = ob.modifiers.new("b", "BEVEL")
            m.width, m.segments, m.limit_method, m.angle_limit, m.harden_normals, m.use_clamp_overlap = bevel, 1, "ANGLE", math.radians(angle), True, True
            R._apply(ob)
        return triangles(ob, 5, "cut" not in ob)

    def screw(loc, normal, r=.006, material="gunmetal"):
        """A plain round head; the hexagon in it is painted."""
        n = Vector(normal).normalized()
        q = Vector(loc)
        ob = lathe0([(r, -.1 * r), (r, .62 * r), (.9 * r, .75 * r), (0, .75 * r)], q, n, material, 10 if r < .0042 else 14, 0, 40)
        inside = rod0(q + n * r * .4, q + n * r * .7, r * .5, "polymer", None, 6)
        inside["paint"] = True
        if r < SCREW:
            ob["paint"] = True

    def cut(ob, *cutters, bevel=.003, op="DIFFERENCE"):
        """Without the grooves and dents that are too small to be missed in the outline."""
        big, small = [], []
        for c in cutters:
            a, b, _ = size(c)
            (small if a < .0036 * CUT and b < .02 * CUT or b < .0050 * CUT else big).append(c)
        for c in small:
            for p in kit.S.parts.values():
                if c in p["objs"]:
                    p["objs"].remove(c)
            bpy.data.objects.remove(c)
        if big:
            ob["cut"] = True
            return cut0(ob, *big, bevel=bevel if bevel >= BEVEL else 0, op=op)
        return finish(ob, bevel) if bevel else ob

    def coarse(cap):
        def capsule(p, q, u, w, up, down, m="graphite"):
            ob = cap(p, q, u, w, up, down, m)
            return rounder(ob, 11, 5 if max(size(ob)[1], 0) < .009 else 7)
        return capsule

    pairs = [(made, finish_), (lathe0, lathe), (rod0, rod), (torus0, torus), (loft0, loft), (ball0, ball), (text0, text), (bevel0, finish), (cut0, cut), (screw0, screw), (cable0, cable)]
    pairs += [(c, coarse(c)) for c in dict.fromkeys(c for _, c in capsules)]
    return swapped(pairs)


def rounder(ob, n, most):
    """Leaves only so many points of the n in each round end of a slot cutter: two rings of 2 n points."""
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bm.verts.ensure_lookup_table()
    if len(bm.verts) != 4 * n:
        bm.free()
        return ob
    keep = {round(i * (n - 1) / (most - 1)) for i in range(most)}
    ring = lambda k: [bm.verts[k * 2 * n + e * n + i] for e in (0, 1) for i in range(n) if i in keep]  # noqa: E731
    lo, hi = [v.co.copy() for v in ring(0)], [v.co.copy() for v in ring(1)]
    bm.free()
    bm = bmesh.new()
    a, b = [bm.verts.new(p) for p in lo], [bm.verts.new(p) for p in hi]
    bm.faces.new(a)
    bm.faces.new(b)
    for i in range(len(a)):
        j = (i + 1) % len(a)
        bm.faces.new((a[i], a[j], b[j], b[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(ob.data)
    bm.free()
    return ob


def dense():
    made, finish_ = numbered()
    text0 = kit.text

    def text(*a, **k):
        """Some digits come out of the font inside out."""
        import bmesh
        ob = text0(*a, **k)
        bm = bmesh.new()
        bm.from_mesh(ob.data)
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-6)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bm.to_mesh(ob.data)
        bm.free()
        ob["words"] = True
        return ob
    return swapped([(made, finish_), (text0, text)])


# ------------------------------------------------------------------------------------------------ what goes into the picture
def tree_of(ob):
    return BVHTree.FromPolygons([v.co for v in ob.data.vertices], [f.vertices[:] for f in ob.data.polygons])


def leave_to_paint(parts):
    """Marks tiny pieces that lie almost flat on another one, removes everything marked, and says on which solid of the
    same part each of them sits: {number of the host: [numbers]}, and how far they stand out of it."""
    hosts, stands = {}, {}
    for p in parts.values():
        objs = p["objs"]
        trees = {o: tree_of(o) for o in objs}
        big = [o for o in objs if not o.get("paint")]
        for o in list(objs):
            if o.data.materials[0].name.startswith("led_"):
                continue
            painted = o.get("paint")
            small = size(o)[2] < SMALL
            if not painted and not small:
                continue
            pts = [v.co for v in o.data.vertices]
            best = None
            for h in big:
                if h is o or (not painted and size(h)[2] < size(o)[2] * 1.6):
                    continue
                out, near = 0.0, 1.0
                for q in pts:
                    at, n, _, d = trees[h].find_nearest(q, .02)
                    if at is None:
                        near, out = 1.0, 1.0
                        break
                    near = min(near, d)
                    if (q - at).dot(n) > 0:
                        out = max(out, d)
                if near < .0012 and (best is None or out < best[0]):
                    best = (out, h)
            if best is None or (not painted and best[0] > STANDS):
                if painted:
                    print("  nothing to paint", o["made"], o.data.materials[0].name, "on", flush=True)
                    del o["paint"]
                continue
            o["paint"] = True
            hosts.setdefault(best[1], []).append(o)
            stands[best[1]] = max(stands.get(best[1], 0), best[0])
    # A host that is itself left to the picture hands its guests on.
    def last(h):
        for g, guests in hosts.items():
            if h in guests:
                return last(g)
        return h
    out, high = {}, {}
    for h, guests in hosts.items():
        to = last(h)
        out.setdefault(to["made"], []).extend(g["made"] for g in guests)
        high[to["made"]] = max(high.get(to["made"], 0), stands[h] + (stands.get(to, 0) if to is not h else 0))
    for p in parts.values():
        for o in [o for o in p["objs"] if o.get("paint")]:
            p["objs"].remove(o)
            bpy.data.objects.remove(o)
    return out, high
