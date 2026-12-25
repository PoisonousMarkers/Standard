"""Helpers for the per-robot files: hit boxes measured on the light mesh, and a part broken in two along a jagged line."""
import math

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

V = Vector


def game(v):
    return V((-v[0], v[2], v[1]))


def turned(rot):
    """A pose() of the build scripts (degrees about the kit's x, y, z) as turns about the joint's own axes in the game, one after the other as in --turn."""
    return [[a, round(d, 1)] for a, d in (("y", rot[2]), ("z", rot[1]), ("x", -rot[0])) if abs(d) > .05]


def obox(piece, joint, at, side, along, size):
    """Hit box on any axes, given in the kit's space. size: (sideways, along, out)."""
    side, along = V(side).normalized(), V(along).normalized()
    side = (side - along * side.dot(along)).normalized()
    out = side.cross(along)
    x, y, z = game(side), game(out), game(along)
    if x.cross(y).dot(z) < 0:
        x = -x
    turn = [math.degrees(math.asin(max(-1, min(1, -z.y)))), math.degrees(math.atan2(z.x, z.z)), math.degrees(math.atan2(x.y, y.y))]
    return (piece, joint, "box", tuple(at), tuple(size), [round(a, 1) for a in turn])


def points(ob, n=6000):
    """Points spread evenly over the surface, in the kit's space."""
    me = ob.data
    me.calc_loop_triangles()
    co = np.empty(len(me.vertices) * 3, np.float32); me.vertices.foreach_get("co", co)
    ix = np.empty(len(me.loop_triangles) * 3, np.int32); me.loop_triangles.foreach_get("vertices", ix)
    t = co.reshape(-1, 3)[ix.reshape(-1, 3)]
    ar = np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1)
    r = np.random.default_rng(3)
    k, u, v = r.choice(len(t), n, p=ar / ar.sum()), r.random(n), r.random(n)
    f = u + v > 1
    u[f], v[f] = 1 - u[f], 1 - v[f]
    return t[k, 0] + (t[k, 1] - t[k, 0]) * u[:, None] + (t[k, 2] - t[k, 0]) * v[:, None] + np.array(ob.location, np.float32)


def around(piece, joint, ob, side, along, keep=None, trim=1.5):
    """Hit box round the points of a part for which keep(points) holds, without the outermost `trim` percent on every side."""
    p = points(ob) if hasattr(ob, "data") else ob
    if keep is not None:
        p = p[keep(p)]
    along, side = V(along).normalized(), V(side)
    side = (side - along * side.dot(along)).normalized()
    m = np.array([side, along, side.cross(along)])
    q = p @ m.T
    lo, hi = np.percentile(q, trim, 0), np.percentile(q, 100 - trim, 0)
    return obox(piece, joint, V(((lo + hi) / 2) @ m), side, along, [float(a) for a in hi - lo])


def _normals(me, tree, tris, nor, cap):
    """Puts the normals of the whole part back on its two halves; the broken faces are flat."""
    new = []
    for f in me.polygons:
        n = f.normal
        for v in f.vertices:
            if cap[f.index]:
                new.append(n)
                continue
            p = me.vertices[v].co.lerp(f.center, .02)
            hit = min(tree.find_nearest_range(p, 4e-4) or [tree.find_nearest(p)], key=lambda h: (1 - h[1].dot(n)) * .01 + h[3])
            (a, b, c), w = tris[hit[2]], nor[hit[2]]
            q = me.vertices[v].co
            ab, ac, ap = b - a, c - a, q - a
            d00, d01, d11, d20, d21 = ab.dot(ab), ab.dot(ac), ac.dot(ac), ap.dot(ab), ap.dot(ac)
            k = d00 * d11 - d01 * d01
            s, t = ((d11 * d20 - d01 * d21) / k, (d00 * d21 - d01 * d20) / k) if abs(k) > 1e-16 else (.33, .33)
            new.append((w[0] * (1 - s - t) + w[1] * s + w[2] * t).normalized())
    me.normals_split_custom_set(new)


