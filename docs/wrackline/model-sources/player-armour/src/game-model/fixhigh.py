"""Calm the seat seam and the fold under the arm of the fine suit: python fixhigh.py"""
import bpy, pickle, numpy as np, os, shutil
from scipy.sparse import coo_matrix, diags
S = "/tmp/a/tp/high.blend"; B = "/tmp/a/tp/high_raw.blend"
if not os.path.exists(B): shutil.copy(S, B)
bpy.ops.wm.open_mainfile(filepath=B); H = pickle.load(open("/tmp/a/tp/high_parts.pkl", "rb"))
o = [bpy.data.objects[n] for n in H["suit"] if n in bpy.data.objects]; print([(x.name, len(x.data.vertices)) for x in o]); o = o[0]; me = o.data; n = len(me.vertices)
P = np.empty(n * 3, np.float32); me.vertices.foreach_get("co", P); P = P.reshape(-1, 3).astype(float); M = np.array(o.matrix_world); print("matrix", np.abs(M - np.eye(4)).max(), "x from", P[:, 0].min(), P[:, 0].max())
e = np.empty(len(me.edges) * 2, np.int32); me.edges.foreach_get("vertices", e); e = e.reshape(-1, 2); print("mean edge mm", 1000 * np.linalg.norm(P[e[:, 0]] - P[e[:, 1]], axis=1).mean())
r = lambda t: np.clip(t, 0, 1) ** 2 * (3 - 2 * np.clip(t, 0, 1)); x, y, z = P.T
seat = r((.032 - np.abs(x)) / .014) * r((z - .735) / .03) * r((1.00 - z) / .03) * r((y + .075) / .04)
import rig; c = rig.SRC["upperarm01.L"]; print("shoulder at", c)
arm = np.zeros(n)
for q, rad in (((.185, .045, 1.27), .06), ((.185, .0, 1.27), .055), ((.20, .03, 1.315), .06), ((.20, -.01, 1.32), .05)): arm = np.maximum(arm, r((rad - np.linalg.norm(P - q, axis=1)) / .025))
k = np.maximum(seat, .9 * arm); I = np.nonzero(k > 0)[0]; print("points", len(I), "armpit", (arm > 0).sum()); mid = np.abs(x) < 1e-5; P0 = P.copy()
m = np.full(n, -1); keep = np.zeros(n, bool); keep[I] = True; q = keep[e].any(1); J = np.unique(e[q]); m[J] = np.arange(len(J)); a = m[e[q]]
G = coo_matrix((np.ones(len(a) * 2), (np.r_[a[:, 0], a[:, 1]], np.r_[a[:, 1], a[:, 0]])), (len(J),) * 2).tocsr(); G = diags(1 / np.asarray(G.sum(1)).ravel()) @ G; p = P[J]; kk = k[J][:, None]; mm = mid[J]
for t in range(2600):
    p = p + kk * .6 * (G @ p - p); p[mm, 0] = 0
P[J] = p; d = np.linalg.norm(P - P0, axis=1) * 1000; print("moved mm: most", d.max(), "seat", d[seat > .5].mean(), "arm", d[arm > .5].mean())
me.vertices.foreach_set("co", P.astype(np.float32).ravel()); me.update()
for p, ns in H.items():                     # inside-out pieces
    for q in ns:
        if p in ("suit", "gloves", "helmet") or q not in bpy.data.objects: continue
        w = bpy.data.objects[q].data; V = np.empty(len(w.vertices) * 3, np.float32); w.vertices.foreach_get("co", V); V = V.reshape(-1, 3).astype(float); V -= V.mean(0); w.calc_loop_triangles(); T = np.empty(len(w.loop_triangles) * 3, np.int32); w.loop_triangles.foreach_get("vertices", T); T = T.reshape(-1, 3)
        v = np.einsum("ij,ij->i", V[T[:, 0]], np.cross(V[T[:, 1]], V[T[:, 2]])).sum() / 6e-6
        if v < -.01: print("turned", p, q, round(v, 2)); w.flip_normals()
# a keeper over the join of the belt
import keeper; k_ = keeper.make("keeper", 3); k_.data.materials.append(bpy.data.objects[H["belt"][2]].data.materials[0]); H["belt"].append("keeper")
pickle.dump(H, open("/tmp/a/tp/high_parts2.pkl", "wb"))
# helmet and belt pouches: the fitted surface has dents and hairline cracks up close, so these come from the clean source
T_ = pickle.load(open("/tmp/a/tp/tpose.pkl", "rb"))["parts"]; led = [n for n in H["helmet"] if n != "helmetT"]
want = list(T_["helmet"]) + list(T_["belt"])
with bpy.data.libraries.load("/tmp/a/tp/tpose.blend") as (src, dst): dst.objects = list(want)
new = dict(zip(want, dst.objects))
for n in H["helmet"] + [q for q in H["belt"] if q != "keeper"]:
    if n in bpy.data.objects and bpy.data.objects[n] not in new.values(): bpy.data.objects.remove(bpy.data.objects[n])
for p in ("helmet", "belt"):
    for n in T_[p]: bpy.context.scene.collection.objects.link(new[n]); new[n].hide_render = False
    H[p] = [new[n].name for n in T_[p]] + (["keeper"] if p == "belt" else [])
print("helmet and belt from the source:", len(H["helmet"]), len(H["belt"])); pickle.dump(H, open("/tmp/a/tp/high_parts2.pkl", "wb")); bpy.data.orphans_purge(do_recursive=True)
bpy.ops.wm.save_as_mainfile(filepath=S)
