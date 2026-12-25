"""Moves faces apart that lie in one another, before a mesh is written: `settle(mesh)`, called by kit.Mesh.write.

Two pieces drawn with a face in the same plane flicker. Of the two the smaller face comes forward, or the one that is not the ground, by a few millimetres, and the corners
that it shares with the rest of its piece go with it, so that nothing opens. One that was well behind goes back instead. What is round, or
runs out thin like a drift or its hem, is left alone: `Mesh.heap` sees to that itself. What is left is for layers_check.py to tell.  (NumPy, SciPy)
"""
import json, struct, sys
from types import SimpleNamespace
import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
import layers_check as L

GROUND = ("floor", "floor_in", "silt", "seal")               # stays where it is: what lies on it was put there by its height. Of seal: the dark bottom of a drain
SURE = 1.25                                                 # times the limit of layers_check.py


def together(n, keys):
    """Numbers of the groups of n things that share a key; keys: [(thing, key)] as two arrays."""
    who, k = keys; k = np.unique(k, return_inverse=True)[1].ravel(); m = n + k.max() + 1
    return connected_components(coo_matrix((np.ones(len(k)), (who, n + k)), shape=(m, m)), directed=False)[1][:n]


def number(a): v = np.ascontiguousarray(a).view(np.dtype((np.void, a.dtype.itemsize * a.shape[1]))).ravel(); return np.unique(v, return_inverse=True)[1].ravel()


def lift(s, place, step=.004, rounds=9):
    """The hem of a drift comes up in one piece until it lies clear of all that it covers: lanes of a floor, rails, bars. Its own heap it may meet."""
    if "rim" not in s.names: return 0
    rim = s.mat == s.names.index("rim"); ids = np.flatnonzero(rim); piece = np.full(len(s.P), -1); piece[ids] = together(len(ids), (np.repeat(np.arange(len(ids)), 3), place[ids].ravel()))
    other = ~np.isin(s.mat, [i for i, m in enumerate(s.names) if m in L.THIN]) & (s.n[:, 1] > .9); lo, hi = s.P.min(1), s.P.max(1); up = np.zeros(piece.max() + 1); moved = set()
    # what could come near any of them on the way up
    box = lambda k: (lo[k] - (.02, step * (rounds + 1), .02), hi[k] + (.02, step * (rounds + 1), .02)); pairs = []; flat = np.flatnonzero(other & s.use)
    for t in ids[s.use[ids]]: a, b = box(t); k = flat[(lo[flat] < b).all(1) & (hi[flat] > a).all(1)]; pairs.append(np.c_[np.full(len(k), t), k])
    pr = np.concatenate(pairs) if pairs else np.zeros((0, 2), int)
    for _ in range(rounds):
        if not len(pr): break
        s.d = (s.n * s.P[:, 0]).sum(1); A, B, area, *_ = L.covered(s, pr, np.full(len(pr), L.NEAR)); r = np.where(rim[A], A, B); much = np.bincount(piece[r], area, len(up)); go = much > .004
        if not go.any(): break
        up[:] = np.where(go, step, 0); moved |= set(np.flatnonzero(go)); s.P[ids, :, 1] += up[piece[ids]][:, None]; pr = pr[go[piece[pr[:, 0]]]]
    return len(moved)


