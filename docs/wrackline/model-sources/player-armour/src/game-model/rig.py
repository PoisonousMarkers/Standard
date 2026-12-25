"""rig: the player's joints, how the standing source figure goes onto them, weights, and the skinned game file.

Source space: Blender metres, z up, faces -y, wearer's left +x (tpose.blend). Game space: +y up, front -z, right +x.
Game places are kept as Blender (x, y, z) = (-X, Z, Y), so that the same mesh tools work on both."""
import json
import math
import pickle
import struct

import bpy  # noqa: F401 (brings mathutils)
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

D = pickle.load(open("/tmp/a/tp/tpose.pkl", "rb"))
SRC = D["J"]                                   # joints of the figure as it stands in tpose.blend
SOLE, TOP = -.0038397, 1.8222226
R = (TOP - SOLE) / 1.80                        # the game's player is 1.80 m tall, helmet included
OY = .008                                      # the game's joints lie in one plane; the figure's scatter round it
base = lambda p: (np.asarray(p, float) + [0, OY, -SOLE]) / R  # noqa: E731
g2b = lambda q: np.stack([-np.asarray(q, float)[..., 0], np.asarray(q, float)[..., 2], np.asarray(q, float)[..., 1]], -1)  # noqa: E731
b2g = g2b                                      # its own inverse up to order: (-x, z, y)
_f = json.load(open("/mnt/project-files/art/wrackline/model-needs/player.json"))
PAR = {j["name"]: j["parent"] for j in _f["joints"]}
POS = {j["name"]: g2b(j["at"]) for j in _f["joints"]}
unit = lambda v: np.asarray(v, float) / np.linalg.norm(v)  # noqa: E731


def turn(a, b):
    """Shortest turn from direction a to b."""
    a, b = unit(a), unit(b)
    v, c = np.cross(a, b), a @ b
    K = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
    return np.eye(3) + K + K @ K / (1 + c)


FN = {1: "thumb", 2: "index", 3: "grip", 4: "ring", 5: "little"}
X = {}                                         # game joint -> (matrix, shift): source point to its place in the game's rest pose
I = np.eye(3)


def put(names, M, src, dst):
    for n in names.split():
        X[n] = (M / R, np.asarray(dst) - M @ np.asarray(src) / R)


for n in "root pelvis spine spine2 chest neck head pack back hose hip_R pouch_L pouch_R clav_L clav_R".split():
    X[n] = (I / R, base((0, 0, 0)))
for s, sg in (("L", 1), ("R", -1)):
    S_ = lambda k: SRC[k + "." + s]  # noqa: E731
    a, e, w = S_("upperarm01"), S_("lowerarm01"), S_("wrist")
    A, E, W_ = POS["arm_" + s], POS["fore_" + s], POS["hand_" + s]
    put(f"arm_{s} arm_twist_{s} elbow_{s}", turn(e - a, E - A), a, A)
    put(f"fore_{s} fore_twist_{s}", turn(w - e, W_ - E), e, E)
    k = sum(S_(f"finger{i}-1") for i in (2, 3, 4, 5)) / 4
    M = turn(k - w, W_ - E)
    put(f"hand_{s}", M, w, W_)
    X[f"hand_{s}"] = (X[f"hand_{s}"][0], X[f"hand_{s}"][1] + unit(W_ - E) * D.get("hand_out", 0.0))
    for i, n in FN.items():
        for j in (1, 2, 3):
            X[f"{n}{j}_{s}"] = X[f"hand_{s}"]
            PAR[f"{n}{j}_{s}"] = f"{n}{j - 1}_{s}" if j > 1 else f"hand_{s}"
            POS[f"{n}{j}_{s}"] = X[f"hand_{s}"][0] @ S_(f"finger{i}-{j}") + X[f"hand_{s}"][1]
    h, k, f = S_("upperleg01"), S_("lowerleg01"), S_("foot")
    H, K_ = POS["thigh_" + s], POS["shin_" + s]
    F_ = base(f) * [0, 0, 1] + POS["foot_" + s] * [1, 1, 0]
    put(f"thigh_{s} thigh_twist_{s} knee_{s}", turn(k - h, K_ - H), h, H)
    put(f"shin_{s}", turn(f - k, F_ - K_), k, K_)
    c, q = math.cos(math.radians(-sg * 3)), math.sin(math.radians(-sg * 3))
    put(f"foot_{s} toe_{s}", np.array([[c, -q, 0], [q, c, 0], [0, 0, 1.0]]), f, F_)
