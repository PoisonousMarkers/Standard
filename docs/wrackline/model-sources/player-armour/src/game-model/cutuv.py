"""Own cuts and layout for the sheet: reads low.blend + hidden.pkl, writes lowuv.blend"""
import sys, pickle, time, heapq
import bpy, numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
t0 = time.time(); say = lambda *a: print(f"[{time.time() - t0:5.0f}s]", *a, flush=True)
CELL = 24 / 2048; W = dict(helmet=1.45, gloves=1.25, handplate=1.2, chest=1.15, pad=1.1, belt=.95, boot=.9, suit=.68, carrier=.5, shaft=.8)
bpy.ops.wm.open_mainfile(filepath="/tmp/a/tp/low.blend"); L = pickle.load(open("/tmp/a/tp/low.pkl", "rb")); hidden = pickle.load(open("/tmp/a/tp/hidden.pkl", "rb"))
def arr(d, k, w, t=np.float32):
    a = np.empty(len(d) * w, t); d.foreach_get(k, a); return a.reshape(-1, w) if w > 1 else a
def bare():
    """cloth under plates that slide shows when they move: it gets its own picture"""
    from mathutils import Vector; from mathutils.bvhtree import BVHTree
    V, F, n = [], [], 0
    for k, v in L.items():
        if v["part"].split(".")[0] in ("chest", "yoke", "belly0", "belly1", "belly2", "belt", "collar", "helmet", "boot", "shaft", "gloves", "carrier", "fore", "handplate"):
            me = bpy.data.objects[v["ob"]].data; q = arr(me.vertices, "co", 3); f = arr(me.loops, "vertex_index", 1, np.int32).reshape(-1, 3)
            for m in ((1, -1) if v["mirror"] else (1,)): V.append(q * [m, 1, 1]); F.append(f + n); n += len(q)
    t = BVHTree.FromPolygons(np.concatenate(V).tolist(), np.concatenate(F).tolist()); h = hidden["suit"]; ce = arr(bpy.data.objects[L["suit"]["ob"]].data.polygons, "center", 3); c = 0
    for i in np.nonzero(h)[0]:
        if t.find_nearest(Vector(ce[i]))[3] > .028: h[i] = False; c += 1
    m = bpy.data.objects[L["suit"]["ob"]].data; q = arr(m.vertices, "co", 3); f = arr(m.loops, "vertex_index", 1, np.int32).reshape(-1, 3); t = BVHTree.FromPolygons(np.concatenate([q, q * [-1, 1, 1]]).tolist(), np.concatenate([f, f[:, ::-1] + len(q)]).tolist()); u = 0
    for k, v in L.items():                       # straps are raised out of the cloth later on: their outer side shows
        if v["part"].split(".")[0] in ("yoke", "sleg0", "sarm0", "carrier") and k in hidden:
            me = bpy.data.objects[v["ob"]].data; ce = arr(me.polygons, "center", 3); fn = arr(me.polygons, "normal", 3)
            for i in np.nonzero(hidden[k])[0]:
                h_ = t.find_nearest(Vector(ce[i]))
                if h_[3] < .025 and np.array(h_[1]) @ fn[i] > .3: hidden[k][i] = False; u += 1
    print("strap faces shown again", u)
    print("cloth faces shown again", c, "still lining", int(h.sum()))
bare()
def clusters(f, fn, fa, ce, tube):
    """grow patches: neighbours that look the same way first; a patch may turn round an edge as long as most of it faces one way"""
    n = len(f); E = {}
    for i, t in enumerate(f):
        for a, b in ((0, 1), (1, 2), (2, 0)):
            E.setdefault((min(t[a], t[b]), max(t[a], t[b])), []).append(i)
    par = np.arange(n); mem = [[i] for i in range(n)]; N = (fn * fa[:, None]).astype(float); A = fa.astype(float); nb = [dict() for _ in range(n)]
    for (a, b), fs in E.items():
        if len(fs) == 2 and fs[0] != fs[1]:
            i, j = fs; l = float(np.linalg.norm(V_[a] - V_[b])); nb[i][j] = nb[i].get(j, 0) + l; nb[j][i] = nb[j].get(i, 0) + l
    def cost(i, j):
        a, b = N[i] / max(np.linalg.norm(N[i]), 1e-12), N[j] / max(np.linalg.norm(N[j]), 1e-12); return A[i] * A[j] / (A[i] + A[j]) * (1.02 - a @ b) / (nb[i].get(j, 1e-6) ** 1.0)
    ver = np.zeros(n, int); H = [(cost(i, j), i, j, 0, 0) for i in range(n) for j in nb[i] if i < j]; heapq.heapify(H); alive = np.ones(n, bool)
    while H:
        c, i, j, vi, vj = heapq.heappop(H)
        if not (alive[i] and alive[j]) or ver[i] != vi or ver[j] != vj: continue
        m = N[i] + N[j]; m /= max(np.linalg.norm(m), 1e-12); k = mem[i] + mem[j]; d = fn[k] @ m; w = fa[k]; tot = w.sum()
        lim = (-.05, .42, .22) if not tube else (.05, .35, .15)
        if d.min() < lim[0] or w[d < lim[1]].sum() > lim[2] * tot: continue
        if len(mem[i]) < len(mem[j]): i, j = j, i
        mem[i] += mem[j]; N[i] += N[j]; A[i] += A[j]; alive[j] = False; ver[i] += 1
        for q, l in nb[j].items():
            if q == i: continue
            nb[i][q] = nb[i].get(q, 0) + l; nb[q].pop(j, None); nb[q][i] = nb[i][q]
        nb[i].pop(j, None)
        for q in nb[i]: heapq.heappush(H, (cost(i, q), min(i, q), max(i, q), ver[min(i, q)], ver[max(i, q)]))
    lab = np.empty(n, int)
    for i in np.nonzero(alive)[0]: lab[mem[i]] = i
    return np.unique(lab, return_inverse=True)[1]
