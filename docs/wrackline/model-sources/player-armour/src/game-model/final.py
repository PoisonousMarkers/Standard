"""Rigged game model from the light pieces and the baked sheet: python final.py OUT.glb SIZE"""
import sys, io, json, pickle
sys.path.insert(0, "/tmp/a/src")
import bpy, bmesh, numpy as np
import rig, kit
from PIL import Image
OUT, SIZE = sys.argv[1], int(sys.argv[2])
bpy.ops.wm.open_mainfile(filepath="/tmp/a/tp/lowuv.blend"); L = pickle.load(open("/tmp/a/tp/low.pkl", "rb"))
z = np.load("/tmp/a/tp/body.npz"); V, BW = z["V"], z["W"]; faces = pickle.load(open("/tmp/a/tp/faces.pkl", "rb")); IX = rig.IX
SWAP = np.array([IX.get(n[:-2] + {"L": "_R", "R": "_L"}.get(n[-1], ""), IX[n]) if n[-2:] in ("_L", "_R") else IX[n] for n in rig.ORDER])
RIG = {"shaft": "shin", "handplate": "hand", "uarm": "arm", "elbow": "elbow", "fore": "fore", "pad": "plate_shoulder", "hip": "plate_hip", "thigh": "thigh", "knee": "knee", "shin": "shin"}
GRP = dict(helmet="body_helmet", collar="body_torso", chest="body_torso", yoke="body_harness", carrier="body_harness", belt="body_harness", belly="body_torso", boot="body_boots", shaft="body_legs", handplate="body_hands", f="body_hands", uarm="body_arms", elbow="body_arms",
           fore="body_arms", pad="body_arms", hip="body_legs", thigh="body_legs", knee="body_legs", shin="body_legs", sarm="body_arms", sleg="body_legs", suit="body_suit", gloves="body_hands")
def arr(d, k, w, t=np.float64):
    a = np.empty(len(d) * w, np.float32 if t == np.float64 else t); d.foreach_get(k, a); return a.reshape(-1, w).astype(t) if w > 1 else a
def smooth(W, f, n, turns):
    from scipy.sparse import coo_matrix, diags
    e = np.concatenate([f[:, [0, 1]], f[:, [1, 2]], f[:, [2, 0]]]); G = coo_matrix((np.ones(len(e) * 2), (np.r_[e[:, 0], e[:, 1]], np.r_[e[:, 1], e[:, 0]])), (n, n)).tocsr(); G.data[:] = 1
    G = diags(1 / np.maximum(np.asarray(G.sum(1)).ravel(), 1)) @ G
    for _ in range(turns): W = .5 * W + .5 * (G @ W)
    return W
def weights(k, v, P, f):
    part = v["part"]; b, s = (part.split(".") + [""])[:2]; k0 = b.rstrip("0123456789") if b[0] != "f" or b == "fore" else "f"; W = np.zeros((len(P), len(rig.ORDER)))
    if k0 in ("suit", "gloves", "belly", "carrier", "sarm", "sleg"):
        W = smooth(rig.from_body(P, V, faces, BW), f, len(P), {"suit": 3, "gloves": 1}.get(k0, 4))
        if k0 in ("suit", "sleg", "sarm", "carrier"): W = under(P, W, f, k0)
        if k0 == "suit":                                         # inside the gaiter: as the gaiter
            t = np.clip((P[:, 2] - .125) / .11, 0, 1); t = t * t * (3 - 2 * t); G = np.zeros_like(W); G[:, IX["shin_L"]], G[:, IX["foot_L"]] = t, 1 - t; m = np.clip((.30 - P[:, 2]) / .05, 0, 1)[:, None]; W = W * (1 - m) + G * m
    elif k0 == "shaft":                                          # the gaiter: with the shin above, with the boot below
        t = np.clip((P[:, 2] - .125) / .11, 0, 1); t = t * t * (3 - 2 * t); W[:, IX["shin_" + s]], W[:, IX["foot_" + s]] = t, 1 - t
    elif k0 == "boot":
        t = np.clip(.5 - ((P[:, 1] + rig.OY) / rig.R + .120) / .02, 0, 1); W[:, IX["toe_" + s]], W[:, IX["foot_" + s]] = t, 1 - t
    else:
        j = {"helmet": "head", "collar": "chest", "chest": "chest", "yoke": "chest", "belt": "pelvis"}.get(k0) or (RIG[k0] + "_" + s if k0 in RIG else f"{rig.FN[int(b[1])]}{b[2]}_{s}")
        if k0 == "belt" and abs(P[:, 0].mean()) > .08 and P[:, 1].mean() < -.03: j = "pouch_L" if P[:, 0].mean() > 0 else "pouch_R"
        W[:, IX[j]] = 1
        if k0 == "elbow": W[:] = 0; W[:, IX["elbow_" + s]], W[:, IX["arm_" + s]], W[:, IX["fore_" + s]] = .5, .25, .25      # comes in with the bend, as the cloth does
    return GRP[k0], W