def broken(ob, at, d, across=None, teeth=()):
    """Breaks a part in two at `at` (kit's space): what lies past it in direction d is returned as a new object, ob keeps the rest. Both are closed.
    teeth: [(place along `across`, how far past the break)], the corners of a jagged line."""
    at, d = V(at) - ob.location, V(d).normalized()
    if teeth:
        x = V(across)
        x = (x - d * x.dot(d)).normalized()
        y = d.cross(x)
        slabs = []
        for i, ((u0, h0), (u1, h1)) in enumerate(zip(teeth, teeth[1:])):
            sides = ([(at + x * u0, -x)] if i else []) + ([(at + x * u1, x)] if i < len(teeth) - 2 else [])
            run = (x * (u1 - u0) + d * (h1 - h0)).normalized()
            n = run.cross(y)
            slabs.append((sides, at + x * u0 + d * h0, n if n.dot(d) > 0 else -n))
    else:
        slabs = [([], at, d)]
    me = ob.data
    me.calc_loop_triangles()
    cn = [V(c.vector) for c in me.corner_normals]
    tris = [[me.vertices[i].co.copy() for i in t.vertices] for t in me.loop_triangles]
    nor = [[cn[i] for i in t.loops] for t in me.loop_triangles]
    tree = BVHTree.FromPolygons([p for t in tris for p in t], [(i * 3, i * 3 + 1, i * 3 + 2) for i in range(len(tris))])
    two = ob.copy()
    two.data = me.copy()
    bpy.context.scene.collection.objects.link(two)
    for o, s in ((ob, 1), (two, -1)):
        acc = bmesh.new()
        acc.from_mesh(me)
        acc.clear()
        for sides, c, n in slabs:
            bm = bmesh.new()
            bm.from_mesh(o.data)
            for co, no in sides + [(c, n * s)]:
                bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], dist=1e-6, plane_co=co, plane_no=no, clear_outer=True)
            t = bpy.data.meshes.new("t")
            bm.to_mesh(t)
            bm.free()
            acc.from_mesh(t)
            bpy.data.meshes.remove(t)
        edge = [v for v in acc.verts if v.is_boundary]
        bmesh.ops.remove_doubles(acc, verts=edge, dist=2e-6)
        # close the break, one loop for each solid that went through it
        near = [e for e in acc.edges if e.is_boundary and min(abs((v.co - c).dot(n)) for sides, c, n in slabs for v in e.verts) < 2e-5]
        made = bmesh.ops.edgeloop_fill(acc, edges=near, mat_nr=0, use_smooth=False)["faces"] if near else []
        cap = {f for f in made}
        for f in made:
            f.material_index = next((q.material_index for e in f.edges for q in e.link_faces if q not in cap), 0)
        bmesh.ops.triangulate(acc, faces=[f for f in made if len(f.verts) > 4])
        acc.faces.index_update()
        flag = [f.normal.length > 0 and all(min(abs((v.co - c).dot(n)) for _, c, n in slabs) < 2e-5 for v in f.verts) for f in acc.faces]
        acc.to_mesh(o.data)
        acc.free()
        o["caps"] = [i for i, f in enumerate(flag) if f]
        _normals(o.data, tree, tris, nor, flag)
    return two


def unbroken(ob, whole, middle, dark="graphite"):
    """For the pictures: gives the piece `ob`, broken off by broken(), the skin of the whole part, so that no wear, shade or line follows the break
    while nothing is broken. The faces of the break itself stay, a little smaller than the skin and in bare dark metal."""
    me, caps = ob.data, set(ob.get("caps", []))
    bm = bmesh.new()
    bm.from_mesh(whole.data)
    mats = list(whole.data.materials)
    m = bpy.data.materials[dark]
    if m not in mats:
        mats.append(m)
    slot = mats.index(m)
    faces = [me.polygons[i] for i in caps]
    mid = V(middle) - ob.location
    r = [(me.vertices[i].co - mid).length for f in faces for i in f.vertices]
    lo, hi = min(r), max(r)
    seen = {}
    for f in faces:
        vs = []
        for i in f.vertices:
            if i not in seen:
                d = me.vertices[i].co - mid
                k = d.length
                k = min(max(k, lo + .0035), hi - .0035)
                seen[i] = bm.verts.new(mid + d.normalized() * k)
            vs.append(seen[i])
        try:
            bm.faces.new(vs).material_index = slot
        except ValueError:
            pass
    new = bpy.data.meshes.new(me.name + "_whole")
    bm.to_mesh(new)
    bm.free()
    for q in mats:
        new.materials.append(q)
    ob.data = new
