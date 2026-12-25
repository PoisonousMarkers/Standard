"""The light pieces: python lowmake.py ; reads plain.blend + high.blend, saves /tmp/a/tp/low.blend (standing as tpose.blend) and low.pkl"""
import sys, pickle, time, math
sys.path.insert(0, "/tmp/a/src")
import bpy, bmesh, numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree
import human, designs as DS
t0 = time.time(); say = lambda *a: print(round(time.time() - t0), *a, flush=True)
bpy.ops.wm.open_mainfile(filepath="/tmp/a/tp/plain.blend")
D = pickle.load(open("/tmp/a/tp/plain.pkl", "rb")); DH = pickle.load(open("/tmp/a/tp/tpose.pkl", "rb"))
C = bpy.context; sc = C.scene
with bpy.data.libraries.load("/tmp/a/tp/high.blend") as (src, dst): dst.objects = [DH["parts"]["suit"][0], DH["parts"]["gloves"][0]]
hs, hg = dst.objects
def pts(o, k="co"):
    a = np.empty(len(o.data.vertices) * 3); o.data.vertices.foreach_get(k, a); return a.reshape(-1, 3)
out = {}                                # name -> dict(ob, part, mirror)
def new(name, V, F, part, mirror):
    me = bpy.data.meshes.new(name); me.from_pydata(np.asarray(V).tolist(), [], [list(map(int, f)) for f in F]); o = bpy.data.objects.new("L_" + name, me); sc.collection.objects.link(o)
    out[name] = dict(ob=o, part=part, mirror=mirror); return o
def shade(o, ang=40):
    bm = bmesh.new(); bm.from_mesh(o.data); bmesh.ops.triangulate(bm, faces=bm.faces, quad_method="BEAUTY")
    for f in bm.faces: f.smooth = True
    for e in bm.edges: e.smooth = not (len(e.link_faces) == 2 and e.calc_face_angle(0) > math.radians(ang))
    bm.to_mesh(o.data); bm.free()
# ------------------------------------------------------------------ cloth and gloves on the body's own net (made for bending)
h = human.load(**DS.BODY.get("regular2", {}))
hc = [h.col[c] for c in h.order if c.startswith(("wrist", "metacarpal", "finger"))]; fc = [h.col[c] for c in h.order if c.startswith(("foot", "toe"))]
hw, fw = h.W[:, hc].sum(1), h.W[:, fc].sum(1); top = h.J["head"][2] + .012
allb = h.groups["body"]
bs = [f for f in allb if not all(h.v[i, 2] > top for i in f) and not all(fw[i] > .9 for i in f) and not all(hw[i] > .8 for i in f)]
bg = [f for f in allb if all(hw[i] > .35 for i in f)]
def half(high, faces, name, fine):
    used = np.unique([i for f in faces for i in f]); ix = -np.ones(len(h.v), int); ix[used] = np.arange(len(used)); P = pts(high)[:len(used)].copy(); rest = h.v[used]
    print(name, "base net check, mm:", np.abs(pts(high)[:len(used)] - pts(bpy.data.objects[D["parts"][name][0]])[:len(used)]).max() * 1000)
    fs = [[ix[i] for i in f] for f in faces if all(h.v[i, 0] > -1e-4 for i in f)]
    P[np.abs(rest[:, 0]) < 1e-4, 0] = 0; u = np.unique([i for f in fs for i in f]); jx = -np.ones(len(used), int); jx[u] = np.arange(len(u)); V, F = P[u], [[jx[i] for i in f] for f in fs]; r = rest[u]
    bm = bmesh.new(); lr = bm.verts.layers.float_vector.new("rest"); vs = [bm.verts.new(p) for p in V]
    for v, q in zip(vs, r): v[lr] = q
    for f in F: bm.faces.new([vs[i] for i in f])
    bm.verts.index_update(); bm.verts.ensure_lookup_table(); n0 = len(bm.verts)
    if fine:
        es = {e for f in bm.faces if fine(np.mean([v[lr][:] for v in f.verts], 0)) for e in f.edges}
        bmesh.ops.subdivide_edges(bm, edges=list(es), cuts=1, use_grid_fill=True)
        hb = BVHTree.FromPolygons([Vector(p) for p in pts(high)], [tuple(f.vertices) for f in high.data.polygons])
        for v in bm.verts:
            if v.index >= n0 or v.index < 0:
                c = abs(v[lr][0]) < 1e-4; v.co = hb.find_nearest(v.co)[0]
                if c: v.co.x = 0
    # close the openings (inside boots, gloves and collar)
    be = [e for e in bm.edges if e.is_boundary and not all(abs(v.co.x) < 1e-6 for v in e.verts)]
    left = set(be); caps = 0
    while left:
        e = left.pop(); chain = {e}; st = [e]
        while st:
            x = st.pop()
            for v in x.verts:
                for y in v.link_edges:
                    if y in left: left.discard(y); chain.add(y); st.append(y)
        vs_ = {v for x in chain for v in x.verts}; m_ = np.mean([v.co[:] for v in vs_], 0)
        if any(abs(v.co.x) < 1e-6 for v in vs_): m_[0] = 0
        cv = bm.verts.new(m_); caps += 1
        for x in chain:
            l_ = x.link_loops[0]; bm.faces.new((l_.link_loop_next.vert, l_.vert, cv))
    print(name, "openings closed", caps)
    me = bpy.data.meshes.new(name); bm.verts.index_update(); bmesh.ops.triangulate(bm, faces=bm.faces, quad_method="BEAUTY"); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new("L_" + name, me); sc.collection.objects.link(o); out[name] = dict(ob=o, part=name, mirror=True); say(name, len(me.polygons), "open edges", len(be)); return o