from scipy.spatial import cKDTree
def under(P, W, f, k0):
    """cloth right under the chest and back plates moves with them"""
    C = [];
    for k in L:
        if L[k]["part"] in ("chest", "yoke.L"):
            q = arr(bpy.data.objects[L[k]["ob"]].data.vertices, "co", 3); C.append(q)
            if L[k]["mirror"]: C.append(q * [-1, 1, 1])
    d, _ = cKDTree(np.concatenate(C)).query(P); t = np.clip((.065 - d) / .035, 0, 1); t = smooth(t[:, None], f, len(P), 6)
    T = np.zeros(W.shape[1]); T[IX["chest"]] = 1; return W * (1 - t) + T * t
NRM = dict(np.load("/tmp/a/tp/norm.npz")); AX = np.stack([rig.X[n][0] for n in rig.ORDER])
def facing(m_, W4, no):
    f_ = arr(m_.loops, "vertex_index", 1, np.int32); n = np.einsum("vb,bij->vij", W4, AX)[f_]; n = np.einsum("vij,vj->vi", n, no); n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    m_.polygons.foreach_set("use_smooth", np.ones(len(m_.polygons), bool)); m_.normals_split_custom_set(n.tolist())
from mathutils import Vector
from mathutils.bvhtree import BVHTree
SUIT = []; FIELD = {}; k0_ = lambda v: v['part'].split('.')[0]
def lift(k, P, f, clear):
    """a strap lies on the cloth: raise it wherever the cloth would come through"""
    if not SUIT:
        m = bpy.data.objects[L["suit"]["ob"]].data; q = arr(m.vertices, "co", 3); g_ = arr(m.loops, "vertex_index", 1, np.int32).reshape(-1, 3); SUIT.append((BVHTree.FromPolygons(np.concatenate([q, q * [-1, 1, 1]]).tolist(), np.concatenate([g_, g_[:, ::-1] + len(q)]).tolist()), q))
    if len(f) < 100 and L[k]["part"] in FIELD:                    # a buckle goes with its strap
        q, d = FIELD[L[k]["part"]]; j = cKDTree(q).query_ball_point(P.mean(0), .03); return P + (d[j].max(0) if False else d[j][np.linalg.norm(d[j], axis=1).argmax()] if j else 0)
    t = SUIT[0][0]; m = P[f].mean(1); fn_ = np.cross(P[f[:, 1]] - P[f[:, 0]], P[f[:, 2]] - P[f[:, 0]]); ar = np.linalg.norm(fn_, axis=1); fn_ /= np.maximum(ar[:, None], 1e-15); X_, N_, need = [], [], []
    a_, b_ = np.meshgrid(np.linspace(.05, .9, 5), np.linspace(.05, .9, 5)); w_ = np.stack([a_.ravel(), b_.ravel(), 1 - a_.ravel() - b_.ravel()], 1); w_ = w_[w_[:, 2] > 0]
    for i, tr in enumerate(f):
        if ar[i] < 4e-7: continue
        for c in w_ @ P[tr]:
            h = t.find_nearest(Vector(c))
            if h[0] is None or h[3] > .03: continue
            n = np.array(h[1]); sd = (c - np.array(h[0])) @ n
            if fn_[i] @ n > .45: X_.append(c); N_.append(n); need.append(clear - sd)
    if not X_: return P
    X_, N_, need = map(np.array, (X_, N_, need)); need = np.maximum(need, 0); tr = cKDTree(X_); out = P.copy(); d = np.zeros((len(P), 3))
    for i, p in enumerate(P):
        j = tr.query_ball_point(p, .016)
        if j: n = N_[j].mean(0); d[i] = need[j].max() * n / max(np.linalg.norm(n), 1e-9)
    d = smooth(d, f, len(P), 2); FIELD.setdefault(L[k]["part"], (P, d)); print("raised", k, "mm: most", round(np.linalg.norm(d, axis=1).max() * 1000, 1), "mean", round(np.linalg.norm(d, axis=1).mean() * 1000, 1)); return P + d
