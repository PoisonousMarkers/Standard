"""Small helpers for the g_<robot>.py files: hit boxes on any axes, and parts divided after they are built."""
import math

from mathutils import Matrix, Vector

V = Vector
X, Y, Z = V((1, 0, 0)), V((0, 1, 0)), V((0, 0, 1))
MIRROR = Matrix.Diagonal((-1, 1, 1, 1))


def game(v):
    return V((-v[0], v[2], v[1]))


def axis(v):
    """A direction of the kit's space as the .json has it."""
    return [round(c, 4) + 0. for c in game(v).normalized()]


def slab(part, joint, at, ax, ay, size, shape="box"):
    """Hit shape on any axes of the kit's space: size along ax, along ay, and out of their plane."""
    x, z = game(ax).normalized(), game(ay)
    z = (z - x * z.dot(x)).normalized()
    y = z.cross(x)
    turn = [math.degrees(math.asin(max(-1, min(1, -z.y)))), math.degrees(math.atan2(z.x, z.z)), math.degrees(math.atan2(x.y, y.y))]
    return (part, joint, shape, tuple(at), size, [round(a, 1) for a in turn])


def bar(part, joint, a, b, wide, deep, side=X):
    """Hit box from a to b: `wide` along `side`, `deep` across both."""
    a, b = V(a), V(b)
    return slab(part, joint, (a + b) / 2, side, b - a, (wide, (b - a).length, deep))


def drum(part, joint, a, b, r):
    """Round hit shape from a to b. A disc lies in the plane of its first two sizes."""
    a, b = V(a), V(b)
    d = b - a
    x = d.orthogonal() if abs(d.normalized().x) > .9 else X
    x = (x - d * x.dot(d) / d.length_squared).normalized()
    return slab(part, joint, (a + b) / 2, x, d.cross(x), (r * 2, r * 2, d.length), "disc")


def halves(ob, at, d):
    """Divides a part at the plane through `at` across d; what runs through is cut and closed. The first half keeps the object, the second is beyond the plane."""
    import bmesh
    import bpy
    at, d, o = V(at), V(d).normalized(), ob.location
    two = ob.copy()
    two.data = ob.data.copy()
    bpy.context.scene.collection.objects.link(two)
    for x, up in ((ob, True), (two, False)):
        bm = bmesh.new()
        bm.from_mesh(x.data)
        names = [m.name.split(".")[0] if m else "" for m in x.data.materials]
        dark = names.index("graphite") if "graphite" in names else 0
        drop = []
        for isle in islands(bm):
            h = [(v.co + o - at).dot(d) for f in isle for v in f.verts]
            lo, hi = min(h), max(h)
            if lo > -.004 or hi < .004:
                if ((lo + hi) / 2 < 0) != up:
                    drop += isle
                continue
            geo = list({v for f in isle for v in f.verts}) + list({e for f in isle for e in f.edges}) + isle
            r = bmesh.ops.bisect_plane(bm, geom=geo, dist=1e-6, plane_co=at - o, plane_no=d if up else -d, clear_outer=True)
            rim = [e for e in r["geom_cut"] if isinstance(e, bmesh.types.BMEdge)]
            new = bmesh.ops.triangle_fill(bm, use_beauty=True, use_dissolve=False, edges=rim, normal=d if up else -d)["geom"]
            for f in new:
                if isinstance(f, bmesh.types.BMFace):
                    f.material_index, f.smooth = dark, False
                    if f.normal.dot(d if up else -d) < 0:
                        f.normal_flip()
                    for e in f.edges:
                        e.smooth = False
        bmesh.ops.delete(bm, geom=[f for f in drop if f.is_valid], context="FACES")
        bm.to_mesh(x.data)
        bm.free()
    return two


def islands(bm):
    """Connected faces, as lists."""
    seen, out = set(), []
    for f in list(bm.faces):
        if f in seen:
            continue
        todo, isle = [f], []
        seen.add(f)
        while todo:
            q = todo.pop()
            isle.append(q)
            for e in q.edges:
                for w in e.link_faces:
                    if w not in seen:
                        seen.add(w)
                        todo.append(w)
        out.append(isle)
    return out


def shed(ob, on, reach, keep=False, pick=None, most=1.):
    """Takes the faces off `ob` that lie on another part (or on more of the same one), closer than `reach`: gone, or kept as an object of their own.
    pick(face, material) may choose which are looked at; `most`: how much of a face has to be covered."""
    import bmesh
    import bpy
    from mathutils.bvhtree import BVHTree
    o = ob.location - on.location
    tree = BVHTree.FromPolygons([v.co for v in on.data.vertices], [tuple(p.vertices) for p in on.data.polygons])
    co = [v.co for v in ob.data.vertices]
    names = [m.name.split(".")[0] if m else "" for m in ob.data.materials]
    gone = set()
    for p in ob.data.polygons:
        if pick and not pick(p, names[p.material_index]):
            continue
        q = [co[i] for i in p.vertices]
        hit = [tree.ray_cast(p.center.lerp(q[i].lerp(q[(i + 1) % len(q)], u), t) + o + p.normal * 1e-4, p.normal, reach)[0] is not None for i in range(len(q)) for u in (0, .2, .4, .6, .8) for t in (.02, .2, .4, .6, .8, .97)]
        if sum(hit) >= most * len(hit):
            gone.add(p.index)
    two = None
    if keep:
        two = ob.copy()
        two.data = ob.data.copy()
        bpy.context.scene.collection.objects.link(two)
    for x, out in ((ob, True), (two, False)) if keep else ((ob, True),):
        bm = bmesh.new()
        bm.from_mesh(x.data)
        bm.faces.ensure_lookup_table()
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if (f.index in gone) == out], context="FACES")
        bm.to_mesh(x.data)
        bm.free()
    return two


def also(P, new, old, piv):
    """The detailed side of an object made by shed(): the whole part again."""
    import bpy
    P[new] = P[old].copy()
    P[new].data = P[old].data.copy()
    bpy.context.scene.collection.objects.link(P[new])
    piv[new] = piv[old]