J = h.J; e_, k_, hp, sh = (J[q + ".L"] for q in ("lowerarm01", "lowerleg01", "upperleg01", "upperarm01"))
near = lambda p, q, r: np.linalg.norm(np.array(p) - q) < r
def seam(o):
    """the points next to the middle must not fold over it"""
    me = o.data; P = pts(o); e = np.array([x.vertices[:] for x in me.edges]); mid = np.abs(P[:, 0]) < 1e-6; near = (P[:, 0] < .012) & (P[:, 2] < 1.45); P0 = P.copy()
    for _ in range(6):
        S = np.zeros_like(P); c = np.zeros(len(P)); np.add.at(S, e[:, 0], P[e[:, 1]]); np.add.at(S, e[:, 1], P[e[:, 0]]); np.add.at(c, e.ravel(), 1); Q = S / c[:, None]; w = (near * np.clip((.012 - P0[:, 0]) / .008, 0, 1))[:, None] * .6; P = P + w * (Q - P); P[mid, 0] = 0
    hb = BVHTree.FromPolygons([Vector(p) for p in pts(hs)], [tuple(f.vertices) for f in hs.data.polygons]); far = np.linalg.norm(P - P0, axis=1); act = near & (far > 1e-7)
    for i in np.nonzero(act)[0]:
        q, _, _, d = hb.find_nearest(Vector(P[i]))
        if np.linalg.norm(np.array(P0[i]) - np.array(hb.find_nearest(Vector(P0[i]))[0])) > .004: P[i] = P0[i]; continue        # closing faces inside
        P[i] = q
        if mid[i]: P[i, 0] = 0
        elif P[i, 0] < .0022: P[i, 0] = .0022
    print("seam moved, mm, most", np.linalg.norm(P - P0, axis=1).max() * 1000, "off the fine surface", max(hb.find_nearest(Vector(P[i]))[3] for i in np.nonzero(act)[0]) * 1000); me.vertices.foreach_set("co", P.ravel()); me.update()