# plates that slide on a joint of their own: name -> (parent, place, what the game must do)
PLATES = []


def plate(name, parent, at, like, follows, against, share, **k):
    PAR[name], POS[name] = parent, np.asarray(at, float)
    m = [X[q] for q in like]
    X[name] = m[0]
    PLATES.append(dict(joint=name, follows=follows, against=against, share=share, **k))


def half(a, b, src, dst):
    """Transform half way between two joints' own ones, keeping src on dst."""
    from mathutils import Matrix
    qa, qb = (Matrix((X[n][0] * R).tolist()).to_quaternion() for n in (a, b))
    M = np.array(qa.slerp(qb, .5).to_matrix())
    return M / R, np.asarray(dst) - M @ np.asarray(src) / R


for s in "LR":
    plate(f"plate_shoulder_{s}", f"clav_{s}", POS[f"arm_{s}"], [f"clav_{s}"], f"arm_{s}", f"clav_{s}", .5, twist=False)
    X[f"plate_shoulder_{s}"] = half(f"clav_{s}", f"arm_{s}", SRC["upperarm01." + s], POS[f"arm_{s}"])
    plate(f"plate_hip_{s}", "pelvis", POS[f"thigh_{s}"], ["pelvis"], f"thigh_{s}", "pelvis", .72, twist=False)
    X[f"plate_hip_{s}"] = half("pelvis", f"thigh_{s}", SRC["upperleg01." + s], POS[f"thigh_{s}"])
for _p in PLATES:                                # sliding out as they turn (game axes: the left is -x); numbers from platefit.py
    _o = -1 if _p["joint"].endswith("_L") else 1
    if "hip" in _p["joint"]: _p.update(share=.87, slide=[_o * .024, 0, 0], slideAt=70)
    else: _p.update(share=.92, most=88, slide=[0, .012, 0], slideAt=70)
    import os as _os
    if "shoulder" in _p["joint"] and _os.environ.get("SHO"): _p.update(json.loads(_os.environ["SHO"]))
ORDER = []


def _walk(j):
    ORDER.append(j)
    for k, p in PAR.items():
        if p == j:
            _walk(k)


_walk("root")
IX = {n: i for i, n in enumerate(ORDER)}

# ------------------------------------------------------------------------------------------------ weights
MAP = {"root": "pelvis", "spine05": "pelvis", "spine04": "spine", "spine03": "spine", "spine02": "spine2", "spine01": "chest", "neck01": "neck", "neck02": "neck", "neck03": "neck", "head": "head"}
for s in "LR":
    MAP.update({f"pelvis.{s}": "pelvis", f"upperleg01.{s}": f"thigh_twist_{s}", f"upperleg02.{s}": f"thigh_{s}", f"lowerleg01.{s}": f"shin_{s}", f"lowerleg02.{s}": f"shin_{s}", f"foot.{s}": f"foot_{s}",
                f"clavicle.{s}": f"clav_{s}", f"shoulder01.{s}": f"clav_{s}", f"upperarm01.{s}": f"arm_twist_{s}", f"upperarm02.{s}": f"arm_{s}", f"lowerarm01.{s}": f"fore_{s}", f"lowerarm02.{s}": f"fore_twist_{s}",
                f"wrist.{s}": f"hand_{s}", f"breast.{s}": "chest"})
    for i, n in FN.items():
        for j in (1, 2, 3):
            MAP[f"finger{i}-{j}.{s}"] = f"{n}{j}_{s}"
        MAP[f"metacarpal{i - 1}.{s}"] = f"hand_{s}"