CO, FA, LAB, SCL, ref, n, nl = [], [], [], [], [], 0, 0
for k, v in L.items():
    me = bpy.data.objects[v["ob"]].data; V_ = arr(me.vertices, "co", 3); f = arr(me.loops, "vertex_index", 1, np.int32).reshape(-1, 3); b = v["part"].split(".")[0]; h = hidden.get(k)
    if h is None or len(h) != len(f): h = np.zeros(len(f), bool); print("no lining known for", k)
    g = np.nonzero(~h)[0]
    if len(g) == 0: g = np.arange(1)
    l = clusters(f[g], arr(me.polygons, "normal", 3)[g], np.maximum(arr(me.polygons, "area", 1)[g], 1e-10), None, b in ("suit", "gloves")); w = W.get(b, 1.)
    CO.append(V_); FA.append(f[g] + n); LAB.append(l + nl); SCL.append(np.full(len(g), w)); ref += [(k, len(g))]; n += len(V_); nl += l.max() + 1; hidden[k] = h; h[:] = True; h[g] = False
CO, FA, LAB, SCL = map(np.concatenate, (CO, FA, LAB, SCL)); say("patches", nl)
def unwrap(LAB):
    me = bpy.data.meshes.new("all"); me.from_pydata(CO.tolist(), [], FA.tolist()); me.update(); o = bpy.data.objects.new("all", me); bpy.context.scene.collection.objects.link(o); me.uv_layers.new(name="uv")
    assert len(me.polygons) == len(FA)
    ed = {tuple(sorted(e.vertices)): e.index for e in me.edges}; own = {}; seam = np.zeros(len(me.edges), bool)
    for i, t in enumerate(FA):
        for a, b in ((0, 1), (1, 2), (2, 0)):
            e = ed[tuple(sorted((int(t[a]), int(t[b]))))]
            if e in own and own[e] != LAB[i]: seam[e] = True
            own[e] = LAB[i]
    me.edges.foreach_set("use_seam", seam); C = bpy.context
    for x in C.selected_objects: x.select_set(False)
    o.select_set(True); C.view_layer.objects.active = o; bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT"); bpy.ops.uv.select_all(action="SELECT")
    bpy.ops.uv.unwrap(method="ANGLE_BASED", fill_holes=False, margin=0); bpy.ops.object.mode_set(mode="OBJECT"); return o, me