o = half(hs, bs, "suit", lambda p: near(p, e_, .125) or near(p, k_, .15) or near(p, hp, .13) and p[1] < .06 or near(p, sh, .09)); seam(o); o.data.shade_smooth()
o = half(hg, bg, "gloves", None); o.data.shade_smooth()
# ------------------------------------------------------------------ hard pieces
TRI = dict(helmet=dict(shell=3200, trim=300, visor=420, graphite=900), collar=900, yoke=520, belly0=260, belly1=260, belly2=260, carrier=900, pad=2100, uarm=460, elbow=420, fore=1150, hip=800, thigh=1100, knee=760, shin=1500, handplate=420, shaft=1300, sarm0=260, sleg0=420)
WANT = {"chest": {0: 1100, 1: 1100, 2: 480, 3: 480, 4: 300, 5: 1300}}
def lowd(o, n, name, part, mirror, ang=40):
    q = bpy.data.objects.new("L_" + name, o.data.copy()); q.matrix_world = o.matrix_world; sc.collection.objects.link(q); q.data.transform(q.matrix_world); q.matrix_world.identity()
    bm = bmesh.new(); bm.from_mesh(q.data); bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=2e-5); bmesh.ops.dissolve_degenerate(bm, dist=1e-5, edges=bm.edges); bmesh.ops.triangulate(bm, faces=bm.faces); t = len(bm.faces); bm.to_mesh(q.data); bm.free()
    if t > n:
        m = q.modifiers.new("d", "DECIMATE"); m.ratio = n / t; m.use_collapse_triangulate = True
        dg = C.evaluated_depsgraph_get(); me = bpy.data.meshes.new_from_object(q.evaluated_get(dg)); q.modifiers.clear(); q.data = me
    if len(q.data.polygons) > n * 1.3:
        for d_ in (1e-4, 2e-4, 4e-4):
            bm = bmesh.new(); bm.from_mesh(q.data); bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=d_); bmesh.ops.dissolve_degenerate(bm, dist=d_ / 2, edges=bm.edges); bmesh.ops.triangulate(bm, faces=bm.faces); t = len(bm.faces); bm.to_mesh(q.data); bm.free()
            m = q.modifiers.new("d", "DECIMATE"); m.ratio = min(1, n / t); m.use_collapse_triangulate = True
            dg = C.evaluated_depsgraph_get(); me = bpy.data.meshes.new_from_object(q.evaluated_get(dg)); q.modifiers.clear(); q.data = me
            if len(me.polygons) <= n * 1.3: break
        bm = bmesh.new(); bm.from_mesh(q.data); print("STUBBORN", name, n, len(bm.faces), "open", sum(1 for e in bm.edges if len(e.link_faces) != 2)); bm.free()
    V_ = np.empty(len(q.data.vertices) * 3, np.float32); q.data.vertices.foreach_get("co", V_); V_ = V_.reshape(-1, 3).astype(float); V_ -= V_.mean(0); T_ = np.array([p.vertices[:] for p in q.data.polygons])
    if np.einsum("ij,ij->i", V_[T_[:, 0]], np.cross(V_[T_[:, 1]], V_[T_[:, 2]])).sum() < -1e-7: q.data.flip_normals(); print("turned", name)
    shade(q, ang); q.name = "L_" + name; out[name] = dict(ob=q, part=part, mirror=mirror); return q
def union(a, b):
    for sv in ("MANIFOLD", "EXACT"):
        m = a.modifiers.new("u", "BOOLEAN"); m.operation, m.solver, m.object = "UNION", sv, b; dg = C.evaluated_depsgraph_get(); dg.update(); me = bpy.data.meshes.new_from_object(a.evaluated_get(dg)); a.modifiers.clear()
        if len(me.polygons) > len(a.data.polygons) * .6: a.data = me; return True
    print("UNION FAILED", a.name); return False
