"""Light pieces take the way the fine surface faces, so that the relief picture has little to correct: writes norm.npz {piece: corner normals}"""
import bpy, pickle, numpy as np
from scipy.spatial import cKDTree
def arr(d, k, w, t=np.float32):
    a = np.empty(len(d) * w, t); d.foreach_get(k, a); return a.reshape(-1, w)
L = pickle.load(open("/tmp/a/tpk/low.pkl", "rb")); H = pickle.load(open("/tmp/a/tpk/high_parts2.pkl", "rb"))
bpy.ops.wm.open_mainfile(filepath="/tmp/a/tpk/high.blend"); T = {}
for p in {v["part"] for v in L.values()}:
    P, N = [], []
    for n in H[p]:
        o = bpy.data.objects.get(n)
        if o is None or len(o.data.vertices) < 100: continue            # bolts do not count
        M = np.array(o.matrix_world); c = arr(o.data.vertices, "co", 3) @ M[:3, :3].T + M[:3, 3]; m = arr(o.data.vertices, "normal", 3) @ M[:3, :3].T; P.append(c); N.append(m)
    if P: N = np.concatenate(N); T[p] = (cKDTree(np.concatenate(P)), N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9))
bpy.ops.wm.open_mainfile(filepath="/tmp/a/tpk/lowuv.blend"); out = {}
for k, v in L.items():
    if v["part"] not in T: continue
    me = bpy.data.objects[v["ob"]].data; c = arr(me.vertices, "co", 3); f = arr(me.loops, "vertex_index", 1, np.int32).ravel(); no = arr(me.corner_normals, "vector", 3).copy(); b = v["part"].split(".")[0]
    mid = np.abs(c[:, 0]) < 1e-6
    if k in ("suit", "gloves"): vn = arr(me.vertices, "normal", 3).copy(); vn[mid, 0] = 0; vn /= np.maximum(np.linalg.norm(vn, axis=1, keepdims=True), 1e-9); no = vn[f]
    t, N = T[v["part"]]; r = .008 if b in ("suit", "gloves", "boot", "shaft") else .005
    d, i = t.query(c[f], k=40, distance_upper_bound=r, workers=4); g = np.isfinite(d); i = np.where(g, i, 0); m = N[i]; w = np.where(g, np.exp(-(d / (r * .45)) ** 2, where=g, out=np.zeros_like(d)), 0) * np.clip((np.einsum("abj,aj->ab", m, no) - .6) / .3, 0, 1)
    s = (m * w[..., None]).sum(1); tot = w.sum(1); q = tot > .4; s /= np.maximum(np.linalg.norm(s, axis=1, keepdims=True), 1e-9); a = np.clip((tot - .4) / 1.0, 0, 1)[:, None] * (.7 if b in ("suit", "gloves", "boot", "shaft") else 1.); r_ = no * (1 - a) + s * a
    if k == "suit": r_[mid[f], 0] = 0
    r_ /= np.maximum(np.linalg.norm(r_, axis=1, keepdims=True), 1e-9); h = arr(me.attributes["hid"].data, "value", 1, bool).ravel(); r_[np.repeat(h, 3)] = no[np.repeat(h, 3)]
    out[k] = r_.astype(np.float32); print(k, "corners taking the fine direction", round(float(q.mean()), 2), "turned by", round(float(np.degrees(np.arccos(np.clip((r_ * no).sum(1), -1, 1))).mean()), 1), "deg")
np.savez("/tmp/a/tpk/norm.npz", **out)