def mend(m_, cn):
    """corner light that points away from its own face goes back to the shape's"""
    fn_ = arr(m_.polygons, "normal", 3); a = arr(m_.loops, "vertex_index", 1, np.int32); b_ = (np.repeat(fn_, 3, 0) * cn).sum(1) < .12; cn = cn.copy(); cn[b_] = np.repeat(fn_, 3, 0)[b_]; return cn, int(b_.sum())
def rim(me, turns=2):
    """a face written off as unseen that faces the same way as a painted neighbour takes that neighbour's paint (no dark teeth along rims)"""
    f = arr(me.loops, "vertex_index", 1, np.int32).reshape(-1, 3); h = arr(me.attributes["hid"].data, "value", 1, bool).copy(); u = arr(me.uv_layers[0].uv, "vector", 2, np.float32).reshape(-1, 3, 2).copy(); n = arr(me.polygons, "normal", 3); E = {}; c = 0
    if not h.any() or h.all(): return 0
    for i, t in enumerate(f):
        for j in range(3): E.setdefault(tuple(sorted((int(t[j]), int(t[(j + 1) % 3])))), []).append((i, j))
    for _ in range(turns):
        new = {}
        for e, q in E.items():
            if len(q) != 2: continue
            for (i, a), (k, b) in (q, q[::-1]):
                if h[i] and not h[k]:
                    d = n[i] @ n[k]
                    if d > .55 and (i not in new or d > new[i][0]): new[i] = (d, a, k, b)
        for i, (d, a, k, b) in new.items():
            for z in (a, (a + 1) % 3): u[i, z] = u[k, list(f[k]).index(f[i, z])]
            m = (u[i, a] + u[i, (a + 1) % 3]) / 2; u[i, (a + 2) % 3] = m + .2 * (u[k, (b + 2) % 3] - m); h[i] = False; c += 1
    me.uv_layers[0].uv.foreach_set("vector", u.ravel()); return c
