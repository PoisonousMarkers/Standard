"""Lays Tripo's figure over the standing source figure and saves it light enough to work with: /tmp/a/tripo/body.npz (points, triangles, uv, nearest source part)."""
import sys, pickle, time
sys.path.insert(0, "/tmp/a/src")
import bpy, bmesh, numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree
t0 = time.time()
bpy.ops.wm.open_mainfile(filepath="/tmp/a/tp/tpose.blend")
D = pickle.load(open("/tmp/a/tp/tpose.pkl", "rb"))
V, T, part, mat = [], [], [], []
names = list(D["parts"]); mats = []
n = 0
for i, k in enumerate(names):
    for on in D["parts"][k]:
        o = bpy.data.objects[on]; me = o.data; me.calc_loop_triangles()
        c = np.empty(len(me.vertices) * 3); me.vertices.foreach_get("co", c); M = np.array(o.matrix_world)
        t = np.empty(len(me.loop_triangles) * 3, np.int32); me.loop_triangles.foreach_get("vertices", t); t = t.reshape(-1, 3)
        ms = o.data.materials[0].name.split(".")[0] if o.data.materials else "none"
        if ms not in mats: mats.append(ms)
        V.append(c.reshape(-1, 3) @ M[:3, :3].T + M[:3, 3]); T.append(t + n); n += len(me.vertices)
        part += [i] * len(t); mat += [mats.index(ms)] * len(t)
V, T, part, mat = np.concatenate(V), np.concatenate(T), np.array(part), np.array(mat)
np.savez("/tmp/a/tp/src.npz", V=V, T=T, part=part, mat=mat, names=np.array(names), mats=np.array(mats))
print("source", len(V), len(T), names, mats, round(time.time() - t0), flush=True)