def body_weights(h):
    """MakeHuman's weights on the game's joints, elbow and knee helpers taking the middle of the bend."""
    W = np.zeros((len(h.v), len(ORDER)), np.float32)
    for i, n in enumerate(h.order):
        g = MAP.get(n)
        if g is None:
            g = f"toe_{n[-1]}" if n.startswith("toe") else "head"
        W[:, IX[g]] += h.W[:, i]
    for s in "LR":
        for a, b, m in ((f"arm_{s}", f"fore_{s}", f"elbow_{s}"), (f"thigh_{s}", f"shin_{s}", f"knee_{s}")):
            k = np.minimum(W[:, IX[a]], W[:, IX[b]])
            W[:, IX[a]] -= k
            W[:, IX[b]] -= k
            W[:, IX[m]] += 2 * k
    return W


def four(W, least=.02):
    """At most four joints a point, none below `least`, sum one."""
    k = np.argsort(-W, 1)[:, :4]
    w = np.take_along_axis(W, k, 1)
    w = np.where(w < least, 0, w)
    w /= w.sum(1, keepdims=True)
    return np.where(w > 0, k, 0), w


def from_body(P, v, faces, W):
    """Weights for points P from the nearest place on the skin v."""
    t = BVHTree.FromPolygons([Vector(q) for q in v], faces)
    out = np.zeros((len(P), W.shape[1]), np.float32)
    for i, p in enumerate(P):
        q, _, f, _ = t.find_nearest(Vector(p))
        ids = faces[f]
        d = np.linalg.norm(v[ids] - np.array(q), axis=1)
        w = 1 / np.maximum(d, 1e-5) ** 2
        out[i] = (W[ids] * (w / w.sum())[:, None]).sum(0)
    return out


def stand(P, W):
    """Source points onto the game's rest pose."""
    A = np.stack([X[n][0] for n in ORDER])
    t = np.stack([X[n][1] for n in ORDER])
    return np.einsum("vb,bij,vj->vi", W, A, P, optimize=True) + W @ t


# ------------------------------------------------------------------------------------------------ poses, as the game does them
def rx(ax, d):
    ax, t = unit(ax), math.radians(d)
    K = np.array([[0, -ax[2], ax[1]], [ax[2], 0, -ax[0]], [-ax[1], ax[0], 0]])
    return np.eye(3) + math.sin(t) * K + (1 - math.cos(t)) * K @ K


def quat(M):
    from mathutils import Matrix
    return Matrix(np.asarray(M).tolist()).to_quaternion()


def noroll(M, axis):
    """Turn M without its roll about the bone's own axis."""
    return turn(axis, M @ axis)