pieces = []; MENDED = 0; print("rim faces painted", sum(rim(bpy.data.objects[v["ob"]].data) for v in L.values() if v["part"] not in ("suit", "gloves")))
for k, v in L.items():
    o = bpy.data.objects[v["ob"]]; me = o.data; P = arr(me.vertices, "co", 3); f = arr(me.loops, "vertex_index", 1, np.int32).reshape(-1, 3); g, W = weights(k, v, P, f); mat = "light" if "_led" in k else "wracker"
    if k0_(v) in ("yoke", "sleg0", "sarm0", "carrier"): P = lift(k, P, f, {"yoke": .006, "carrier": .003}.get(k0_(v), .004)); me.vertices.foreach_set("co", P.astype(np.float32).ravel()); me.update()
    if v["part"] == "fore.L":                                    # slimmer on the inner side, where magazines pass
        a_, b_ = rig.SRC["lowerarm01.L"], rig.SRC["wrist.L"]; ax = rig.unit(b_ - a_); d_ = P - a_; l_ = d_ @ ax / np.linalg.norm(b_ - a_); r_ = d_ - np.outer(d_ @ ax, ax); rr = np.linalg.norm(r_, axis=1)
        up_ = rig.unit(np.array([0, 0, 1.]) - ax * ax[2]); fr_ = rig.unit(np.array([0, -1., 0]) + ax * ax[1]); g_ = np.arctan2(r_ @ fr_, r_ @ up_); w_ = np.clip(np.cos(g_ - np.radians(130)), 0, 1) * np.clip((l_ - .22) / .2, 0, 1) * np.clip((1.0 - l_) / .2, 0, 1); P = P - r_ / np.maximum(rr[:, None], 1e-6) * (w_ * .0075)[:, None]; me.vertices.foreach_set("co", P.astype(np.float32).ravel()); me.update()
    if k == "boot.L_22": P[:, 2] -= .008 * np.clip((.036 - P[:, 2]) / .006, 0, 1); me.vertices.foreach_set("co", P.astype(np.float32).ravel()); me.update()      # the upper stands in the sole, no slit
    if v["part"] == "suit":
        YK = np.concatenate([arr(bpy.data.objects[L[q]["ob"]].data.vertices, "co", 3) for q in L if L[q]["part"] == "yoke.L"])
        h = arr(me.attributes["hid"].data, "value", 1, bool); t = np.ones(len(P)); np.minimum.at(t, f[~h].ravel(), 0); t = np.minimum(t, smooth(t[:, None], f, len(P), 3)[:, 0] * 1.2); vn = arr(me.vertices, "normal", 3); vn[np.abs(P[:, 0]) < 1e-6, 0] = 0
        P = P - vn * np.maximum(np.maximum(t * .005, .008 * np.clip((.03 - cKDTree(YK).query(P)[0]) / .012, 0, 1)), .014 * np.clip((.235 - P[:, 2]) / .02, 0, 1))[:, None]; me.vertices.foreach_set("co", P.astype(np.float32).ravel()); me.update()
    if v["part"] in ("suit",):                                  # two halves, one closed piece
        a_ = me.attributes.new("cn", "FLOAT_VECTOR", "CORNER"); a_.data.foreach_set("vector", NRM[k].ravel()); bm = bmesh.new(); bm.from_mesh(me); lay = bm.verts.layers.int.new("src")
        for i, x in enumerate(bm.verts): x[lay] = i + 1
        d = bmesh.ops.duplicate(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:]); nv = [x for x in d["geom"] if isinstance(x, bmesh.types.BMVert)]; nf = [x for x in d["geom"] if isinstance(x, bmesh.types.BMFace)]
        for x in nv: x[lay] = -x[lay]; x.co.x = -x.co.x
        bmesh.ops.reverse_faces(bm, faces=nf); bmesh.ops.remove_doubles(bm, verts=[x for x in bm.verts if abs(x.co.x) < 1e-6], dist=2e-6)
        op = sum(1 for e in bm.edges if len(e.link_faces) != 2); nm = bpy.data.meshes.new(k + "_whole"); src = np.array([x[lay] for x in bm.verts]); bm.to_mesh(nm); bm.free(); me = nm; P = arr(me.vertices, "co", 3)
        W0 = W[np.abs(src) - 1]; mid = np.abs(P[:, 0]) < 1e-6; W = np.where((src < 0)[:, None], W0[:, SWAP], W0); W[mid] = (W0[mid] + W0[mid][:, SWAP]) / 2; print("suit open edges", op); cn = arr(me.attributes["cn"].data, "vector", 3); neg = src[arr(me.loops, "vertex_index", 1, np.int32)] < 0; fl = np.repeat(neg.reshape(-1, 3).any(1), 3); cn[fl, 0] *= -1; todo = [(me, P, W, k, cn)]
    elif v["mirror"]:
        mm = me.copy(); Q = P * [-1, 1, 1]; mm.vertices.foreach_set("co", Q.astype(np.float32).ravel()); f0 = arr(me.loops, "vertex_index", 1, np.int32).reshape(-1, 3); mm.flip_normals(); mm.update(); no = NRM.get(k); nq = None
        if no is not None:                                       # corners change places when a face is turned: find each by its point
            f1 = arr(mm.loops, "vertex_index", 1, np.int32).reshape(-1, 3); c3 = no.reshape(-1, 3, 3); nq = np.stack([c3[np.arange(len(f0)), (f0 == f1[:, i:i + 1]).argmax(1)] for i in range(3)], 1).reshape(-1, 3) * [-1, 1, 1]
        todo = [(me, P, W, k, no), (mm, Q, W[:, SWAP], k + "_R", nq)]
    else: todo = [(me, P, W, k, NRM.get(k))]
    for m_, p_, w_, nm, no_ in todo:
        ji, jw = rig.four(w_.astype(np.float32)); W4 = np.zeros_like(w_, dtype=np.float32); np.put_along_axis(W4, ji, jw.astype(np.float32), 1)
        m_.vertices.foreach_set("co", rig.stand(p_, W4).astype(np.float32).ravel()); m_.update()
        if no_ is not None: no_, c_ = mend(m_, np.asarray(no_, float)); MENDED += c_; facing(m_, W4, no_)
        ob = bpy.data.objects.new("G_" + nm, m_); pieces.append((g, ob, (ji, jw), mat))
