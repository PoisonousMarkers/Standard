"""Lay Tripo's mesh over the source: one scale per axis, then a soft pull so that every limb lies where the joints expect it. python fit2.py NAME [parts]"""
import sys, json, struct, time
import numpy as np
from scipy.spatial import cKDTree
t0 = time.time(); say = lambda *a: print(round(time.time() - t0), *a, flush=True)
name = sys.argv[1]; only = sys.argv[2].split("+") if len(sys.argv) > 2 else None
b = open(f"/tmp/a/tripo/{name}.glb", "rb").read(); n = struct.unpack("<I", b[12:16])[0]; js = json.loads(b[20:20 + n]); B = memoryview(b)[28 + n:]
def acc(i):
    a = js["accessors"][i]; v = js["bufferViews"][a["bufferView"]]; k = {"SCALAR": 1, "VEC2": 2, "VEC3": 3}[a["type"]]; t = {5126: np.float32, 5123: np.uint16, 5125: np.uint32}[a["componentType"]]
    off = v.get("byteOffset", 0) + a.get("byteOffset", 0); s = v.get("byteStride", 0)
    if s and s != np.dtype(t).itemsize * k:
        r = np.frombuffer(B[off:off + s * a["count"]], np.uint8)[: s * (a["count"] - 1) + np.dtype(t).itemsize * k]
        return np.lib.stride_tricks.as_strided(r, (a["count"], np.dtype(t).itemsize * k), (s, 1)).copy().view(t).reshape(-1, k)
    return np.frombuffer(B, t, a["count"] * k, off).reshape(-1, k)
p = js["meshes"][0]["primitives"][0]; nd = [q for q in js["nodes"] if "mesh" in q][0]; print({k: v for k, v in nd.items()}, js["nodes"])
P, N, uv, F = acc(p["attributes"]["POSITION"]).astype(float), acc(p["attributes"]["NORMAL"]).astype(float), acc(p["attributes"]["TEXCOORD_0"]), acc(p["indices"]).reshape(-1, 3)
if "matrix" in nd: print("node has a matrix", nd["matrix"])
q = P  # glTF y up; Blender's importer: (x, -z, y). Tripo's front is +x there -> -y here
bl = lambda v: np.stack([v[:, 0], -v[:, 2], v[:, 1]], 1)
turn = lambda v: np.stack([v[:, 1], -v[:, 0], v[:, 2]], 1)
Q, NQ = turn(bl(P)), turn(bl(N))
S = np.load("/tmp/a/tp/src.npz"); V, T = S["V"], S["T"]; pt = S["part"]
if only: k = np.isin(pt, [list(S["names"]).index(o) for o in only]); T = T[k]
tri = V[T]; A = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]); ar = np.linalg.norm(A, axis=1); rng = np.random.default_rng(0)
i = rng.choice(len(T), 1500000 if not only else 500000, p=ar / ar.sum()); u = rng.random((len(i), 2)); u = np.where(u.sum(1, keepdims=True) > 1, 1 - u, u)
sp = tri[i, 0] + (tri[i, 1] - tri[i, 0]) * u[:, :1] + (tri[i, 2] - tri[i, 0]) * u[:, 1:]; sn = A[i] / ar[i, None]
tree = cKDTree(sp); say("source sampled")
lo, hi, l2, h2 = Q.min(0), Q.max(0), sp.min(0), sp.max(0); s = (h2 - l2) / (hi - lo); print("scales by box", s); t = l2 - lo * s
j = rng.choice(len(Q), 60000, False)
for it in range(40):
    X = Q[j] * s + t; d, k = tree.query(X, workers=4)
    ok = (d < np.quantile(d, .8)) & ((sn[k] * NQ[j]).sum(1) > .5)
    for a in range(3):
        M = np.stack([Q[j][ok, a], np.ones(ok.sum())], 1); s[a], t[a] = np.linalg.lstsq(M, sp[k][ok, a], rcond=None)[0]
say("scales", s, "mm off", (np.quantile(d, [.5, .8, .95, .99]) * 1000).round(2))
X = Q * s + t
# soft pull: average offset in a 6 cm, then 3 cm neighbourhood
for rad, m in ((.06, 40000), (.03, 80000), (.018, 120000)):
    j = rng.choice(len(X), m, False); d, k = tree.query(X[j], k=6, workers=4)
    good = (sn[k] * NQ[j][:, None]).sum(2) > .75; d = np.where(good, d, 9); best = d.argmin(1); dd = d[np.arange(m), best]; kk = k[np.arange(m), best]
    ok = dd < .012; c = X[j][ok]; off = sp[kk][ok] - c; ct = cKDTree(c)
    def field(q):
        w, id_ = ct.query(q, k=48, workers=4); w = np.exp(-(w / (rad * .5)) ** 2) + 1e-9; return (off[id_] * w[..., None]).sum(1) / w.sum(1, keepdims=True)
    g = rng.choice(len(X), min(len(X), 150000), False); fg = field(X[g]); gt = cKDTree(X[g])
    out = np.empty_like(X)
    for a in range(0, len(X), 500000):
        w, id_ = gt.query(X[a:a + 500000], k=6, workers=4); w = 1 / (w + 1e-4); out[a:a + 500000] = (fg[id_] * w[..., None]).sum(1) / w.sum(1, keepdims=True)
    X = X + out; d, _ = tree.query(X[j], workers=4); say("pull", rad, "mm off", (np.quantile(d, [.5, .8, .95, .99]) * 1000).round(2))
np.savez(f"/tmp/a/tripo/{name}.npz", P=X.astype(np.float32), F=F, uv=uv, s=s, t=t); say("saved")