def settle(mesh, rounds=6):
    keys = list(mesh.parts); s = L.Scene(); s.owner.append("site"); parts = []
    for i, k in enumerate(keys):
        P, N, U, I = mesh.parts[k]; p, u, t = np.vstack(P), np.vstack(U), np.concatenate(I).reshape(-1, 3); mesh.parts[k] = [p], [np.vstack(N)], [u], [t.reshape(-1)]; parts.append((p, t))
        if k[2] not in s.names: s.names.append(k[2])
        s.P.append(p[t]); s.U.append(u[t]); s.mat.append(np.full(len(t), s.names.index(k[2]))); s.near.append(np.full(len(t), k[3])); s.who.append(np.zeros(len(t), int))
    if not keys: return 0
    s.P = np.concatenate(s.P); k = L.FARTHER if np.abs(s.P).max() > 500 else 1.0; s.P = s.P / k; most = L.FAR if k == 1 else L.AWAY / k      # a horizon: coarser, as layers_check.py has it
    s.done(); n = len(s.P); moved = 0; whole = k
    place = number(np.round(s.P.reshape(-1, 3) * 5000).astype(np.int64)).reshape(-1, 3); way = number(np.round(s.n * 60).astype(np.int64))
    patch = together(n, (np.repeat(np.arange(n), 3), (place * (way.max() + 1) + way[:, None]).ravel() * len(s.names) + np.repeat(s.mat, 3))); size = np.bincount(patch, s.area)
    # round things: a neighbour at the same corner that looks a little another way
    o = np.argsort(place.ravel(), kind="stable"); tri, at = o // 3, place.ravel()[o]; bent = np.zeros(patch.max() + 1, bool)
    for step in (1, 2, 3, 4, 5):
        a, b = tri[:-step], tri[step:]; k = at[:-step] == at[step:]; a, b = a[k], b[k]; c = (s.n[a] * s.n[b]).sum(1); k = (c < np.cos(np.radians(.6))) & (c > np.cos(np.radians(12))) & (s.mat[a] == s.mat[b]) & s.use[a] & s.use[b]; bent[patch[a[k]]] = bent[patch[b[k]]] = True
    ground = np.zeros(patch.max() + 1, bool); ground[patch[(s.n[:, 1] > .99) & np.isin(s.mat, [i for i, m in enumerate(s.names) if m in GROUND])]] = True; ground &= size > 1.0
    pr = []
    for q, tile in L.in_tiles(s, 160000): q.number = np.flatnonzero(q.kept) if tile is not None else np.arange(n); found = L.pairs(q, most * SURE); pr.append(q.number[found])
    pr = np.unique(np.concatenate(pr), axis=0); pr = pr[(patch[pr[:, 0]] != patch[pr[:, 1]])]
    if "rim" in s.names: pr = pr[(s.mat[pr] != s.names.index("rim")).all(1)]      # hems move by themselves (lift), and must not push a drain's bottom up into its grate
    small = np.minimum(s.size[pr[:, 0]], s.size[pr[:, 1]]); limit = np.clip(L.NEAR + .0025 * small, L.NEAR, most); limit = np.where(s.near[pr].any(1), L.NEAR, limit); limit = np.where(s.n[pr[:, 0], 1] > .9, L.NEAR / 2, limit)
    for _ in range(rounds):
        if not len(pr): break
        s.d = (s.n * s.P[:, 0]).sum(1); A, B, area, gap, mid = L.covered(s, pr, limit * 1.02); k = area > 2e-4
        if not k.any(): break
        A, B, mid, lim = A[k], B[k], mid[k], limit[k]; area = area[k]
        a, b = patch[A], patch[B]; first = np.where(ground[a] != ground[b], ground[b], np.where(bent[a] != bent[b], bent[b], (size[a] < size[b]) | ((size[a] == size[b]) & (a < b)))); out, base, t, u = np.where(first, a, b), np.where(first, b, a), np.where(first, A, B), np.where(first, B, A)
        # places of one pair of patches: only those that add up to something
        pair = out.astype(np.int64) * (patch.max() + 1) + base; _, g = np.unique(pair, return_inverse=True); ok = (np.bincount(g, area)[g] > .004) & ~bent[out]
        if not ok.any(): break
        out, base, t, u, mid, lim, area = (v[ok] for v in (out, base, t, u, mid, lim, area)); high = np.where(first[ok], ((mid - s.P[u, 0]) * s.n[u]).sum(1), -((mid - s.P[t, 0]) * s.n[t]).sum(1))
        want = lim * SURE; front = np.zeros(patch.max() + 1); back = front.copy(); fore = high > -.0008; np.maximum.at(front, out[fore], (want - high)[fore]); np.maximum.at(back, out[~fore], (want + high)[~fore]); go = np.where(front > 0, front, -back)
        go = np.clip(go, -most * 1.5, most * 1.5); who = np.flatnonzero(np.abs(go) > 1e-5); mine = np.isin(patch, who); shift = np.zeros((place.max() + 1, 3)); held = np.zeros(place.max() + 1, bool)
        shift_n = s.n * go[patch][:, None]
        for c in range(3): shift[place[mine, c]] = shift_n[mine]
        # what it lies on keeps its corners; the sides of the moved piece go with it
        stay = np.isin(patch, base) & ~mine
        rest = ~stay & ~mine; d = shift[place]; dot = np.abs((s.n[:, None] * d).sum(-1)); flat = (dot > .95 * np.linalg.norm(d, axis=-1)) & rest[:, None]; d[stay] = 0; d[flat] = 0; d[mine] = shift_n[mine][:, None]; s.P = s.P + d; moved += len(who)
    moved += lift(s, place)
    # back into the parts: corners that now go two ways become two
    i = 0; s.P = s.P * whole
    for k, (p, t) in zip(keys, parts):
        q = s.P[i:i + len(t)]; i += len(t); d = np.abs(q - p[t]).max(-1) > 1e-7
        if not d.any(): continue
        P, N, U, I = mesh.parts[k]; N, U = N[0], U[0]; c = t[d]; flat = np.c_[c, np.round((q - p[t])[d] * 1e6).astype(np.int64)]; u, first, inv = np.unique(flat, axis=0, return_index=True, return_inverse=True); t = t.copy(); t[d] = len(p) + inv.ravel()
        mesh.parts[k] = [np.vstack([p, q[d][first]])], [np.vstack([N, N[u[:, 0]]])], [np.vstack([U, U[u[:, 0]]])], [t.reshape(-1)]; mesh.counts[k] = len(mesh.parts[k][0][0])
    return moved