def pose(turns, shift=(0, 0, 0), plates=None):
    """turns: {joint: 3x3 in rest axes, on top of its parent}. Returns {joint: (rotation, shift)} on rest points; helpers follow by themselves."""
    from mathutils import Quaternion
    T = dict(turns)
    one = Quaternion()
    for s in "LR":
        up = POS[f"fore_{s}"] - POS[f"arm_{s}"]
        lo = POS[f"hand_{s}"] - POS[f"fore_{s}"]
        th = POS[f"shin_{s}"] - POS[f"thigh_{s}"]
        if f"arm_{s}" in T:
            T.setdefault(f"arm_twist_{s}", T[f"arm_{s}"].T @ noroll(T[f"arm_{s}"], unit(up)))
        if f"thigh_{s}" in T:
            T.setdefault(f"thigh_twist_{s}", T[f"thigh_{s}"].T @ noroll(T[f"thigh_{s}"], unit(th)))
        if f"fore_{s}" in T:
            T[f"elbow_{s}"] = np.array(one.slerp(quat(T[f"fore_{s}"]), .5).to_matrix())
        if f"shin_{s}" in T:
            T[f"knee_{s}"] = np.array(one.slerp(quat(T[f"shin_{s}"]), .5).to_matrix())
        if f"hand_{s}" in T:
            q = quat(T[f"hand_{s}"])
            ax = unit(lo)
            a = 2 * math.atan2(Vector((q.x, q.y, q.z)).dot(Vector(ax)), q.w)
            a = (a + math.pi) % (2 * math.pi) - math.pi
            T.setdefault(f"fore_twist_{s}", rx(ax, math.degrees(a) * .6))
    for p in PLATES:
        f, a = p["follows"], p["against"]
        if f in T:                               # parent is `against`
            M = T[f]
            if not p.get("twist", True):
                c = {"arm": "fore", "thigh": "shin"}[f.split("_")[0]] + f[-2:]
                M = noroll(M, unit(POS[c] - POS[f]))
            q = one.slerp(quat(M), p["share"])
            if q.angle > math.radians(p.get("most", 180)):
                q = Quaternion(q.axis, math.radians(p["most"]))
            T[p["joint"]] = np.array(q.to_matrix())
    out = {}
    sl = {p["joint"]: p for p in PLATES if p.get("slide")}
    for n in ORDER:
        M0, t0 = out[PAR[n]] if PAR[n] else (np.eye(3), np.asarray(shift, float))
        M = M0 @ T.get(n, np.eye(3))
        j = M0 @ POS[n] + t0
        if n in sl:
            p = sl[n]
            an = min(1, math.degrees(quat(T.get(p["follows"], np.eye(3))).angle) / p["slideAt"])
            j = j + M0 @ g2b(p["slide"]) * an
        out[n] = (M, j - M @ POS[n])
    return out


def skin(P, W, po):
    A = np.stack([po[n][0] for n in ORDER])
    t = np.stack([po[n][1] for n in ORDER])
    return np.einsum("vb,bij,vj->vi", W, A, P, optimize=True) + W @ t