print("corners mended", MENDED)
S = dict(np.load(f"/tmp/a/tp/pics_{SIZE}.npz"))
from scipy.ndimage import binary_dilation, distance_transform_edt
bad = binary_dilation(S["hit"] & (S["nrm"][..., 2] < .5), iterations=4); j_ = distance_transform_edt(bad | ~S["hit"], return_distances=False, return_indices=True); print("points that looked at a back, filled", int(bad.sum()))
for q in ("nrm", "orm", "col"): S[q][bad] = S[q][j_[0][bad], j_[1][bad]]
ao_ = S["orm"][..., 0].astype(np.float32); S["col"] = S["col"].astype(np.float32) * (.30 + .70 * np.clip((ao_ - .10) / .45, 0, 1))[..., None]      # slots and joints stay dark in any light
def slots(centres, hw, hh, part="chest"):
    """clean dark slots painted by their place on the body (game places: x across, z up)"""
    N = S["col"].shape[0]; M_, t_ = rig.X["chest"]; c = 0
    for k, v in L.items():
        if v["part"] != part: continue
        m = bpy.data.objects[v["ob"]].data; p = arr(m.vertices, "co", 3) @ M_.T + t_; f = arr(m.loops, "vertex_index", 1, np.int32).reshape(-1, 3); u = arr(m.uv_layers[0].uv, "vector", 2, np.float32).reshape(-1, 3, 2).astype(float); h = arr(m.attributes["hid"].data, "value", 1, bool); n = arr(m.polygons, "normal", 3)
        for i in np.nonzero(~h & (n[:, 1] < -.5))[0]:
            q = p[f[i]]
            if q[:, 0].min() > hw + .002 or q[:, 0].max() < -hw - .002 or q[:, 2].min() > max(centres) + hh + .002 or q[:, 2].max() < min(centres) - hh - .002 or abs(q[:, 0]).max() > .035: continue
            t = u[i] * N; t[:, 1] = N - t[:, 1]; x0, y0 = np.floor(t.min(0)).astype(int) - 1; x1, y1 = np.ceil(t.max(0)).astype(int) + 2; gx, gy = np.meshgrid(np.arange(x0, x1), np.arange(y0, y1)); T = np.stack([t[1] - t[0], t[2] - t[0]], 1)
            if abs(np.linalg.det(T)) < 1e-9: continue
            b = np.linalg.solve(T, np.stack([gx.ravel() + .5 - t[0, 0], gy.ravel() + .5 - t[0, 1]])); w = np.stack([1 - b.sum(0), b[0], b[1]], 1); ok = w.min(1) > -.03; P_ = w @ q; X_ = np.abs(P_[:, 0]); Z_ = np.abs(P_[:, 2:3] - np.array(centres)[None]).min(1)
            reg = ok & (X_ < hw + .0035) & (P_[:, 2] < max(centres) + hh + .0045) & (P_[:, 2] > min(centres) - hh - .0045); d = np.hypot(np.maximum(X_ - (hw - hh), 0), Z_) - hh; e = np.clip(.5 - d / .0006, 0, 1)[:, None]; yy, xx = gy.ravel()[reg], gx.ravel()[reg]; e = e[reg]
            S["col"][yy, xx] = np.array([.028, .030, .034]) * (1 - e) + .004 * e; S["orm"][yy, xx] = np.array([.95, .55, 0]) * (1 - e) + np.array([.25, .9, 0]) * e; S["nrm"][yy, xx] = (.5, .5, 1); c += int(reg.sum())
    print("slot points painted", c)
