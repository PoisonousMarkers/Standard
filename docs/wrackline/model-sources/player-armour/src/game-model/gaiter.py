"""A ribbed gaiter between boot and shin plate, drawn on the place of the old one: python gaiter.py  (changes low.blend and high.blend)"""
import sys, pickle; sys.path.insert(0, "/tmp/a/src")
import bpy, numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from scipy.ndimage import gaussian_filter
def arr(o, k="co"): a = np.empty(len(o.data.vertices) * 3, np.float32); o.data.vertices.foreach_get(k, a); M = np.array(o.matrix_world); return a.reshape(-1, 3).astype(float) @ M[:3, :3].T + M[:3, 3]
def tree(obs):
    V, F, n = [], [], 0
    for o in obs:
        V.append(arr(o)); F += [[i + n for i in p.vertices] for p in o.data.polygons]; n += len(V[-1])
    return BVHTree.FromPolygons(np.concatenate(V).tolist(), F)
Z0, Z1, NR = .066, .222, 7                       # foot in the boot, top behind the shin plate, ribs
def field():
    bpy.ops.wm.open_mainfile(filepath="/tmp/a/tp/plain.blend"); bpy.context.view_layer.update(); D = pickle.load(open("/tmp/a/tp/plain.pkl", "rb"))["parts"]; g = lambda p: [bpy.data.objects[n] for n in D[p]]
    sh, sn, su = tree(g("shaft.L")), tree(g("shin.L")), tree(g("suit")); P = arr(g("shaft.L")[0]); zs = np.linspace(Z0, Z1, 60); th = np.linspace(0, 2 * np.pi, 72, endpoint=False)
    c = np.array([[(P[q := np.abs(P[:, 2] - z) < .014][:, i].min() + P[q][:, i].max()) / 2 for i in (0, 1)] for z in zs]); c = np.stack([gaussian_filter(c[:, i], 6, mode="nearest") for i in (0, 1)], 1); R = np.zeros((60, 72)); top = np.full((60, 72), 9.); low = np.zeros((60, 72))
    for i, z in enumerate(zs):
        for j, t in enumerate(th):
            o, d = Vector((*c[i], z)), Vector((np.cos(t), np.sin(t), 0)); p, r = o + d * .14, 0
            h = sh.ray_cast(p, -d, .14); R[i, j] = .14 - h[3] if h[0] is not None else np.nan
            h = sn.ray_cast(o, d, .14); top[i, j] = h[3] if h[0] is not None else 9
            h = su.ray_cast(p, -d, .14); low[i, j] = .14 - h[3] if h[0] is not None else 0
    for i in range(60):
        b = np.isnan(R[i]); R[i, b] = np.interp(th[b], th[~b], R[i, ~b], period=2 * np.pi) if (~b).any() else R[i - 1, b]
    from scipy.ndimage import minimum_filter
    return zs, th, c, gaussian_filter(R, (5, 2), mode=("nearest", "wrap")), minimum_filter(top, (7, 5), mode=("nearest", "wrap")), low
def make(name, na, zz, F, sm):
    zs, th, c, R, top, low = F; from scipy.interpolate import RegularGridInterpolator as I
    w = lambda a: I((zs, np.r_[th, 2 * np.pi]), np.c_[a, a[:, 0]]); a = np.linspace(0, 2 * np.pi, na, endpoint=False); V = []
    for z in zz:
        q = np.c_[np.full(na, z), a]; r = w(R)(q); f = (z - .092) / (.206 - .092) * NR; rib = abs(np.sin(np.pi * np.clip(f, 0, NR))) ** .75 if 0 < f < NR else 0
        r = r - .004 + .0075 * rib; r = np.minimum(r, np.where(w(np.minimum(top, 9))(q) < 1, w(np.where(top > 1, 9, top))(q) - .004, 9)); x, y = np.interp(z, zs, c[:, 0]), np.interp(z, zs, c[:, 1]); V.append(np.c_[x + r * np.cos(a), y + r * np.sin(a), np.full(na, z)])
    n = len(zz); V = np.concatenate(V + [[[*V[0][:, :2].mean(0), zz[0]]], [[*V[-1][:, :2].mean(0), zz[-1]]]]); f = []
    for i in range(n - 1):
        for j in range(na): k = (j + 1) % na; A, B, C_, D_ = i * na + j, i * na + k, (i + 1) * na + k, (i + 1) * na + j; f += [(A, B, C_), (A, C_, D_)] if (i + j) % 2 else [(A, B, D_), (B, C_, D_)]
    f += [(n * na, (j + 1) % na, j) for j in range(na)] + [(n * na + 1, (n - 1) * na + j, (n - 1) * na + (j + 1) % na) for j in range(na)]
    me = bpy.data.meshes.new(name); me.from_pydata(V.tolist(), [], f); me.update(); me.shade_smooth(); return me
if __name__ == "__main__":
    F = field(); e = lambda per: np.unique(np.r_[Z0, .080, .092 + (.206 - .092) * np.arange(0, NR * per + 1) / (NR * per), .213, Z1].round(5))
    bpy.ops.wm.open_mainfile(filepath="/tmp/a/tp/low.blend"); L = pickle.load(open("/tmp/a/tp/low.pkl", "rb")); o = bpy.data.objects[L["shaft.L_0"]["ob"]]; o.data = make("gl", 26, e(4), F, 1); print("light", len(o.data.polygons)); bpy.ops.wm.save_as_mainfile(filepath="/tmp/a/tp/low.blend")
    bpy.ops.wm.open_mainfile(filepath="/tmp/a/tp/high.blend"); H = pickle.load(open("/tmp/a/tp/high_parts2.pkl", "rb")); o = bpy.data.objects[H["shaft.L"][0]]; m = o.data.materials[0]; o.modifiers.clear(); o.matrix_world.identity(); o.data = make("gh", 200, np.linspace(Z0, Z1, 260), F, 1); o.data.materials.append(m); print("fine", len(o.data.polygons)); bpy.ops.wm.save_as_mainfile(filepath="/tmp/a/tp/high.blend")