# ------------------------------------------------------------------------------------------------ game file
def write(path, pieces, mats, pics=None, name="wracker"):
    """pieces: [(name, object whose mesh stands in the rest pose, (index, weight) per point, material key)]; mats: {key: gltf material}. pics: {name: jpeg bytes}"""
    js = dict(asset=dict(version="2.0", generator="wrackline player rig"), scene=0, nodes=[], meshes=[], accessors=[], bufferViews=[], materials=list(mats.values()))
    mi = {k: i for i, k in enumerate(mats)}
    blob = bytearray()
    kids = {n: [IX[k] for k in ORDER if PAR[k] == n] for n in ORDER}
    for n in ORDER:
        d = b2g(POS[n]) - (b2g(POS[PAR[n]]) if PAR[n] else 0)
        js["nodes"].append(dict(name=n, translation=[round(float(v), 6) for v in d], **({"children": kids[n]} if kids[n] else {})))

    def acc(a, kind, comp, target=None, box=False, norm=False):
        while len(blob) % 4:
            blob.append(0)
        d = a.tobytes()
        js["bufferViews"].append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(d), **({"target": target} if target else {})})
        blob.extend(d)
        js["accessors"].append({"bufferView": len(js["bufferViews"]) - 1, "componentType": comp, "count": len(a), "type": kind, **({"min": a.min(0).tolist(), "max": a.max(0).tolist()} if box else {})})
        return len(js["accessors"]) - 1
    ibm = np.tile(np.eye(4, dtype=np.float32), (len(ORDER), 1, 1))
    for i, n in enumerate(ORDER):
        ibm[i, 3, :3] = -np.round(b2g(POS[n]), 6)
    js["skins"] = [dict(name="wracker_rig", joints=list(range(len(ORDER))), inverseBindMatrices=acc(ibm.reshape(-1, 16), "MAT4", 5126))]
    if pics:
        js["samplers"], js["images"], js["textures"] = [dict(magFilter=9729, minFilter=9987)], [], []
        for i, (k, data) in enumerate(pics.items()):
            while len(blob) % 4:
                blob.append(0)
            js["bufferViews"].append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data)})
            blob.extend(data)
            js["images"].append(dict(name=f"{name}_{k}", mimeType="image/jpeg", bufferView=len(js["bufferViews"]) - 1))
            js["textures"].append(dict(sampler=0, source=i))
    roots, total = [0], 0
    groups = {}
    merged = {}                                  # one draw per piece name and material
    for pn, ob, (ji, jw), key in pieces:
        me = ob.data
        n = len(me.loops)
        assert n == 3 * len(me.polygons), pn + " is not triangulated"
        co, no, uv, vi = np.empty(len(me.vertices) * 3, np.float32), np.empty(n * 3, np.float32), np.zeros(n * 2, np.float32), np.empty(n, np.int32)
        me.vertices.foreach_get("co", co)
        me.corner_normals.foreach_get("vector", no)
        if me.uv_layers:
            me.uv_layers[0].uv.foreach_get("vector", uv)
        me.loops.foreach_get("vertex_index", vi)
        t = uv.reshape(-1, 2).copy()
        t[:, 1] = 1 - t[:, 1]
        rows = np.hstack([b2g(co.reshape(-1, 3)[vi]), b2g(no.reshape(-1, 3)), t, ji[vi], jw[vi]]).astype(np.float32)
        _, first, ix = np.unique(np.round(rows, 5), axis=0, return_index=True, return_inverse=True)
        rows, tri = rows[first], ix.ravel().reshape(-1, 3)      # (-x, z, y) is a proper turn: triangles keep their side
        a, b, c = (rows[tri[:, i], :3] for i in range(3))
        tri = tri[np.linalg.norm(np.cross(b - a, c - a), axis=1) > 1e-12]
        total += len(tri)
        got = merged.setdefault((pn, key), [[], [], 0]); got[0].append(rows); got[1].append(tri + got[2]); got[2] += len(rows)
    for (pn, key), (rr, tt, _) in merged.items():
        rows, tri = np.concatenate(rr), np.concatenate(tt)
        w = np.round(rows[:, 12:16].astype(np.float64), 4)
        w[:, 0] += 1 - w.sum(1)
        tri = tri.astype(np.uint16 if len(rows) < 65536 else np.uint32)
        pr = dict(attributes=dict(POSITION=acc(rows[:, :3].copy(), "VEC3", 5126, 34962, True), NORMAL=acc(rows[:, 3:6].copy(), "VEC3", 5126, 34962), TEXCOORD_0=acc(rows[:, 6:8].copy(), "VEC2", 5126, 34962),
                                  JOINTS_0=acc(rows[:, 8:12].astype(np.uint8), "VEC4", 5121, 34962), WEIGHTS_0=acc(w.astype(np.float32), "VEC4", 5126, 34962)),
                  indices=acc(tri.ravel(), "SCALAR", 5123 if tri.dtype == np.uint16 else 5125, 34963), material=mi[key])
        groups.setdefault(pn, []).append(pr)
    for pn, prs in groups.items():
        js["meshes"].append(dict(name=pn, primitives=prs))
        js["nodes"].append(dict(name=pn, mesh=len(js["meshes"]) - 1, skin=0))
        roots.append(len(js["nodes"]) - 1)
    js["scenes"] = [dict(nodes=roots)]
    if any("extensions" in m for m in js["materials"]):
        js["extensionsUsed"] = ["KHR_materials_emissive_strength"]
    while len(blob) % 4:
        blob.append(0)
    js["buffers"] = [dict(byteLength=len(blob))]
    head = json.dumps(js, separators=(",", ":")).encode()
    head += b" " * (-len(head) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, 28 + len(head) + len(blob)) + struct.pack("<I4s", len(head), b"JSON") + head + struct.pack("<I4s", len(blob), b"BIN\0") + bytes(blob))
    print(path, total, "triangles", 28 + len(head) + len(blob), "bytes", {k: sum(js["accessors"][p["indices"]]["count"] // 3 for p in v) for k, v in groups.items()})
    return total