mat = lambda o: o.data.materials[0].name.split(".")[0]
for part, obs in D["parts"].items():
    if part.endswith(".R") or part in ("suit", "gloves"): continue
    b = part.split(".")[0]; mir = part.endswith(".L"); O = [bpy.data.objects[n] for n in obs]; plates, i = [], 0
    if b in ("chest", "pad", "fore", "hip", "thigh", "knee", "shin"):
        while i < len(O):
            if mat(O[i]) in ("shell", "graphite") and len(O[i].data.vertices) > 1500:
                p = O[i]
                if i + 1 < len(O) and mat(O[i + 1]) == "trim": p = (O[i], O[i + 1]); i += 1
                plates.append(p)
            elif mat(O[i]) == "led_blue":
                lowd(O[i - 1], 60, f"{part}_lamp{len(plates)}", part, mir, 30); lowd(O[i], 44, f"{part}_led{len(plates)}", part, mir, 30)
            elif b == "thigh" and mat(O[i]) == "shell" and len(O[i].data.vertices) > 1000: lowd(O[i], 130, f"{part}_slot", part, mir, 45)
            i += 1
        tot = TRI.get(b)
        ar = [sum(f.area for f in (p[0] if isinstance(p, tuple) else p).data.polygons) for p in plates]
        for k, p in enumerate(plates):
            a = p[0] if isinstance(p, tuple) else p
            if isinstance(p, tuple): union(p[0], p[1])
            n = WANT[b][k] if b in WANT else int(tot * ar[k] / sum(ar))
            lowd(a, n, f"{part}_{k}", part, mir)
    elif b == "helmet":
        for k, q in enumerate(O):
            m = mat(q)
            if m == "led_blue": lowd(O[k - 1], 60, f"helmet_lamp{k}", part, False, 30); lowd(q, 44, f"helmet_led{k}", part, False, 30)
            elif m == "anodized" or m == "graphite" and len(q.data.vertices) < 200: continue
            else: lowd(q, {"shell": 5000, "trim": 560, "visor": 520}.get(m, 950 if len(q.data.vertices) > 5000 else 200), f"helmet_{k}", part, False)
    elif b == "belt":
        for k, q in enumerate(O):
            m, n = mat(q), len(q.data.vertices)
            if m == "anodized": continue
            lowd(q, 520 if n > 20000 else 150 if m == "webbing" else 130 if n < 2000 and m == "graphite" else 32 if m == "polymer" else 170, f"belt_{k}", part, False)
    elif b == "boot":
        for k, q in enumerate(O):
            m, n = mat(q), len(q.data.vertices); lowd(q, 20 if n < 100 else 160 if n < 200 else 520 if m == "trim" else 330, f"{part}_{k}", part, mir)
    else:
        for k, q in enumerate(O):
            m, n = mat(q), len(q.data.vertices)
            if m == "anodized": continue
            t = TRI.get(b, 44); lowd(q, 44 if n < 200 else t if b != "carrier" else 420 if n > 5000 else 60, f"{part}_{k}", part, mir)
import sys; sys.path.insert(0, '/tmp/a/src'); import keeper
lowd(keeper.make('keeper', 1), 60, 'belt_keeper', 'belt', False, 50)
tot = {}
for k, v in out.items():
    n = len(v["ob"].data.polygons) * (2 if v["mirror"] else 1); tot[v["part"]] = tot.get(v["part"], 0) + n
print(sum(tot.values()), tot)
keep = {v["ob"] for v in out.values()}
for o in list(bpy.data.objects):
    if o not in keep: bpy.data.objects.remove(o)
pickle.dump({k: dict(ob=v["ob"].name, part=v["part"], mirror=v["mirror"]) for k, v in out.items()}, open("/tmp/a/tp/low.pkl", "wb"))
bpy.data.orphans_purge(do_recursive=True); bpy.ops.wm.save_as_mainfile(filepath="/tmp/a/tp/low.blend"); say("saved")