def tri(u): e, g = u[:, 1] - u[:, 0], u[:, 2] - u[:, 0]; return (e[:, 0] * g[:, 1] - e[:, 1] * g[:, 0]) / 2
A3 = np.linalg.norm(np.cross(CO[FA[:, 1]] - CO[FA[:, 0]], CO[FA[:, 2]] - CO[FA[:, 0]]), axis=1) / 2
for turn in range(4):
    o, me = unwrap(LAB); u = arr(me.uv_layers[0].uv, "vector", 2).reshape(-1, 3, 2).astype(float); a = tri(u); bad = []
    for c in range(LAB.max() + 1):
        q = LAB == c; s = a[q]; tot3 = A3[q].sum(); r = np.abs(s).sum()
        if q.sum() < 1: continue
        flip = min(np.abs(s[s < 0]).sum(), s[s > 0].sum()) / max(r, 1e-12); st = (np.abs(s) / max(r, 1e-12)) / (A3[q] / tot3)
        # shrunk to nothing somewhere, or folded: cut in two
        if q.sum() > 3 and (flip > .002 or (A3[q][st < .12].sum() + A3[q][st > 6].sum()) > .04 * tot3): bad.append(c)
        u[q] *= (tot3 / max(r, 1e-12)) ** .5 * SCL[q][0]
    say("turn", turn, "patches", LAB.max() + 1, "to cut again", len(bad))
    if turn == 3 or not bad: break
    for c in bad:
        q = np.nonzero(LAB == c)[0]; x = CO[FA[q]].mean(1); x = x - np.average(x, axis=0, weights=A3[q]); _, _, vt = np.linalg.svd(x * A3[q][:, None] ** .5, full_matrices=False); s = x @ vt[0] > 0; LAB[q[s]] = LAB.max() + 1
    # a cut may leave loose bits: each connected bit its own patch
    ed = {}; ii, jj = [], []
    for i, t in enumerate(FA):
        for a_, b_ in ((0, 1), (1, 2), (2, 0)):
            e = (min(t[a_], t[b_]), max(t[a_], t[b_]))
            for j in ed.get(e, ()):
                if LAB[i] == LAB[j]: ii.append(i); jj.append(j)
            ed.setdefault(e, []).append(i)
    LAB = connected_components(coo_matrix((np.ones(len(ii)), (ii, jj)), shape=(len(FA),) * 2), directed=False)[1]; bpy.data.objects.remove(o)
import xatlas
key = np.c_[u.reshape(-1, 2), np.repeat(LAB, 3)]; _, first, ix = np.unique(np.round(key * [1e6, 1e6, 1]).astype(np.int64), axis=0, return_index=True, return_inverse=True); uq = u.reshape(-1, 2)[first].astype(np.float32); ix = ix.reshape(-1, 3).astype(np.uint32)
co, po = xatlas.ChartOptions(), xatlas.PackOptions(); po.resolution, po.padding, po.bilinear, po.bruteForce, po.create_image, po.rotate_charts = 2022, 4, True, True, False, True
dens = 2022 * (.47 / np.abs(tri(u)).sum()) ** .5
while True:
    at = xatlas.Atlas(); at.add_uv_mesh(uq, ix); po.texels_per_unit = dens; at.generate(co, po); say("try", round(dens), at.atlas_count)
    if at.atlas_count == 1: break
    dens *= .975
_, idx, t = at[0]; t = np.asarray(t); print("size", at.width, at.height, t.max(0), len(idx), at.chart_count); assert np.allclose(np.asarray(at[0][0])[idx], ix)
u0, u = u, t[idx].astype(float); bad = 0                # each patch as one stiff piece: puts back the corners the packer lost
for q in np.split(np.argsort(LAB, kind="stable"), np.cumsum(np.bincount(LAB))[:-1]):
    A, B = u0[q].reshape(-1, 2), u[q].reshape(-1, 2); ok = np.ones(len(A), bool); wt = np.repeat(np.maximum(np.abs(tri(u0[q])), 1e-14), 3)
    for _ in range(12):
        a0, b0 = np.average(A[ok], axis=0, weights=wt[ok]), np.average(B[ok], axis=0, weights=wt[ok]); X, Y = (A - a0), (B - b0); M = (X[ok] * wt[ok][:, None]).T @ Y[ok]; U, S_, Vt = np.linalg.svd(M); R_ = U @ Vt; k_ = dens / 2022; fit = X @ R_ * k_ + b0; d_ = np.linalg.norm(fit - B, axis=1); lim = max(np.median(d_) * 3, 4e-4); new = d_ < lim
        if (new == ok).all() or new.sum() < 2: break
        ok = new
    bad += (d_ > .002).sum(); u[q] = fit.reshape(-1, 3, 2)
print("corners put back", bad, "of", len(u) * 3, "range", u.min((0, 1)), u.max((0, 1)))
u *= .985 / u.max((0, 1)); a = np.abs(tri(u)); say(f"sheet used {a.sum():.0%}, {(a.sum() / (A3 * SCL ** 2).sum()) ** .5 * 2.048:.2f} pixels to the mm")
bpy.data.objects.remove(o); i = 0
for k, c in ref:
    me = bpy.data.objects[L[k]["ob"]].data; h = hidden[k]
    while me.uv_layers: me.uv_layers.remove(me.uv_layers[0])
    l = me.uv_layers.new(name="uv"); x = np.full((len(me.polygons), 3, 2), 1 - CELL / 2, np.float32); x[~h] = u[i:i + c]; i += c; l.uv.foreach_set("vector", x.ravel())
    at = me.attributes.get("hid") or me.attributes.new("hid", "BOOLEAN", "FACE"); at.data.foreach_set("value", h)
bpy.ops.wm.save_as_mainfile(filepath="/tmp/a/tp/lowuv.blend"); say("saved")
