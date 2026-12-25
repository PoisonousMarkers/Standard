"""Finds surfaces that lie in one another and flicker: python layers_check.py [site ...] [--all] [--out FOLDER] [--jobs 2]. Exit 1 if there are any.

Two triangles count when they look the same way (within 1.5 degrees), lie closer than a limit, cover each other, are both to be seen, and
would not show the very same picture there. The limit is 3 mm for what is hidden beyond 60 m (parts `n...`) and small things, and grows
with the size of the piece to 6 mm: at 70 m, where a site's coarse version takes over, the depth buffer has steps of 3 mm (z * z * 0.6 um
at a near plane of 0.1 m). On level ground it is 1.5 mm, as nobody looks down on it from far: seen flat, 1 mm there is many along the
way of the eye. Between the land and what lies on it it is 25 mm, because the land gets coarser with distance; between
the things behind the edge of the map, some 300 m away, 60 mm and 1 m2. Overlaps are added up by place (2 m) and pair of materials; more than
0.02 m2 is a fault, or 0.4 m2 where a heap of sand or silt runs out on the ground. Props are looked at in their places against the site and one another, and once each by themselves.  (NumPy, SciPy)
"""
import argparse, json, struct, sys, time
from concurrent.futures import ProcessPoolExecutor
from functools import lru_cache
from pathlib import Path
import numpy as np

GAME = Path(__file__).resolve().parents[2]
SITES = {"causeway": (450, 75, 5), "marigold": (690, 215, 3), "pumphouse": (215, 290, 0), "ponds": (520, 385, -2), "cable-halls": (280, 520, -4), "keelyard": (660, 590, -6), "outfall": (430, 775, -8), "flats": (450, 450, 0)}
NEAR, FAR, LAND, AREA = .003, .0059, .025, .02             # m, m, m, m2; half of it on level ground
AWAY, FARTHER = .06, 20.0                                   # behind the edge of the map: the limit there, and how much smaller it is made for the search
COS = np.cos(np.radians(1.5))
CELL = .5
TYPES = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
WIDE = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}
THIN, CROSS = {"sand", "silt", "drift", "deep", "rim"}, .4       # heaps that run out thin cross the ground at a flat angle: a line, near which both are close for a hand's breadth
LOOSE = {"weed", "frond", "lamp", "cable"}                   # leaves lie on one another as they grew; glowing glass has a housing


