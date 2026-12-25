"""python packfinal.py OUT.glb : the small pack on the joint `pack`, same skeleton as the player"""
import sys, io, pickle; sys.path.insert(0, "/tmp/a/src")
import bpy, numpy as np, rig, kit
from PIL import Image
bpy.ops.wm.open_mainfile(filepath="/tmp/a/tpk/lowuv.blend"); L = pickle.load(open("/tmp/a/tpk/low.pkl", "rb")); NRM = dict(np.load("/tmp/a/tpk/norm.npz")); X = rig.X["chest"]; pieces = []
for k, v in L.items():
    me = bpy.data.objects[v["ob"]].data; P = np.array([q.co for q in me.vertices]); P = P @ X[0].T + X[1]; me.vertices.foreach_set("co", P.astype(np.float32).ravel()); me.update(); n = NRM[k].astype(float) @ X[0].T if k in NRM else None
    if n is not None: n /= np.linalg.norm(n, axis=1, keepdims=True); me.polygons.foreach_set("use_smooth", np.ones(len(me.polygons), bool)); me.normals_split_custom_set(n.tolist())
    ji = np.zeros((len(P), 4), int); ji[:, 0] = rig.IX["pack"]; jw = np.zeros((len(P), 4)); jw[:, 0] = 1; pieces.append(("small_pack", bpy.data.objects[v["ob"]], (ji, jw), "light" if "_led" in k else "pack")); print(k, P.min(0).round(3), P.max(0).round(3))
S = dict(np.load("/tmp/a/tpk/pics_2048.npz")); M = S["hit"].astype(np.float32)
def half(a): h = a.shape[0] // 2; w = M.reshape(h, 2, h, 2); s = (a.astype(np.float32) * M[..., None]).reshape(h, 2, h, 2, 3).sum((1, 3)); n = w.sum((1, 3))[..., None]; return np.where(n > 0, s / np.maximum(n, 1), a.astype(np.float32).reshape(h, 2, h, 2, 3).mean((1, 3)))
S = {q: half(S[q]) for q in ("col", "orm", "nrm")}; n = S["nrm"] * 2 - 1; S["nrm"] = n / np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-6) * .5 + .5; srgb = lambda x: np.where(x <= .0031308, x * 12.92, 1.055 * np.maximum(x, 1e-9) ** (1 / 2.4) - .055)
def jpg(a, q): b = io.BytesIO(); Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8)).save(b, "JPEG", quality=q, subsampling=0); return b.getvalue()
blue = [*map(float, kit.lin("#4FB4FF")), 1]
mats = dict(pack=dict(name="small_pack", pbrMetallicRoughness=dict(baseColorTexture=dict(index=0), metallicRoughnessTexture=dict(index=1), metallicFactor=1, roughnessFactor=1), normalTexture=dict(index=2), occlusionTexture=dict(index=1)), light=dict(name="light", pbrMetallicRoughness=dict(baseColorFactor=blue, metallicFactor=0, roughnessFactor=.4), emissiveFactor=blue[:3]))
rig.write(sys.argv[1], pieces, mats, dict(colour=jpg(srgb(S["col"]), 93), orm=jpg(S["orm"], 90), normal=jpg(S["nrm"], 93)), name="small_pack")
