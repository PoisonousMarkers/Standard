"""The fine surfaces for baking: source pieces laid onto Tripo's surface where Tripo is good (helmet, cloth, gloves, boots, straps). Saves /tmp/a/tp/high.blend"""
import sys, pickle, time
sys.path.insert(0, "/tmp/a/src")
import bpy, bmesh, numpy as np
from mathutils import Vector
from scipy.spatial import cKDTree
from scipy.sparse import coo_matrix, diags
t0 = time.time(); say = lambda *a: print(round(time.time() - t0), *a, flush=True)
bpy.ops.wm.open_mainfile(filepath="/tmp/a/tp/tpose.blend")
D = pickle.load(open("/tmp/a/tp/tpose.pkl", "rb"))
S = np.load("/tmp/a/tp/src.npz"); names = list(S["names"]); tri = S["V"][S["T"]]; cen = tri.mean(1); nn = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]); nn /= np.maximum(np.linalg.norm(nn, axis=1, keepdims=True), 1e-12)
ct = cKDTree(cen); say("tree")
SOFT = {"suit": .85, "gloves": .8, "belt": .8, "belly0": .7, "belly1": .7, "belly2": .7, "boot.L": 1, "shaft.L": 1, "sarm0.L": .7, "sleg0.L": .7, "carrier": .7}
SKIP = {"boot.L": ("rubber",), "belt": ("shell", "anodized"), "helmet": ("anodized", "led_blue")}
T = {}
def tripo(n):
    b = np.load(f"/tmp/a/tripo/{n}.npz"); P, F = b["P"], b["F"]
    c = P[F].mean(1); m = np.cross(P[F[:, 1]] - P[F[:, 0]], P[F[:, 2]] - P[F[:, 0]]); m /= np.maximum(np.linalg.norm(m, axis=1, keepdims=True), 1e-12)
    _, k = ct.query(c, k=3, workers=4); ok = (nn[k] * m[:, None]).sum(2); j = np.where(ok[:, 0] > .3, k[:, 0], np.where(ok[:, 1] > .3, k[:, 1], k[:, 2])); lab = S["part"][j]
    me = bpy.data.meshes.new(n); me.vertices.add(len(P)); me.vertices.foreach_set("co", P.ravel()); me.loops.add(F.size); me.loops.foreach_set("vertex_index", F.ravel().astype(np.int32)); me.polygons.add(len(F)); me.polygons.foreach_set("loop_start", np.arange(0, F.size, 3, dtype=np.int32)); me.update()
    o = bpy.data.objects.new("T_" + n, me); bpy.context.scene.collection.objects.link(o); bpy.context.view_layer.update(); say("tripo", n); return o, lab
for n_, q_ in D["parts"].items():          # the right side is the mirror of the left
    if n_.endswith(".R"):
        for o_ in q_: bpy.data.objects.remove(bpy.data.objects[o_])