def model(path):
    """The same for a finished model, whoever made it: python settle.py prop_pump landmark_shore_drum ... Run it again when the model is made anew."""
    b = path.read_bytes(); n = struct.unpack("<I", b[12:16])[0]; j = json.loads(b[20:20 + n]); body = b[28 + n:]; views = [body[v.get("byteOffset", 0):v.get("byteOffset", 0) + v["byteLength"]] for v in j["bufferViews"]]
    acc = j["accessors"]; used = [a["bufferView"] for a in acc]; m = SimpleNamespace(parts={}, counts={}); prims = {}
    if len(set(used)) != len(used) or any("byteStride" in v or "target" in v and v["target"] == 0 for v in j["bufferViews"]): raise SystemExit(f"{path.name}: its pieces share a view")
    def read(i): a = acc[i]; return np.frombuffer(views[a["bufferView"]], L.TYPES[a["componentType"]], a["count"] * L.WIDE[a["type"]], a.get("byteOffset", 0)).reshape(a["count"], -1)
    for o in j["nodes"]:
        if "mesh" not in o or o.get("name", "").startswith("col_"): continue
        if set(o) & {"rotation", "scale", "matrix"}: raise SystemExit(f"{path.name}: {o['name']} is turned")
        for p in j["meshes"][o["mesh"]]["primitives"]:
            a = p["attributes"]; k = (len(prims), 0, j["materials"][p["material"]]["name"], False); prims[k] = p, np.array(o.get("translation", (0, 0, 0)), float); m.parts[k] = [read(a["POSITION"]).astype(float) + prims[k][1]], [read(a["NORMAL"]).astype(float)], [read(a["TEXCOORD_0"]).astype(float)], [read(p["indices"]).ravel().astype(int)]
    moved = settle(m)
    if not moved: return 0
    for k, (p, t) in prims.items():
        P, N, U, I = (np.concatenate(v) for v in m.parts[k]); a = p["attributes"]; wide = len(P) > 65535
        for i, v, kind in ((a["POSITION"], P - t, "<f4"), (a["NORMAL"], N, "<f4"), (a["TEXCOORD_0"], U, "<f4"), (p["indices"], I, "<u4" if wide else "<u2")):
            v = v.astype(kind); q = acc[i]; views[q["bufferView"]] = v.tobytes(); q["count"] = len(v); q["byteOffset"] = 0; q["componentType"] = {"<f4": 5126, "<u4": 5125, "<u2": 5123}[kind]
            if "min" in q: q["min"], q["max"] = np.atleast_2d(v.T).T.min(0).tolist(), np.atleast_2d(v.T).T.max(0).tolist()
    out = bytearray()
    for v, d in zip(j["bufferViews"], views): out += b"\0" * (-len(out) % 4); v["byteOffset"], v["byteLength"] = len(out), len(d); out += d
    out += b"\0" * (-len(out) % 4); j["buffers"][0]["byteLength"] = len(out); h = json.dumps(j, separators=(",", ":")).encode(); h += b" " * (-len(h) % 4)
    path.write_bytes(struct.pack("<III", 0x46546C67, 2, 28 + len(h) + len(out)) + struct.pack("<II", len(h), 0x4E4F534A) + h + struct.pack("<II", len(out), 0x004E4942) + out); return moved


if __name__ == "__main__":
    for name in sys.argv[1:]: print(f"{name}: {model(L.GAME / f'assets/models/env/{name}.glb')} pieces moved")