def turn(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


@lru_cache(None)
def model(path):
    """Points (n, 3, 3), uvs (n, 3, 2), number of the material, near (bool), names of the materials."""
    b = Path(path).read_bytes(); n = struct.unpack("<I", b[12:16])[0]; j = json.loads(b[20:20 + n]); body = b[28 + n:]; names = []; P, U, M, N = [], [], [], []
    def read(i):
        a = j["accessors"][i]; v = j["bufferViews"][a["bufferView"]]; t, w = TYPES[a["componentType"]], WIDE[a["type"]]; o = v.get("byteOffset", 0) + a.get("byteOffset", 0); wide = w * np.dtype(t).itemsize; step = v.get("byteStride", wide)
        if step == wide: return np.frombuffer(body, t, a["count"] * w, o).reshape(-1, w)
        return np.lib.stride_tricks.as_strided(np.frombuffer(body, np.uint8, (a["count"] - 1) * step + wide, o), (a["count"], wide), (step, 1)).copy().view(t)
    def visit(i, R, t):
        o = j["nodes"][i]; name = o.get("name", "")
        if "matrix" in o: m = np.array(o["matrix"], float).reshape(4, 4).T; r, s = m[:3, :3], m[:3, 3]
        else: r = turn(o.get("rotation", (0, 0, 0, 1))) * np.array(o.get("scale", (1, 1, 1)), float); s = np.array(o.get("translation", (0, 0, 0)), float)
        R, t = R @ r, R @ s + t
        if "mesh" in o and not name.startswith("col_"):
            for p in j["meshes"][o["mesh"]]["primitives"]:
                a = p["attributes"]; q = read(a["POSITION"]).astype(float) @ R.T + t; k = read(p["indices"]).reshape(-1, 3).astype(int) if "indices" in p else np.arange(len(q)).reshape(-1, 3)
                what = j["materials"][p["material"]].get("name", "?") if "material" in p else "?"
                if what not in names: names.append(what)
                u = read(a["TEXCOORD_0"]).astype(float) if "TEXCOORD_0" in a else np.zeros((len(q), 2))
                if np.linalg.det(R) < 0: k = k[:, ::-1]
                P.append(q[k]), U.append(u[k]), M.append(np.full(len(k), names.index(what))), N.append(np.full(len(k), name.startswith("n") and path.name.startswith("site_") and "_" in name))
        for c in o.get("children", ()): visit(c, R, t)
    for i in j["scenes"][j.get("scene", 0)]["nodes"] if "scenes" in j else range(len(j["nodes"])): visit(i, np.eye(3), np.zeros(3))
    return np.concatenate(P), np.concatenate(U), np.concatenate(M), np.concatenate(N), names


class Scene:
    """Triangles of a site and of what stands in it: P, U, mat, near, who (0 the site, 1.. props)."""
    def __init__(s):
        s.P, s.U, s.mat, s.near, s.who, s.names, s.owner = [], [], [], [], [], [], []

    def add(s, path, at=(0, 0, 0), yaw=0.0):
        P, U, M, N, names = model(path); a = np.radians(yaw); R = np.array([[np.cos(a), 0, np.sin(a)], [0, 1, 0], [-np.sin(a), 0, np.cos(a)]])
        for n in names:
            if n not in s.names: s.names.append(n)
        s.P.append(P @ R.T + at); s.U.append(U); s.mat.append(np.array([s.names.index(n) for n in names])[M]); s.near.append(N); s.who.append(np.full(len(P), len(s.owner))); s.owner.append(path.stem)

    def part(s, k):
        q = Scene(); q.names, q.owner = s.names, s.owner
        for v, a in vars(s).items():
            if isinstance(a, np.ndarray): setattr(q, v, a[k])
        return q

    def done(s, least=2e-4):
        for k in ("P", "U", "mat", "near", "who"):
            if isinstance(getattr(s, k), list): setattr(s, k, np.concatenate(getattr(s, k)))
        c = np.cross(s.P[:, 1] - s.P[:, 0], s.P[:, 2] - s.P[:, 0]); s.area = np.linalg.norm(c, axis=1) / 2; s.n = c / np.maximum(2 * s.area, 1e-12)[:, None]; s.d = (s.n * s.P[:, 0]).sum(1)
        s.loose = np.array([n in LOOSE for n in s.names])[s.mat]; s.use = (s.area > least) & ~s.loose
        s.lo, s.hi = s.P.min(1), s.P.max(1); s.size = np.linalg.norm(s.P.max(1) - s.P.min(1), axis=1); return s


def spread(P, ids, step):
    """Points on the triangles `ids`, no farther than `step` apart: numbers of triangles, points."""
    Q, own, out_i, out_p = P[ids], ids, [], []; side = lambda q: np.linalg.norm(q - np.roll(q, -1, 1), axis=2)
    while len(Q):                                            # long ones in halves, or a strip along the whole map would take millions
        e = side(Q); long = e.max(1) > 12 * step
        out_i.append(own[~long]), out_p.append(Q[~long]); Q, own, e = Q[long], own[long], e[long]
        if not len(Q): break
        k = e.argmax(1); r = np.arange(len(Q)); a, b, c = Q[r, k], Q[r, (k + 1) % 3], Q[r, (k + 2) % 3]; m = (a + b) / 2; Q = np.concatenate([np.stack([a, m, c], 1), np.stack([m, b, c], 1)]); own = np.r_[own, own]
    Q, own = np.concatenate(out_p), np.concatenate(out_i); k = np.maximum(1, np.ceil(side(Q).max(1) / step)).astype(int) if len(Q) else np.zeros(0, int); out_i, out_p = [], []
    for n in np.unique(k):
        q = np.flatnonzero(k == n); i, j = np.array([(a, b) for a in range(n + 1) for b in range(n + 1 - a)]).T; w = np.c_[i, j, n - i - j] / n; out_i.append(np.repeat(own[q], len(w))); out_p.append(np.einsum("wk,tkc->twc", w, Q[q]).reshape(-1, 3))
    return (np.concatenate(out_i), np.concatenate(out_p)) if out_i else (np.zeros(0, int), np.zeros((0, 3)))


def cell(p): q = np.floor(p / CELL).astype(np.int64); return ((q[..., 0] + 2048) << 20) | ((np.clip(q[..., 1], -128, 127) + 128) << 12) | (q[..., 2] + 2048)      # 32 bits


def cells(P, ids, step, off, only=None):
    """The half metres that the triangles go through, a little to both sides of them: (cell, triangle), in that order."""
    out = []; long = np.linalg.norm(P[ids].max(1) - P[ids].min(1), axis=1); o = np.argsort(long, kind="stable"); ids = ids[o]; cost = np.cumsum((long[o] / step + 1) ** 1.5); cuts = np.searchsorted(cost, np.arange(4e5, cost[-1], 4e5)) if len(ids) else []
    for part in np.split(ids, np.unique(cuts)):              # in portions, for the sake of the memory
        if not len(part): continue
        i, p = spread(P, part, step); q = off[i]; a, b = cell(p - q), cell(p + q); two = a != b; key = np.r_[a, b[two]]; i = np.r_[i, i[two]]
        if only is not None: k = np.isin(key, only); key, i = key[k], i[k]
        out.append(np.unique((key << 22) | i))
    k = np.unique(np.concatenate(out)) if out else np.zeros(0, np.int64); return k >> 22, k & ((1 << 22) - 1)


def pairs(s, apart, only=None):
    """Numbers of triangles that share half a metre, look the same way and lie in nearly the same plane."""
    ids = np.flatnonzero(s.use); key, tri = cells(s.P, ids, CELL * .5, s.n * apart); found = []
    # the way they look, in steps of 11 degrees with 0 and 90 in the middle of one: those near a border go to both sides
    a = np.round(np.degrees(np.arcsin(np.clip(s.n[:, 1], -1, 1))) / 11.25); h = np.degrees(np.arctan2(s.n[:, 0], s.n[:, 2])); h = np.where(np.abs(a) >= 7, 0, h); step = 11.25
    for dh in (0, .5):                                       # two sets of steps, half a step apart, so that none falls between
        b = np.floor(h / step + dh) % 32; full = key * 1024 + ((a[tri] + 8) * 32 + b[tri]).astype(np.int64); o = np.argsort(full, kind="stable"); k, t = full[o], tri[o]; start = np.flatnonzero(np.r_[True, k[1:] != k[:-1]]); count = np.diff(np.r_[start, len(k)])
        for n in np.unique(count):
            if n < 2: continue
            g = start[count == n]; i, j = np.triu_indices(n, 1)
            for part in np.array_split(g, max(1, len(g) * len(i) // 1_000_000 + 1)):
                A, B = t[part[:, None] + i].ravel(), t[part[:, None] + j].ravel(); ok = (s.n[A] * s.n[B]).sum(1) > COS
                if only is not None: ok &= only(A, B)
                A, B = A[ok], B[ok]
                e = np.abs((s.n[A] * s.P[B].mean(1)).sum(1) - s.d[A]); e2 = np.abs((s.n[B] * s.P[A].mean(1)).sum(1) - s.d[B]); ok = (np.minimum(e, e2) < apart + .027 * np.minimum(s.size[A], s.size[B])) & np.all((s.lo[A] < s.hi[B] + apart) & (s.lo[B] < s.hi[A] + apart), 1); found.append(np.c_[np.minimum(A, B), np.maximum(A, B)][ok])
        if len(found): found = [np.unique(np.concatenate(found), axis=0)]
    return found[0] if found else np.zeros((0, 2), int)


W = np.array([((i + (1 / 3 if not f else 2 / 3)) / 10, (j + (1 / 3 if not f else 2 / 3)) / 10) for i in range(10) for j in range(10 - i) for f in (0, 1) if i + j + f < 10]); W = np.c_[W, 1 - W.sum(1)]      # 100 equal shares


def covered(s, pr, limit):
    """Area in which each pair lies closer than limit, its middle, the mean distance and how much of it has another picture."""
    A, B = pr[:, 0], pr[:, 1]; swap = s.area[A] > s.area[B]; A, B = np.where(swap, B, A), np.where(swap, A, B); out = []
    for part in np.array_split(np.arange(len(pr)), max(1, len(pr) // 6000 + 1)):
        a, b = A[part], B[part]; p = np.einsum("wk,tkc->twc", W, s.P[a]); q = s.P[b]; n = s.n[b]; h = ((p - q[:, None, 0]) * n[:, None]).sum(-1)
        u, v = q[:, 1] - q[:, 0], q[:, 2] - q[:, 0]; r = p - q[:, None, 0]; uu, uv, vv = (u * u).sum(1), (u * v).sum(1), (v * v).sum(1); den = np.maximum(uu * vv - uv * uv, 1e-18); ru, rv = (r * u[:, None]).sum(-1), (r * v[:, None]).sum(-1)
        x = (vv[:, None] * ru - uv[:, None] * rv) / den[:, None]; y = (uu[:, None] * rv - uv[:, None] * ru) / den[:, None]; hit = (x > 0) & (y > 0) & (x + y < 1) & (np.abs(h) < limit[part, None])
        ua = np.einsum("wk,tkc->twc", W, s.U[a]); ub = s.U[b][:, None, 0] + x[..., None] * (s.U[b][:, 1] - s.U[b][:, 0])[:, None] + y[..., None] * (s.U[b][:, 2] - s.U[b][:, 0])[:, None]; du = np.abs((ua - ub + .5) % 1 - .5).max(-1); hit &= (du > .004) | (s.mat[a] != s.mat[b])[:, None]
        k = hit.sum(1); mid = (p * hit[..., None]).sum(1) / np.maximum(k, 1)[:, None]; near = np.where(hit, ((p - mid[:, None]) ** 2).sum(-1), 9e9).argmin(1); mid = p[np.arange(len(a)), near]; gap = (np.abs(h) * hit).sum(1) / np.maximum(k, 1)
        out.append(np.c_[s.area[a] * k / len(W), gap, mid])
    out = np.concatenate(out); return A, B, out[:, 0], out[:, 1], out[:, 2:]


G = np.array([(np.sqrt(1 - z * z) * np.cos(i * 2.399963), np.sqrt(1 - z * z) * np.sin(i * 2.399963), z) for i in range(16) for z in (1 - (i + .5) / 18,)])


def open_to(s, at, n, reach=1.6, least=2):
    """Whether something looks at these points from outside: rays from just above them that get `reach` far, or end on a front."""
    if not len(at): return np.zeros(0, bool)
    ref = np.where(np.abs(n[:, 1:2]) < .9, [[0, 1.0, 0]], [[1.0, 0, 0]]); t = np.cross(ref, n); t /= np.linalg.norm(t, axis=1)[:, None]; b = np.cross(n, t); O = at + n * .03
    # every triangle within reach, by cells of 0.5 m along the ray
    q = np.unique(np.floor(O / CELL).astype(int), axis=0); r = int(np.ceil(reach / CELL)) + 1; around = np.stack(np.meshgrid(*[np.arange(-r, r + 1)] * 3, indexing="ij"), -1).reshape(-1, 3); wanted = np.unique(np.concatenate([np.unique(cell((c[:, None] + around + .5).reshape(-1, 3) * CELL)) for c in np.array_split(q, len(q) // 300 + 1)]))
    key, tri = cells(s.P, np.flatnonzero(s.area > 1e-3), CELL * .5, s.n * .02, wanted); free = np.zeros(len(at), int); steps = np.arange(0, reach + .01, CELL * .45)
    for g in G:
        D = t * g[0] + b * g[1] + n * g[2]; best = np.full(len(at), np.inf); front = np.ones(len(at), bool)
        k = cell(O[:, None] + D[:, None] * steps[:, None]); k = np.where(np.c_[np.ones(len(k), bool), k[:, 1:] != k[:, :-1]], k, -1)
        for col in range(k.shape[1]):
            lo, hi = np.searchsorted(key, k[:, col]), np.searchsorted(key, k[:, col], "right"); m = hi - lo; todo = np.flatnonzero(m)
            for part in np.array_split(todo, max(1, m[todo].sum() // 1_000_000 + 1)):
                if not len(part): continue
                r = np.repeat(part, m[part]); T = tri[np.repeat(lo[part], m[part]) + np.arange(m[part].sum()) - np.repeat(np.r_[0, np.cumsum(m[part])[:-1]], m[part])]
                U, V, d = s.P[T, 1] - s.P[T, 0], s.P[T, 2] - s.P[T, 0], D[r]; h = np.cross(d, V); det = (U * h).sum(1); inv = 1 / np.where(np.abs(det) < 1e-12, np.inf, det); e = O[r] - s.P[T, 0]; x = (e * h).sum(1) * inv; q = np.cross(e, U); y = (d * q).sum(1) * inv; f = (V * q).sum(1) * inv
                ok = (x >= 0) & (y >= 0) & (x + y <= 1) & (f > 1e-4) & (f < reach) & (det != 0); r, f, back = r[ok], f[ok], ((s.n[T] * d).sum(1) > 0)[ok]; o = np.argsort(-f, kind="stable"); r, f, back = r[o], f[o], back[o]; new = f < best[r]
                best[r[new]] = f[new]; front[r[new]] = ~back[new]
        free += np.isinf(best) | (front & (best > .15))
    return free >= least


def faults(s, apart=FAR, only=None, solids=(), least=NEAR, most=AREA):
    """[(area, gap, middle, names)] by place, worst first."""
    pr = pairs(s, apart, only)
    if not len(pr): return []
    small = np.minimum(s.size[pr[:, 0]], s.size[pr[:, 1]]); limit = np.clip(least + .0025 * small, least, apart); limit = np.where(s.near[pr].any(1), least, limit); limit = np.where(s.n[pr[:, 0], 1] > .9, least / 2, limit)
    A, B, area, gap, mid = covered(s, pr, limit); k = area > 2e-5; A, B, area, gap, mid = A[k], B[k], area[k], gap[k], mid[k]
    if not len(A): return []
    look = lambda i: s.who[i] * 1000 + s.mat[i]; lo, hi = np.minimum(look(A), look(B)), np.maximum(look(A), look(B)); q = np.floor(mid / 2).astype(int); group, inv = np.unique(np.c_[lo, hi, q, np.round(s.n[A] * 2).astype(int)], axis=0, return_inverse=True); inv = inv.ravel()
    total = np.bincount(inv, area); keep = total[inv] > most; A, B, area, gap, mid, inv = (v[keep] for v in (A, B, area, gap, mid, inv))
    if not len(A): return []
    for lo_, hi_ in solids: inside = np.all((mid + s.n[A] * .02 > lo_ + .004) & (mid + s.n[A] * .02 < hi_ - .004), 1); area = np.where(inside, 0, area)
    k = area > 0; A, B, area, gap, mid, inv = (v[k] for v in (A, B, area, gap, mid, inv)); 
    if not len(A): return []
    o = np.lexsort((-area, inv)); A, B, area, gap, mid, inv = (v[o] for v in (A, B, area, gap, mid, inv)); start = np.flatnonzero(np.r_[True, inv[1:] != inv[:-1]])
    rank = np.arange(len(inv)) - np.repeat(start, np.diff(np.r_[start, len(inv)])); ask = np.flatnonzero(rank < 6); seen = open_to(s, mid[ask], s.n[A[ask]])      # the six largest of a place speak for it
    area = area * (np.bincount(inv[ask], area[ask] * seen, len(total)) / np.maximum(np.bincount(inv[ask], area[ask], len(total)), 1e-12))[inv]; out = []
    for g in np.unique(inv):
        m = inv == g
        if area[m].sum() <= most: continue
        i = np.flatnonzero(m)[0]
        if s.names[s.mat[A[i]]] == s.names[s.mat[B[i]]] == "rim": continue                    # both are blended and hide nothing: they cannot flicker
        if most == AREA and s.n[A[i], 1] > .9 and {s.names[s.mat[A[i]]], s.names[s.mat[B[i]]]} & THIN and s.mat[A[i]] != s.mat[B[i]] and area[m].sum() <= CROSS: continue
        i = np.flatnonzero(m)[area[m].argmax()]; name = lambda t: (s.owner[s.who[t]] + ":" if s.who[t] or len(s.owner) == 1 and not s.owner[0].startswith("site_") else "") + s.names[s.mat[t]]; out.append((float(area[m].sum()), float((gap[m] * area[m]).sum() / area[m].sum()), mid[i], tuple(sorted((name(A[i]), name(B[i])))), s.n[A[i]]))
    return sorted(out, key=lambda f: -f[0])


# --- The land ---------------------------------------------------------------------------------------------------------
@lru_cache(None)
def land(): return -16 + np.frombuffer((GAME / "assets/sites/flats.height").read_bytes(), "<u2").reshape(1025, 1025) / 65535 * 32


def lowered():
    """The land as FlatsLand::lower() leaves it."""
    h = land().copy(); g = np.arange(1025) * 900 / 1024
    for k, (cx, cz, y) in SITES.items():
        d = site(k)
        if not d.get("own_ground"): continue
        x0, x1, z0, z1 = d["bounds"]; X, Z = g[None] - cx, g[:, None] - cz; inside = np.minimum(np.minimum(X - x0, x1 - X), np.minimum(Z - z0, z1 - Z)); h = np.where(inside >= 2, max(y - 4, -16), np.where(inside >= 0, np.minimum(h, y - .05), h))
    return h


@lru_cache(None)
def site(key): return json.loads("\n".join(l for l in (GAME / f"assets/sites/{key}.json").read_text().splitlines() if not l.strip().startswith("//")))


def on_land(s, key, h):
    """Level faces that lie in the land: they show in patches."""
    cx, cz, y = SITES[key]; ids = np.flatnonzero(s.use & (s.n[:, 1] > .9) & (s.area > .002) & (np.abs(s.P[:, :, [0, 2]]).max((1, 2)) < 450)); i, p = [], []
    for part in np.array_split(ids, max(1, len(ids) // 40000)): a, q = spread(s.P, part, .4); i.append(a), p.append(q)
    i, p = np.concatenate(i), np.concatenate(p); share = s.area[i] / np.bincount(i, minlength=len(s.P))[i]; X, Z = (p[:, 0] + cx) * 1024 / 900, (p[:, 2] + cz) * 1024 / 900; ok = (X > 0) & (X < 1024) & (Z > 0) & (Z < 1024); i, p, share, X, Z = i[ok], p[ok], share[ok], X[ok], Z[ok]
    a, b = X.astype(int), Z.astype(int); u, v = X - a, Z - b; g = 900 / 1024; q = lambda di, dj: h[b + dj, a + di]; H = q(0, 0) * (1 - u) * (1 - v) + q(1, 0) * u * (1 - v) + q(0, 1) * (1 - u) * v + q(1, 1) * u * v
    n = np.c_[-((q(1, 0) - q(0, 0)) * (1 - v) + (q(1, 1) - q(0, 1)) * v) / g, np.ones(len(p)), -((q(0, 1) - q(0, 0)) * (1 - u) + (q(1, 1) - q(1, 0)) * u) / g]; n /= np.linalg.norm(n, axis=1)[:, None]
    gap = (p[:, 1] + y - H) * s.n[i, 1]; hit = (np.abs(gap) < LAND) & ((n * s.n[i]).sum(1) > np.cos(np.radians(2.5))) & (gap > -.012); return i[hit], p[hit], np.abs(gap[hit]), share[hit]


def land_faults(s, key, h, solids=()):
    i, p, gap, share = on_land(s, key, h); up = p + (0, .02, 0); out = np.ones(len(i), bool)
    for lo, hi in solids: out &= ~np.all((up > lo) & (up < hi), 1)         # inside a wall or under a sill: nobody sees it
    i, p, gap, share = i[out], p[out], gap[out], share[out]
    if not len(i): return []
    q = np.floor(p[:, [0, 2]] / 2).astype(int); group, inv = np.unique(np.c_[q, s.who[i], s.mat[i]], axis=0, return_inverse=True); inv = inv.ravel(); total = np.bincount(inv, share); out = []
    for g in np.flatnonzero(total > .5):                     # what lies on sand sinks into it somewhere: only where a sheet does it over half a square metre
        m = np.flatnonzero(inv == g); t = i[m[0]]
        if s.names[s.mat[t]] in ("silt", "sand", "deep", "drift", "rim", "road", "bits"): continue                   # ground on ground: nobody sees which
        out.append((float(total[g]), float(gap[m].mean()), p[m[len(m) // 2]], ("land", (s.owner[s.who[t]] + ":" if s.who[t] else "") + s.names[s.mat[t]]), s.n[t]))
    return sorted(out, key=lambda f: -f[0])


def look_at(key, h=None):
    d = site(key); s = Scene()
    for m in d["models"]: s.add(GAME / "assets" / m)
    for p in d["props"]: s.add(GAME / "assets" / p["model"], p["at"], p.get("yaw", 0))
    s.done(); s.use &= (s.who == 0) | (s.area > 1e-3)       # the small parts of a prop are looked at by themselves
    solids = [(np.array(q["lo"]), np.array(q["hi"])) for q in d["solids"] if q["kind"] in ("concrete", "ground", "roof")]
    out = land_faults(s, key, lowered() if h is None else h, solids); away = np.zeros(len(s.P), bool)
    if key == "flats":                                       # what stands behind the edge of the map is never nearer than some 100 m
        away = (np.abs(s.lo[:, [0, 2]]).max(1) > 452) | (np.abs(s.hi[:, [0, 2]]).max(1) > 452); q = s.part(away); q.P = q.P / FARTHER; q.done()
        out += [(a * FARTHER ** 2, g * FARTHER, p * FARTHER, m, n) for a, g, p, m, n in faults(q, AWAY / FARTHER, None, (), AWAY / FARTHER, 1 / FARTHER ** 2)]; s = s.part(~away)
    for q, tile in in_tiles(s):
        own = lambda a, b, q=q: (q.who[a] != q.who[b]) | (q.who[a] == 0)
        out += [f for f in faults(q, FAR, own, solids) if tile is None or tile[0] <= f[2][0] < tile[1] and tile[2] <= f[2][2] < tile[3]]
    return s, sorted(out, key=lambda f: -f[0])


def in_tiles(s, most=150000):
    """The scene in squares of the plan, each with all that reaches into it, so that a large one fits into the memory."""
    x, z = s.lo[:, 0], s.lo[:, 2]; n = int(np.ceil(np.sqrt(len(s.P) / most)))
    if n < 2: yield s, None; return
    cut = lambda v: np.r_[-1e9, np.quantile(v, np.arange(1, n) / n), 1e9]
    for a, b in zip(cut(x)[:-1], cut(x)[1:]):
        row = (x >= a) & (x < b); c = np.r_[-1e9, np.quantile(z[row], np.arange(1, n) / n), 1e9]
        for d, e in zip(c[:-1], c[1:]):
            k = (s.hi[:, 0] > a - 2) & (s.lo[:, 0] < b + 2) & (s.hi[:, 2] > d - 2) & (s.lo[:, 2] < e + 2)
            q = s.part(k); q.kept = k; yield q, (a, b, d, e)


def tell(key, found, most, to=None):
    show = lambda *a: print(*a, file=to or sys.stdout); show(f"{key}: {len(found)} places, {sum(f[0] for f in found):.2f} m2")
    for a, g, p, (m, n), v in found[:most]: show(f"    {a:7.3f} m2  {g * 1000:5.1f} mm  at ({p[0]:7.2f}, {p[1]:6.2f}, {p[2]:7.2f})  looks {'up' if v[1] > .7 else 'down' if v[1] < -.7 else f'{v[0]:+.1f},{v[2]:+.1f}'}  {m} / {n}")
    if len(found) > most: show(f"    ... {len(found) - most} more (--all)")


def job(key):
    if key in SITES:
        found = look_at(key)[1]
        try:
            import resource
        except ImportError:  # Windows does not provide the Unix memory report.
            return key, found, None
        return key, found, resource.getrusage(resource.RUSAGE_SELF).ru_maxrss // 1024
    s = Scene(); s.add(GAME / "assets" / key); return key, faults(s.done()), 0


def main():
    a = argparse.ArgumentParser(); a.add_argument("site", nargs="*"); a.add_argument("--all", action="store_true"); a.add_argument("--out"); a.add_argument("--jobs", type=int, default=2); a.add_argument("--no-props", action="store_true")
    o = a.parse_args(); keys = o.site or list(SITES); t = time.time(); bad = 0; props = [] if o.no_props else sorted({p["model"] for k in keys for p in site(k)["props"] if "/far_" not in p["model"]})      # what is behind the edge is judged with the flats, by its distance
    with ProcessPoolExecutor(o.jobs) as pool:
        for k, f, mb in pool.map(job, sorted(keys, key=lambda k: k != "flats") + props):
            bad += len(f)
            if f or k in SITES: tell(k, f, 10 ** 9 if o.all else 12 if k in SITES else 3); sys.stdout.flush()
            if mb is not None and k in SITES: print(f"    ({time.time() - t:.0f} s, {mb} MB)", flush=True)
            if o.out and k in SITES:
                with open(Path(o.out) / f"layers_{k}.txt", "w") as to: tell(k, f, 10 ** 9, to)
    print(f"{'clean' if not bad else f'{bad} places'}, {time.time() - t:.0f} s"); return 1 if bad else 0


if __name__ == "__main__": sys.exit(main())