bpy.data.orphans_purge(do_recursive=True)
T["body"] = tripo("body")
rep = {}
for part, k in SOFT.items():
    ob, lab = T["helmet" if part == "helmet" else "body"]; pi = names.index(part)
    for on in D["parts"][part]:
        o = bpy.data.objects[on]; ms = o.data.materials[0].name.split(".")[0]
        if ms in SKIP.get(part, ()): continue
        M = np.array(o.matrix_world); Mi = np.linalg.inv(M)
        area = sum(f.area for f in o.data.polygons); lv = 0
        while lv < 3 and area / (len(o.data.vertices) * 4 ** lv) > 1.35e-6 * (1 if part != "helmet" else .5) and len(o.data.vertices) * 4 ** (lv + 1) < (1700000 if part != "helmet" else 700000): lv += 1
        if lv:
            m = o.modifiers.new("s", "SUBSURF"); m.subdivision_type = "SIMPLE" if len(o.data.vertices) < 3000 and part == "belt" else "CATMULL_CLARK"; m.levels = m.render_levels = lv
            dg = bpy.context.evaluated_depsgraph_get(); me = bpy.data.meshes.new_from_object(o.evaluated_get(dg), preserve_all_data_layers=True, depsgraph=dg); o.modifiers.clear(); o.data = me
        me = o.data; n = len(me.vertices); P = np.empty(n * 3); N = np.empty(n * 3); me.vertices.foreach_get("co", P); me.vertices.foreach_get("normal", N)
        P = P.reshape(-1, 3) @ M[:3, :3].T + M[:3, 3]; N = N.reshape(-1, 3) @ M[:3, :3].T; N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
        H = .0035 if part in ("helmet",) else .006
        d, w = np.zeros(n), np.zeros(n); rc = ob.ray_cast; A = P + N * H
        for i in range(n):
            ok, q, m, f = rc(A[i], -N[i], distance=2 * H)
            if ok and lab[f] == pi and m.dot(Vector(N[i])) > .45: d[i] = H - (A[i] - np.array(q)) @ N[i]; w[i] = 1
        # points Tripo does not show take the offset of their neighbours, fading out; one light smoothing for all
        e = np.empty(len(me.edges) * 2, np.int64); me.edges.foreach_get("vertices", e); e = e.reshape(-1, 2)
        G = coo_matrix((np.ones(len(e) * 2), (np.r_[e[:, 0], e[:, 1]], np.r_[e[:, 1], e[:, 0]])), (n, n)).tocsr(); G = diags(1 / np.maximum(np.asarray(G.sum(1)).ravel(), 1)) @ G
        d0 = d * w; a, b = d0.copy(), w.copy()
        for _ in range(14): a, b = .5 * a + .5 * (G @ a), .5 * b + .5 * (G @ b)
        soft = a / np.maximum(b, 1e-3) * np.clip(b * 1.5, 0, 1)
        s2 = d0.copy()
        for _ in range(2): s2 = .5 * s2 + .5 * (G @ s2)
        edge = np.clip((b - .75) / .25, 0, 1)
        d = (s2 * edge + soft * (1 - edge)) * k
        P2 = P + N * d[:, None]; me.vertices.foreach_set("co", (P2 @ Mi[:3, :3].T + Mi[:3, 3]).ravel()); me.update()
        rep.setdefault(part, []).append((ms, n, round(w.mean(), 2), round(float(np.abs(d).mean()) * 1000, 2)))
    say(part, rep.get(part))
me_ = T["body"][0].data; bpy.data.objects.remove(T.pop("body")[0]); bpy.data.meshes.remove(me_)
# the helmet is Tripo's own surface, thinned out; what each place is made of comes from the source
import fast_simplification
b = np.load("/tmp/a/tripo/helmet.npz"); V_, F_ = fast_simplification.simplify(b["P"].astype(np.float32), b["F"].astype(np.int32), target_count=1100000, agg=3); say("helmet", len(V_), len(F_))
c = V_[F_].mean(1); m = np.cross(V_[F_[:, 1]] - V_[F_[:, 0]], V_[F_[:, 2]] - V_[F_[:, 0]]); m /= np.maximum(np.linalg.norm(m, axis=1, keepdims=True), 1e-12)
hk = np.where(S["part"] == names.index("helmet"))[0]; _, k = cKDTree(cen[hk]).query(c, k=4, workers=4); k = hk[k]; ok = (nn[k] * m[:, None]).sum(2) > .5; j = k[np.arange(len(k)), np.where(ok.any(1), ok.argmax(1), 0)]; mt = S["mat"][j]
me_ = bpy.data.meshes.new("helmetT"); me_.vertices.add(len(V_)); me_.vertices.foreach_set("co", V_.ravel()); me_.loops.add(F_.size); me_.loops.foreach_set("vertex_index", F_.ravel().astype(np.int32)); me_.polygons.add(len(F_)); me_.polygons.foreach_set("loop_start", np.arange(0, F_.size, 3, dtype=np.int32))
u = np.unique(mt)
for q in u: me_.materials.append(bpy.data.materials[str(S["mats"][q])])
me_.polygons.foreach_set("material_index", np.searchsorted(u, mt).astype(np.int32)); me_.update(); me_.shade_smooth()
hs_ = D["parts"]["helmet"]; leds = [n for n in hs_ if bpy.data.objects[n].data.materials[0].name.startswith("led")]
for n in hs_:
    if n not in leds: bpy.data.objects.remove(bpy.data.objects[n])
o = bpy.data.objects.new("helmetT", me_); bpy.context.scene.collection.objects.link(o); D["parts"]["helmet"] = ["helmetT"] + leds
pickle.dump(D["parts"], open("/tmp/a/tp/high_parts.pkl", "wb"))
for o, _ in T.values(): bpy.data.objects.remove(o)
bpy.data.orphans_purge(do_recursive=True)
bpy.ops.wm.save_as_mainfile(filepath="/tmp/a/tp/high.blend"); say("saved")