SLOTS = lambda: slots([1.2990, 1.2905, 1.2820, 1.2735, 1.2650], .0092, .0019)
from scipy.ndimage import gaussian_filter
rel = ao_ / np.maximum(gaussian_filter(ao_, 16), .05); k_ = np.clip((rel - .45) / .45, 0, 1)[..., None]; dark = S["col"].mean(2, keepdims=True) < .12; S["col"] = S["col"] * np.where(dark, .22 + .78 * k_, .55 + .45 * k_)      # narrow slots, most of all in the dark mask
SLOTS()
if len(sys.argv) > 3:                                            # computed larger, brought down: clean edges
    def half(a, m): h = a.shape[0] // 2; w = m.reshape(h, 2, h, 2); s = (a.astype(np.float32) * m[..., None]).reshape(h, 2, h, 2, 3).sum((1, 3)); n = w.sum((1, 3))[..., None]; return np.where(n > 0, s / np.maximum(n, 1), a.astype(np.float32).reshape(h, 2, h, 2, 3).mean((1, 3)))
    M_ = S["hit"].astype(np.float32); S = {q: half(S[q], M_) for q in ("col", "orm", "nrm")}; n = S["nrm"] * 2 - 1; S["nrm"] = n / np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-6) * .5 + .5
lum = S["col"].astype(np.float32).mean(2, keepdims=True); cloth = np.clip((S["orm"][..., 1:2].astype(np.float32) - .62) / .12, 0, 1) * np.clip((.09 - lum) / .03, 0, 1); S["col"] = S["col"].astype(np.float32) * (1 + .22 * cloth) + .005 * cloth   # the game has no cloth sheen: a little lighter instead
srgb = lambda x: np.where(x <= .0031308, x * 12.92, 1.055 * np.maximum(x, 1e-9) ** (1 / 2.4) - .055)
def jpg(a, q):
    b = io.BytesIO(); Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8)).save(b, "JPEG", quality=q, subsampling=0); return b.getvalue()
pics = dict(colour=jpg(srgb(S["col"].astype(np.float32)), 93), orm=jpg(S["orm"].astype(np.float32), 90), normal=jpg(S["nrm"].astype(np.float32), 93))
blue = [*map(float, kit.lin("#4FB4FF")), 1]
mats = dict(wracker=dict(name="wracker", pbrMetallicRoughness=dict(baseColorTexture=dict(index=0), metallicRoughnessTexture=dict(index=1), metallicFactor=1, roughnessFactor=1), normalTexture=dict(index=2), occlusionTexture=dict(index=1)),
            light=dict(name="light", pbrMetallicRoughness=dict(baseColorFactor=blue, metallicFactor=0, roughnessFactor=.4), emissiveFactor=blue[:3]))
rig.write(OUT, pieces, mats, pics)
json.dump(dict(space='metres, +Y up, front -Z, +X right', height=1.8, plates=rig.PLATES, joints=[dict(name=n, parent=rig.PAR[n], at=[round(float(x), 5) for x in rig.b2g(rig.POS[n])]) for n in rig.ORDER], pieces=sorted({p[0] for p in pieces})), open(OUT[:-4] + ".json", "w"), indent=1, default=lambda x: np.asarray(x).tolist())
