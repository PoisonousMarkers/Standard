"""Shapes for the places of WRACKLINE, and the GLB they are written to.    (NumPy only)

Metres, +X east, +Y up, +Z toward the Barrage; faces are counterclockwise from outside, as in glTF. A `Mesh` collects faces
by material in chunks of 24 m. `near=True` is for small things that the game hides from afar.

Materials: `concrete` is a rule, not a picture. It becomes `cast_low` (silt, weed, barnacles) up to 4 m over `base` and
`cast` above that and on level faces. `style` says how high the weed goes: "wall" about 3 m, "block" about 1.4 m, "clean" none.

What the sea and the machines did is worked out here, for every site alike, from where a thing is and not from the order it was
drawn in, so a corner keeps its chip when something else changes:
- the edges of concrete boxes and panels are worn, with chips and now and then a bite that shows the stones (`Wear`);
- `weed` only says where; what grows there is made at the end, when everything stands: it hangs on what is really behind it,
  thick at inner corners and in patches, thin where machines walk (`traffic`), and shares out what is left of `limit` triangles;
- `heap` ends in a thin ragged skirt, and takes the tone of the floor it lies on (`ground_at`).
"""
from collections import defaultdict
from pathlib import Path
import json, math, struct, zlib
import numpy as np

CHUNK = 24.0
TEXTURES = "../../textures/env/"
LOW = 4.0                       # metres of wall in each half of cast_low
# name: metres the picture covers (u, v), then colour, roughness, metal, emissive where there is no picture
MATERIALS = dict(cast=(8, 8), cast_low=(16, 8), floor=(8, 8), floor_in=(8, 8), top=(8, 8), drift=(4, 4), bits=(2, 2), steel=(4, 4), hull=(16, 8), wreck=(16, 8), frame=(4, 4), rim=(1, 4), cable=(1, 2), weed=(1, 1),
                 sand=(8, 8), silt=(8, 8), deep=(8, 8), road=(8, 8))
PLAIN = dict(shell=dict(color=(.095, .088, .074), rough=.9), seal=dict(color=(.012, .013, .014), rough=.8), rubber=dict(color=(.02, .02, .022), rough=.55),
             lamp=dict(color=(.75, .78, .78), rough=.4, glow=(.86, .93, 1.0), strength=5.0),
             blue=dict(color=(.03, .17, .55), rough=.5))
METAL = {"steel", "hull"}


def unit(v):
    v = np.asarray(v, float)
    return v / max(np.linalg.norm(v), 1e-9)


def up_from(y, mat):
    """How high in its picture a face shows. What goes on into the ground goes up again in it, from above the line of sand at its foot, for where the ground lies lower."""
    return .16 - y if mat == "cast_low" and len(y) and y.max() <= 1e-6 else y


def _hash(*k):
    return (zlib.crc32(repr(k).encode()) % 997) / 997


def at_random(*place):
    """Random numbers that belong to a place."""
    return np.random.default_rng(zlib.crc32(np.round(np.asarray(place, float) * 50).astype(np.int64).tobytes()))


def convex(pts, n=None):
    """A flat outline in pieces that a fan can fill: itself if it bulges everywhere, else triangles. A fan over a hollow one covers what
    should be open and leaves holes, which show the black inside."""
    p = np.asarray(pts, float); k = len(p)
    if k < 4: return [list(pts)]
    a = np.cross(p - p[0], np.roll(p, -1, 0) - p[0]).sum(0); L = np.linalg.norm(a)
    if L < 1e-12: return [list(pts)]
    a /= L; turn = lambda u, v, w: np.cross(v - u, w - v) @ a; tiny = 1e-7 * max(np.ptp(p, axis=0).max() ** 2, 1e-6)
    if all(turn(p[i - 1], p[i], p[(i + 1) % k]) >= -tiny for i in range(k)): return [list(pts)]
    left, out = list(range(k)), []
    while len(left) > 3:
        for j in range(len(left)):
            u, v, w = left[j - 1], left[j], left[(j + 1) % len(left)]
            if turn(p[u], p[v], p[w]) <= tiny: continue
            if any(min(turn(p[u], p[v], p[q]), turn(p[v], p[w], p[q]), turn(p[w], p[u], p[q])) >= -tiny for q in left if q not in (u, v, w)): continue
            out.append([p[u], p[v], p[w]]); left.pop(j); break
        else: left.pop(min(range(len(left)), key=lambda j: abs(turn(p[left[j - 1]], p[left[j]], p[left[(j + 1) % len(left)]]))))      # three in a line
    return out + [[p[i] for i in left]]


class Wear:
    """How an edge of length L looks after years under water: as cast, but for chips and, now and then, a piece that is gone.
    Places along it, and how far it is cut back on either face; `bites` are runs of places where the stones show."""
    def __init__(w, g, L, c, c0, c1, most, bites=.30, chips=1.15):
        e = c * g.uniform(.65, 1.0); at, a, b, deep = [0.0], [c0], [c0], [0.0]; w.bites = []; m = min(.16, L * .3); add = lambda u, x, y, d=0.0: (at.append(u), a.append(min(x, most)), b.append(min(y, most)), deep.append(d))
        if L > .3:
            u = m * g.uniform(.6, 1); rate = bites + chips; u0 = u
            while rate > 0:
                u += g.exponential(1 / rate) + .03; big = g.random() < bites / rate and most > .05; l = g.uniform(.13, .44) if big else g.uniform(.03, .12)
                if u + l > L - m: break
                if len(at) == 1: add(min(u0, u * .8), e, e)
                q = g.uniform(.045, .115) if big else np.clip(c * g.uniform(1.3, 2.6), .018, .065); x, y = g.uniform(.6, 1.25, 2); i = len(at)
                add(u, e, e)
                for f, r in ((.10, .62), (.34, 1.0), (.63, .80), (.90, .55)) if big else ((g.uniform(.25, .7), 1.0),): add(u + l * (f + g.uniform(-.05, .05)), max(e, q * r * x * g.uniform(.8, 1.2)), max(e, q * r * y * g.uniform(.8, 1.2)), r * q * .30)
                add(u + l, e, e); w.bites.append((i, len(at) - 1)); u += l
            if len(at) > 1: add(L - m * g.uniform(.6, 1), e, e)
        add(L, c1, c1); w.at, w.a, w.b, w.deep = (np.array(v) for v in (at, a, b, deep)); w.a[[0, -1]] = w.b[[0, -1]] = c0, c1


def ring(rect, sides):
    """A rectangle (u0, u1, v0, v1) whose sides are lines of points (along, inset): low v, high u, high v, low u. Points and triangles."""
    u0, u1, v0, v1 = rect; r = [max(p[1] for p in sd) for sd in sides]; P, T = [], []
    I = [(u0 + r[3], v0 + r[0]), (u1 - r[1], v0 + r[0]), (u1 - r[1], v1 - r[2]), (u0 + r[3], v1 - r[2])]; P += I; T += [(0, 1, 2), (0, 2, 3)]
    put = (lambda s, d: (s, v0 + d), lambda s, d: (u1 - d, s), lambda s, d: (s, v1 - d), lambda s, d: (u0 + d, s))
    for k, sd in enumerate(sides):
        if len(sd) == 2 and r[k] <= max(sd[0][1], sd[1][1]) and r[k] < 1e-6 and r[k - 1] < 1e-6 and r[(k + 1) % 4] < 1e-6: continue
        a, b = ((0, 1), (1, 2), (3, 2), (0, 3))[k]; o = len(P); P += [put[k](*q) for q in sd]; n = len(sd); m = max(1, min(n - 1, int(np.searchsorted([q[0] for q in sd], (sd[0][0] + sd[-1][0]) / 2))))
        T += [(o + i, o + i + 1, a) for i in range(m)] + [(o + m, b, a)] + [(o + i, o + i + 1, b) for i in range(m, n - 1)]
    return np.array(P), T


class Mesh:
    limit = 196000                                          # triangles of a site's own model; what grows and lies about shares what is left
    def __init__(s, seed=1, chunk=CHUNK):
        s.chunk = chunk
        s.parts = defaultdict(lambda: ([], [], [], []))      # (chunk x, chunk z, material, near): positions, normals, uvs, indices
        s.counts = defaultdict(int)
        s.rng = np.random.default_rng(seed)
        s.stack = [(np.eye(3), np.zeros(3))]
        s.growth, s.grown, s.later, s.coped, s.traffic, s.wear = [], False, [], set(), [], 1.0; s.worn = []      # what `weed` asked for; ways (x, z) of feet and machines; 0 for new edges
        s.open_at = None                                    # (x, z) -> whether the ground there is the flats' own, which a site does not draw (seams.py), or None
        s.ground_at = None                                  # (x, z) -> (height, material) of the level ground a site brings, or None

    # --- Where things go ---
    def push(s, x, y, z, yaw=0.0):
        """What follows is drawn around this point, turned `yaw` degrees counterclockwise from above."""
        a = math.radians(yaw)
        r = np.array([[math.cos(a), 0, math.sin(a)], [0, 1, 0], [-math.sin(a), 0, math.cos(a)]])
        R, t = s.stack[-1]
        s.stack.append((R @ r, R @ np.array([x, y, z], float) + t))

    def pop(s): s.stack.pop()

    def raw(s, pos, nrm, uv, idx, mat, near=False):
        """A piece with its own normals and uvs (v up, 0..1 per repeat). What is drawn in weed only says where it hangs and how long, and
        what is drawn in shells where they sit: `_comb` and `_crust` make fronds and crusts of it."""
        R, t = s.stack[-1]
        pos = np.asarray(pos, float) @ R.T + t
        nrm = np.asarray(nrm, float) @ R.T
        if mat in ("weed", "frond"): pos, nrm, uv, idx = s._comb(pos, nrm, np.array(uv, float), np.asarray(idx).reshape(-1, 3), near)
        elif mat == "shell": pos, nrm, uv, idx = s._crust(pos, nrm, np.asarray(idx).reshape(-1, 3)); mat = "bits"
        if len(pos): s._raw(pos, nrm, uv, idx, mat, near)

    def _raw(s, pos, nrm, uv, idx, mat, near=False):
        """raw() for what is in the world's own coordinates and in its last shape."""
        if mat == "concrete": mat = "cast"                        # there is no picture of plain concrete
        c = pos.mean(0)
        key = (math.floor(c[0] / s.chunk), math.floor(c[2] / s.chunk), mat, near)
        P, N, U, I = s.parts[key]
        uv = np.array(uv, float)
        uv[:, 1] = 1 - uv[:, 1]
        P.append(pos), N.append(nrm), U.append(uv), I.append(np.asarray(idx).reshape(-1) + s.counts[key])
        s.counts[key] += len(pos)

    def _own(s, pos, nrm, uv, idx, mat, near=False): R, t = s.stack[-1]; s._raw(np.asarray(pos, float) @ R.T + t, np.asarray(nrm, float) @ R.T, uv, idx, mat, near)

    # --- Faces ---
    def face(s, pts, n, mat="concrete", base=0.0, style="wall", near=False):
        """One flat polygon. `n` is only roughly the way it looks: it settles the winding."""
        if len(parts := convex(pts)) > 1:
            for p in parts: s.face(p, n, mat, base, style, near)
            return
        pts = [np.asarray(p, float) for p in pts]
        real = np.cross(pts[1] - pts[0], pts[2] - pts[0])
        if len(pts) > 3 and np.linalg.norm(real) < 1e-9: real = np.cross(pts[2] - pts[0], pts[3] - pts[0])
        if np.linalg.norm(real) < 1e-9: return
        if real @ np.asarray(n, float) < 0: pts, real = pts[::-1], -real
        n = unit(real)
        if mat == "concrete":
            if n[1] > .72 or n[1] < -.72 or style == "clean": return s._put(pts, n, "cast", 0, near)
            lo, hi = s._cut(pts, base + LOW)
            if len(lo) > 2 and min(p[1] for p in lo) < base - .02:      # what goes on into the ground: its picture turns round there, see up_from()
                under, lo = s._cut(lo, base)
                if len(under) > 2: s._put(under, n, "cast_low", base, near, .5 if style == "block" else 0)
            if len(lo) > 2: s._put(lo, n, "cast_low", base, near, .5 if style == "block" else 0)
            if len(hi) > 2: s._put(hi, n, "cast", base, near)
            return
        s._put(pts, n, mat, base, near)

    def _cut(s, pts, y):
        if max(p[1] for p in pts) <= y + 1e-6: return pts, []
        if min(p[1] for p in pts) >= y - 1e-6: return [], pts
        lo, hi = [], []
        for a, b in zip(pts, pts[1:] + pts[:1]):
            (lo if a[1] <= y else hi).append(a)
            if (a[1] <= y) != (b[1] <= y):
                m = a + (b - a) * (y - a[1]) / (b[1] - a[1])
                lo.append(m), hi.append(m)
        return lo, hi

    def _put(s, pts, n, mat, base, near, half=0.0):
        p = np.array(pts)
        w, h = MATERIALS.get(mat, (1, 1))
        t = unit((n[2], 0, -n[0])) if abs(n[1]) < .98 else None
        if t is not None and .35 < abs(n[1]) < .92 and p[:, 1].min() > base + .6 and mat in ("cast", "cast_low") and np.ptp(p @ np.cross(n, t)) < .4:
            R, o = s.stack[-1]; g = at_random(*(R @ p[0] + o)); mat = "cast"; uv = np.c_[(p - p[0]) @ np.cross(n, t) / w + g.random(), p @ t / h]      # a narrow bevel: the grain runs along it, not across
        elif abs(n[1]) > .72: uv = np.c_[p[:, 0] / w, -p[:, 2] / h]
        else:
            off = _hash(round(n[0], 1) + 0.0, round(n[2], 1) + 0.0, round(float(n @ p[0]) * 2 + .01)) if mat in ("cast_low", "cast", "hull", "steel") else 0
            uv = np.c_[p @ t / w + off, up_from(p[:, 1] - base, mat) / h]
            if mat == "cast_low": uv[:, 1] = np.clip(uv[:, 1], .004, .496) + half
            if mat == "hull": uv[:, 1] = np.clip(uv[:, 1], .004, .996)
        k = len(pts)
        s._own(p, np.repeat(n[None], k, 0), uv, [i for j in range(1, k - 1) for i in (0, j, j + 1)], mat, near)

    @staticmethod
    def _split(P, N, down, T, y):
        """Triangles cut at the height y: (points, normals, down, triangles) below and above."""
        low, high = ([], [], [], []), ([], [], [], [])
        def add(to, poly): o = len(to[0]); to[0].extend(q[0] for q in poly); to[1].extend(q[1] for q in poly); to[2].extend(q[2] for q in poly); to[3].extend((o, o + i, o + i + 1) for i in range(1, len(poly) - 1))
        for t in T:
            a, b = [], []; q = [(P[i], N[i], down[i]) for i in t]
            for u, v in zip(q, q[1:] + q[:1]):
                hu, hv = u[0][1] - y, v[0][1] - y
                if hu <= 1e-6: a.append(u)
                if hu >= -1e-6: b.append(u)
                if (hu < -1e-6 and hv > 1e-6) or (hu > 1e-6 and hv < -1e-6): f = hu / (hu - hv); m = tuple(x + (z - x) * f for x, z in zip(u, v)); a.append(m), b.append(m)
            if len(a) > 2: add(low, a)
            if len(b) > 2: add(high, b)
        return [tuple(np.array(v) for v in q[:3]) + (q[3],) for q in (low, high)]

    def sheet(s, P, T, n, mat="concrete", base=0.0, style="wall", near=False, N=None, uvn=None, ref=None, down=None):
        """Triangles in (nearly) one plane at once. n: roughly the way they look. N: own normals. uvn, ref: a face whose picture they
        go on with, `down` metres further along v for each point."""
        P = np.asarray(P, float); n = unit(n); T = [t for t in T if np.linalg.norm(np.cross(P[t[1]] - P[t[0]], P[t[2]] - P[t[0]])) > 1e-9]
        if not T: return
        T = [t if np.cross(P[t[1]] - P[t[0]], P[t[2]] - P[t[0]]) @ n > 0 else (t[0], t[2], t[1]) for t in T]
        N = np.repeat(n[None], len(P), 0) if N is None else np.asarray(N, float); uvn = n if uvn is None else unit(uvn); ref = P[0] if ref is None else np.asarray(ref, float); down = np.zeros(len(P)) if down is None else np.asarray(down, float)
        flat = abs(uvn[1]) > .72; put = [(P, N, down, T, "cast" if mat == "concrete" else mat, base, 0.0)]
        if mat == "concrete" and style == "clean": put = [(P, N, down, T, "cast", 0 if not flat else base, 0.0)]
        elif mat == "concrete" and not flat:
            y = base + LOW; half = .5 if style == "block" else 0
            if P[:, 1].max() <= y + 1e-6: put = [(P, N, down, T, "cast_low", base, half)]
            elif P[:, 1].min() < y - 1e-6:
                put = [(*q, m, base, h) for q, m, h in zip(s._split(P, N, down, T, y), ("cast_low", "cast"), (half, 0.0)) if len(q[3])]
            if P[:, 1].min() < base - .02: put = [(*q, m, b, h) for *a, m, b, h in put for q in (s._split(*a, base) if m == "cast_low" else [a]) if len(q[3])]      # see face()
        t = None if flat else unit((uvn[2], 0, -uvn[0]))
        for p, nn, dn, tri, m, b, half in put:
            w, h = MATERIALS.get(m, (1, 1))
            if flat: uv = np.c_[p[:, 0] / w, -p[:, 2] / h]
            else:
                off = _hash(round(uvn[0], 1) + 0.0, round(uvn[2], 1) + 0.0, round(float(uvn @ ref) * 2 + .01)) if m in ("cast_low", "cast", "hull", "steel") else 0
                uv = np.c_[p @ t / w + off, up_from(p[:, 1] - b + dn, m) / h]
                if m == "cast_low": uv[:, 1] = np.clip(uv[:, 1], .004, .496) + half
            s._own(p, nn, uv, [i for q in tri for i in q], m, near)

    def bits(s, P, T, n, kind="broken", near=False, N=None, turn=0.0):
        """A small piece (under 0.9 m) in the picture of crumbs: broken, shell or stone."""
        P = np.asarray(P, float); n = unit(n); T = [t for t in T if np.linalg.norm(np.cross(P[t[1]] - P[t[0]], P[t[2]] - P[t[0]])) > 1e-10]
        if not T: return
        T = [t if np.cross(P[t[1]] - P[t[0]], P[t[2]] - P[t[0]]) @ n > 0 else (t[0], t[2], t[1]) for t in T]
        a = unit(np.cross((0, 1, 0) if abs(n[1]) < .8 else (0, 0, 1), n)); b = np.cross(n, a); c = P.mean(0); q = np.c_[(P - c) @ a, (P - c) @ b]
        if turn: q = q @ np.array([[math.cos(turn), -math.sin(turn)], [math.sin(turn), math.cos(turn)]])
        R, o = s.stack[-1]; g = at_random(*(R @ c + o)); r = np.abs(q).max() if len(q) else 0
        box = dict(broken=(0, 2, 0, 1), shell=(0, 1, 1, 2), stone=(1, 2, 1, 2))[kind]; k = min(1.0, .46 / max(r, 1e-6)); r = min(r, .46) + .02
        uv = (q * k + (g.uniform(box[0] + r, box[1] - r), g.uniform(box[2] + r, box[3] - r))) / 2
        s._own(P, np.repeat(n[None], len(P), 0) if N is None else N, uv, [i for t in T for i in t], "bits", near)

    def _worn(s, lo, hi, c, base, style, gone, near):
        """A concrete box with used edges. Its faces stay where they are; only the edges are cut back, never out."""
        R, o = s.stack[-1]; w = R @ ((lo + hi) / 2) + o; g = at_random(*w, *(hi - lo)); size = hi - lo; E = np.eye(3); kw = dict(base=base, style=style, near=near)
        has = lambda ax, sd: (ax, sd) not in gone
        most = float(min(.14, .30 * size.min())); detail = s.wear * (1.0 if hi[1] - base < 3.2 else .3) * min(1.0, 14 / size.max())
        corner = {(a, b, d): min(most, c * (g.uniform(.6, 1.4) if g.random() < .75 else g.uniform(1.6, 2.8))) for a in (0, 1) for b in (0, 1) for d in (0, 1)}
        edges = {}
        for ax in range(3):
            u, v = [a for a in range(3) if a != ax]
            for su in (0, 1):
                for sv in (0, 1):
                    if not (has(u, su) and has(v, sv)): continue
                    k = [corner[tuple(e if a == ax else su if a == u else sv for a in range(3))] for e in (0, 1)]; s0, s1 = lo[ax] + (k[0] if has(ax, 0) else 0), hi[ax] - (k[1] if has(ax, 1) else 0)
                    under = (u, su) == (1, 0) or (v, sv) == (1, 0)
                    w = Wear(g, s1 - s0, c, *k, most, 0 if under or most < .05 or min(size) < .3 else .30 * detail, 1.15 * detail * (.3 if under else 1)); w.at += s0; edges[ax, su, sv] = w
        for ax in range(3):
            u, v = [a for a in range(3) if a != ax]
            for sd in (0, 1):
                if not has(ax, sd): continue
                def side(run, across, sc):                       # the line along `run` at side `sc` of `across`, on this face
                    if not has(across, sc):
                        q = [(lo[run], 0.0), (hi[run], 0.0)]
                        for i, e in enumerate((0, 1)):           # its ends sit where the neighbours begin
                            if has(run, e): w = edges[(across,) + ((sd, e) if ax < run else (e, sd))]; d = (w.a if ax < run else w.b)[-1 if sc else 0]; q[i] = (hi[run] - d if e else lo[run] + d, 0.0)
                        return q
                    w = edges[(run,) + ((sd, sc) if ax < across else (sc, sd))]; return list(zip(w.at, w.a if ax < across else w.b))      # a: on the face of the lower axis
                q, T = ring((lo[u], hi[u], lo[v], hi[v]), (side(u, v, 0), side(v, u, 1), side(u, v, 1), side(v, u, 0)))
                P = np.zeros((len(q), 3)); P[:, ax] = hi[ax] if sd else lo[ax]; P[:, u], P[:, v] = q[:, 0], q[:, 1]; s.sheet(P, T, E[ax] * (1 if sd else -1), **kw)
        for (ax, su, sv), w in edges.items():                    # a: inset on the face u, measured along v; b: on the face v, along u
            u, v = [a for a in range(3) if a != ax]; nu, nv = E[u] * (1 if su else -1), E[v] * (1 if sv else -1); K = np.zeros(3); K[u], K[v] = (hi[u] if su else lo[u]), (hi[v] if sv else lo[v]); n = unit(nu + nv); k = len(w.at)
            along = K + w.at[:, None] * E[ax]; A, B = along - nv * w.a[:, None], along - nu * w.b[:, None]; M = (A + B) / 2 - n * w.deep[:, None]
            face = nv if abs(nu[1]) > .5 else nu; roll = np.zeros(2 * k)
            if u == 1: roll[:k] = w.a * (1 if su else -1)         # over the edge the picture goes on as if it were laid flat
            if v == 1: roll[k:] = w.b * (1 if sv else -1)
            bitten = {i for a, b in w.bites for i in range(a, b)}; plain = [i for i in range(k - 1) if i not in bitten]
            P = np.vstack([A, B]); N = np.vstack([np.repeat(unit(nu * 1.6 + nv)[None], k, 0), np.repeat(unit(nv * 1.6 + nu)[None], k, 0)])
            s.sheet(P, [t for i in plain for t in ((i, i + 1, k + i + 1), (i, k + i + 1, k + i))], n, N=N, uvn=face, ref=K, down=roll, **kw)
            for a, b in w.bites:
                m = b - a + 1; P = np.vstack([A[a:b + 1], M[a:b + 1], B[a:b + 1]]); T = [t for i in range(m - 1) for j in (0, m) for t in ((j + i, j + i + 1, j + m + i + 1), (j + i, j + m + i + 1, j + m + i))]
                N = np.zeros_like(P)
                for t in T:
                    q = np.cross(P[t[1]] - P[t[0]], P[t[2]] - P[t[0]]); q = q if q @ n > 0 else -q; N[list(t)] += q
                N = np.array([unit(q + n * 1e-5) for q in N]); s.bits(P, T, n, "broken", near, N)
                if m > 4 and w.a[a:b + 1].max() > .07 and g.random() < .5: r = w.deep[a:b + 1].max(); s.tube([M[a] + n * .002, (M[a] + M[b]) / 2 - n * r * .45, M[b] + n * .002], .0075, 4, "steel", True)      # the bar that was in it
        for a in (0, 1):
            for b in (0, 1):
                for d in (0, 1):
                    if not (has(0, a) and has(1, b) and has(2, d)): continue
                    k = np.array([hi[0] if a else lo[0], hi[1] if b else lo[1], hi[2] if d else lo[2]]); f = np.array([-1 if a else 1, -1 if b else 1, -1 if d else 1.0]); m = f * corner[a, b, d]
                    q = [k + m * (0, 1, 1), k + m * (1, 0, 1), k + m * (1, 1, 0)]
                    if b and style == "block" and .105 < corner[a, b, d] and size.max() < 5:
                        # The steel loop bends out of a spalled corner and back into both faces.
                        s.tube([k + m * v for v in ((.16,.43,1.1), (.17,.28,.46), (.39,.27,.19), (1.1,.4,.15))], .011, 4, "steel", True)
                    if corner[a, b, d] > c * 1.6: s.bits(q + [np.mean(q, 0) + unit(f) * corner[a, b, d] * .2], [(0, 1, 3), (1, 2, 3), (2, 0, 3)], -f, "broken", near, [unit(-f + E[i] * -f[i]) for i in range(3)] + [unit(-f)])
                    else: s.sheet(q, [(0, 1, 2)], -f, N=[unit(-f + E[i] * -f[i] * 1.5) for i in range(3)], uvn=(0, 0, -f[2]), ref=k, **kw)

    # --- Solids ---
    def box(s, lo, hi, c=.06, mat="concrete", base=None, style="block", skip="b", near=False):
        """A box with 45 degree edges `c` wide. `skip` leaves out sides: b(ottom) t(op) w e n s. Edges next to those stay sharp."""
        lo, hi = np.minimum(lo, hi).astype(float), np.maximum(lo, hi).astype(float)
        base = lo[1] if base is None else base
        c = min(c, *(.45 * (hi - lo))) if mat == "concrete" or c > .0101 else 0.0      # a hand's breadth away you would see it
        names = {"w": (0, 0), "e": (0, 1), "b": (1, 0), "t": (1, 1), "n": (2, 0), "s": (2, 1)}
        gone = {names[k] for k in skip}
        if mat == "concrete" and s.wear and c >= .025 and min(hi - lo) >= .16 and max(hi - lo) >= .45 and (s.stack[-1][0] @ np.array([0, hi[1], 0]) + s.stack[-1][1])[1] < 5.6: return s.worn.append((s.stack[-1], s.wear, (lo, hi, c, base, style, gone, near)))
        near = near or (mat != "concrete" and mat != "lamp" and max(hi - lo) < .18)
        ends = lambda ax, side, d: (hi[ax] - d) if side else (lo[ax] + d)
        inset = lambda ax, side: 0.0 if (ax, side) in gone else c
        kw = dict(mat=mat, base=base, style=style, near=near)
        for ax in range(3):
            u, v = [a for a in range(3) if a != ax]
            for side in (0, 1):
                if (ax, side) in gone: continue
                n = np.zeros(3); n[ax] = 1 if side else -1
                q = []
                for su, sv in ((0, 0), (1, 0), (1, 1), (0, 1)):
                    p = np.zeros(3); p[ax] = ends(ax, side, 0); p[u] = ends(u, su, inset(u, su)); p[v] = ends(v, sv, inset(v, sv)); q.append(p)
                s.face(q, n, **kw)
        if c < 1e-3: return
        for ax in range(3):                                  # the edges that run along ax
            u, v = [a for a in range(3) if a != ax]
            for su in (0, 1):
                for sv in (0, 1):
                    if (u, su) in gone or (v, sv) in gone: continue
                    n = np.zeros(3); n[u] = 1 if su else -1; n[v] = 1 if sv else -1
                    q = []
                    for e, (du, dv) in ((0, (0, c)), (0, (c, 0)), (1, (c, 0)), (1, (0, c))):
                        p = np.zeros(3); p[ax] = ends(ax, e, inset(ax, e)); p[u] = ends(u, su, du); p[v] = ends(v, sv, dv); q.append(p)
                    s.face(q, n, **kw)
        for a in (0, 1):
            for b in (0, 1):
                for d in (0, 1):
                    if {(0, a), (1, b), (2, d)} & gone: continue
                    k = np.array([ends(0, a, 0), ends(1, b, 0), ends(2, d, 0)]); m = np.array([-1 if a else 1, -1 if b else 1, -1 if d else 1]) * c
                    s.face([k + m * (0, 1, 1), k + m * (1, 0, 1), k + m * (1, 1, 0)], -m, **kw)

    def prism(s, outline, axis, a, b, mat="concrete", base=0.0, style="wall", near=False, caps=True):
        """An outline drawn along x or z. Outline points are (across, up); across is z for axis x and x for axis z."""
        put = (lambda p, t: (t, p[1], p[0])) if axis == "x" else (lambda p, t: (p[0], p[1], t))
        o = np.asarray(outline, float); r = np.roll(o, -1, 0); way = 1 if (o[:, 0] * r[:, 1] - r[:, 0] * o[:, 1]).sum() > 0 else -1      # which way round it goes
        kw = dict(mat=mat, base=base, style=style, near=near)
        for p, q in zip(outline, list(outline[1:]) + [outline[0]]):
            d = np.array([q[1] - p[1], -(q[0] - p[0])], float) * way
            s.face([put(p, a), put(p, b), put(q, b), put(q, a)], put(d, 0), **kw)
        if caps:
            along = (1, 0, 0) if axis == "x" else (0, 0, 1)
            s.face([put(p, a) for p in outline], -np.array(along) * np.sign(b - a), **kw)
            s.face([put(p, b) for p in outline], np.array(along) * np.sign(b - a), **kw)

    def tube(s, path, r, sides=8, mat="cable", near=False, closed=False, squash=1.0):
        """A round thing along points."""
        P = np.asarray(path, float); sides = min(sides, 3 if r < .013 else 4 if r < .028 else 5 if r < .055 else 6 if r < .085 else 8 if r < .16 else 12)      # no more than one can count from two metres
        near = near or r < .022                                  # less than a pixel from where near things end
        if len(P) > 2 and not closed:                            # points on a straight line say nothing
            keep = [0]
            for i in range(1, len(P) - 1): a = P[keep[-1]]; d = P[i + 1] - a; f = np.clip((P[i] - a) @ d / max(d @ d, 1e-12), 0, 1); keep += [i] if np.linalg.norm(P[i] - a - d * f) > .12 * r else []
            P = P[keep + [len(P) - 1]]
        n = len(P)
        T = np.array([unit(P[(i + 1) % n] - P[i - 1]) if closed else unit(P[min(i + 1, n - 1)] - P[max(i - 1, 0)]) for i in range(n)])
        if closed: P, T = np.vstack([P, P[:1]]), np.vstack([T, T[:1]]); n += 1
        ref = np.array([0, 1, 0]) if abs(T[0][1]) < .9 else np.array([1, 0, 0])
        U = unit(ref - T[0] * (ref @ T[0])); L = 0; pos, nrm, uv = [], [], []
        w, h = MATERIALS.get(mat, (1, 1))
        for i in range(n):
            U = unit(U - T[i] * (U @ T[i])); V = np.cross(T[i], U); L += np.linalg.norm(P[i] - P[i - 1]) if i else 0
            for k in range(sides + 1):
                a = k * math.tau / sides; d = U * math.cos(a) * squash + V * math.sin(a)
                pos.append(P[i] + d * r); nrm.append(unit(d)); uv.append((max(1, round(math.tau * r / w * 2) / 2) * k / sides, L / h))
        idx = []
        for i in range(n - 1):
            for k in range(sides):
                a = i * (sides + 1) + k; b = a + sides + 1; idx += [a, a + 1, b + 1, a, b + 1, b]
        s._own(pos, nrm, uv, idx, mat, near)

    def lathe(s, at, axis, profile, sides=20, mat="steel", near=False, base=0.0):
        """Turned round `axis` through `at`. profile: (along, radius) from one end to the other; every step keeps its own hard edge."""
        ax = {"x": 0, "y": 1, "z": 2}[axis]; e = np.eye(3); A = e[ax]; U, V = e[(ax + 1) % 3], e[(ax + 2) % 3]; w, h = MATERIALS.get(mat, (1, 1))
        at = np.asarray(at, float); sides = min(sides, max(6, round(5 + 16 * math.sqrt(max(q[1] for q in profile)))))
        for (a0, r0), (a1, r1) in zip(profile, profile[1:]):
            if abs(a1 - a0) + abs(r1 - r0) < 1e-6: continue
            pos, nrm, uv, idx = [], [], [], []
            nr, na = unit((a1 - a0, -(r1 - r0)))                    # outward, along
            for k in range(sides + 1):
                t = k * math.tau / sides; d = U * math.cos(t) + V * math.sin(t); n = d * nr + A * na
                for a, r in ((a0, r0), (a1, r1)):
                    pos.append(at + A * a + d * r); nrm.append(n)
                    uv.append((r * math.cos(t) / w, r * math.sin(t) / h) if abs(na) > .8 else (k / sides * max(1, round(math.tau * max(r0, r1) / w)), a / h))
            for k in range(sides):
                q = 2 * k; idx += [q, q + 2, q + 3, q, q + 3, q + 1]
            s._own(pos, nrm, uv, idx, mat, near)

    # --- Walls of panels ---
    def panel(s, axis, at, side, u0, u1, y0, y1, edges, c=.03, **kw):
        """A flat piece of a wall that runs along `axis` ("x" or "z"), looking to +side across it. edges: which of
        left, right, bottom, top (low u, high u, low y, high y) fall back 45 degrees into a gap."""
        d = [c if e else 0 for e in edges]
        put = (lambda u, y, k: (u, y, at - side * k)) if axis == "x" else (lambda u, y, k: (at - side * k, y, u))
        n = np.array(put(0, 0, -1)) - np.array(put(0, 0, 0))
        if kw.get("mat", "concrete") == "concrete" and s.wear and u1 - u0 > .5 and y1 - y0 > .5 and y0 - kw.get("base", 0.0) < 3.2 and s.stack[-1][1][1] + y0 < 4 and any(edges): return s._slab(put, n, u0, u1, y0, y1, d, c, **kw)
        out = [(u0, y0), (u1, y0), (u1, y1), (u0, y1)]
        inn = [(u0 + d[0], y0 + d[2]), (u1 - d[1], y0 + d[2]), (u1 - d[1], y1 - d[3]), (u0 + d[0], y1 - d[3])]
        s.face([put(*p, 0) for p in inn], n, **kw)
        for i, e in ((0, 2), (1, 1), (2, 3), (3, 0)):
            if d[e]: s.face([put(*out[i], c), put(*out[(i + 1) % 4], c), put(*inn[(i + 1) % 4], 0), put(*inn[i], 0)], n, **kw)

    def _slab(s, put, n, u0, u1, y0, y1, d, c, mat="concrete", base=0.0, style="wall", near=False):
        """A panel whose edges are worn: they fall back into the joint less evenly than they were cast."""
        R, o = s.stack[-1]; g = at_random(*(R @ np.array(put(u0, y0, 0), float) + o), *(R @ n)); most = min(.13, .2 * min(u1 - u0, y1 - y0)); kw = dict(mat=mat, base=base, style=style, near=near)
        k = [[c * (g.uniform(.8, 1.4) if g.random() < .7 else g.uniform(1.6, 3.4)) for _ in range(2)] for _ in range(2)]      # the corners: [low or high u][low or high y]
        L = (u1 - u0, y1 - y0, u1 - u0, y1 - y0); A0 = (u0, y0, u0, y0); side = []
        ins = lambda i, j: (k[i][j] if d[i] else 0.0, k[i][j] if d[2 + j] else 0.0)      # how far in the corner is, along u and along y
        for e, (i0, i1) in enumerate((((0, 0), (1, 0)), ((1, 0), (1, 1)), ((0, 1), (1, 1)), ((0, 0), (0, 1)))):
            along = 0 if e in (0, 2) else 1; a, b = ins(*i0), ins(*i1); s0, s1 = A0[e] + a[along], A0[e] + L[e] - b[along]; c0, c1 = a[1 - along], b[1 - along]
            if not d[(2, 1, 3, 0)[e]]: side.append([(s0, 0.0), (s1, 0.0)]); continue
            high = e == 2 and y1 - base > 3.5; w = Wear(g, s1 - s0, c * 1.1, c0, c1, most, (.02 if high else .11) * s.wear, (.05 if high else .26) * s.wear); w.at += s0; w.a = np.maximum(w.a, c * .7); side.append(list(zip(w.at, w.a))); q = w
            edge = {0: lambda u, k: put(u, y0 + k[0], k[1]), 1: lambda u, k: put(u1 - k[0], u, k[1]), 2: lambda u, k: put(u, y1 - k[0], k[1]), 3: lambda u, k: put(u0 + k[0], u, k[1])}[e]
            lip = np.array([edge(u, (x, 0)) for u, x in zip(q.at, q.a)], float); foot = np.array([edge(u, (0, c)) for u in q.at], float); foot[0], foot[-1] = edge(s0 - a[along], (0, c)), edge(s1 + b[along], (0, c)); m = len(lip)
            back = unit(foot[0] - lip[0] - ((foot[0] - lip[0]) @ n) * n + 1e-9 * n); back = unit(np.array(edge(0, (0, 0)), float) - np.array(edge(0, (1, 0)), float)); bitten = {i for x, y in q.bites for i in range(x, y)}
            s.sheet(np.vstack([lip, foot]), [t for i in range(m - 1) if i not in bitten for t in ((i, i + 1, m + i + 1), (i, m + i + 1, m + i))], unit(n + back), N=np.vstack([np.repeat(unit(n * 1.3 + back)[None], m, 0), np.repeat(unit(n * .7 + back)[None], m, 0)]), uvn=n, ref=put(u0, y0, 0), **kw)
            for x, y in q.bites:
                P = np.vstack([lip[x:y + 1], foot[x:y + 1]]); r = y - x + 1; mid = (P[:r] + P[r:]) / 2 - n * (q.deep[x:y + 1, None] + .25 * c * (q.deep[x:y + 1, None] > 0)); P = np.vstack([P[:r], mid, P[r:]]); T = [t for i in range(r - 1) for j in (0, r) for t in ((j + i, j + i + 1, j + r + i + 1), (j + i, j + r + i + 1, j + r + i))]; s.bits(P, T, unit(n + back * .5), "broken", near, N=np.vstack([np.repeat(unit(n + back * z)[None], r, 0) for z in (2.0, .2, -.2)]))
        q, T = ring((u0, u1, y0, y1), side); s.sheet([put(*x, 0) for x in q], T, n, uvn=n, ref=put(u0, y0, 0), **kw)

    def wall(s, axis, at, t, a0, a1, y0, y1, holes=(), bay=4.0, rows=(4.0, 8.0), first=None, mat="concrete", style="wall", base=None, ends=True, frame=None, haunch=.25, top=True):
        """A wall of cast panels, `t` thick, its middle at `at`. holes: (u0, u1, y0, y1). `first` is where a joint falls."""
        base = y0 if base is None else base
        kw = dict(mat=mat, base=base, style=style)
        first = a0 if first is None else first
        joints = [u for u in np.arange(first - 400 * bay, a1, bay) if a0 + .3 < u < a1 - .3]
        levels = [y0 + r for r in rows if y0 + r < y1 - .3]
        us = sorted({a0, a1, *joints, *[h[0] for h in holes], *[h[1] for h in holes]}); ys = sorted({y0, y1, *levels, *[h[2] for h in holes], *[h[3] for h in holes]})
        us = [u for u in us if a0 - 1e-6 <= u <= a1 + 1e-6]; ys = [y for y in ys if y0 - 1e-6 <= y <= y1 + 1e-6]
        full = lambda i, j: 0 <= i < len(us) - 1 and 0 <= j < len(ys) - 1 and not any(h[0] < (us[i] + us[i + 1]) / 2 < h[1] and h[2] < (ys[j] + ys[j + 1]) / 2 < h[3] for h in holes)
        J, L = set(joints), set(levels)
        for i in range(len(us) - 1):
            for j in range(len(ys) - 1):
                if not full(i, j): continue
                e = (us[i] in J or not full(i - 1, j), us[i + 1] in J or not full(i + 1, j), ys[j] in L or (j > 0 and not full(i, j - 1)), ys[j + 1] in L or not full(i, j + 1))
                for side in (-1, 1): s.panel(axis, at + side * t / 2, side, us[i], us[i + 1], ys[j], ys[j + 1], e, **kw)
        if mat == "concrete" and t >= .38:
            from castings import services
            services(s, axis, at, t, a0, a1, y0, y1, holes)
        core = t * .45                             # behind the joints it is dark, and no sky comes through
        for j in range(len(ys) - 1):
            i = 0
            while i < len(us) - 1:
                if not full(i, j): i += 1; continue
                k = i
                while full(k, j): k += 1
                for side in (-1, 1): q = at + side * (t / 2 - core); s.face([(us[i], ys[j], q), (us[k], ys[j], q), (us[k], ys[j + 1], q), (us[i], ys[j + 1], q)] if axis == "x" else [(q, ys[j], us[i]), (q, ys[j], us[k]), (q, ys[j + 1], us[k]), (q, ys[j + 1], us[i])], (0, 0, side) if axis == "x" else (side, 0, 0), "seal")
                i = k
        g = t / 2 - .03
        P = (lambda u, y, k: (u, y, at + k)) if axis == "x" else (lambda u, y, k: (at + k, y, u))
        N = (lambda du, dy: (du, dy, 0)) if axis == "x" else (lambda du, dy: (0, dy, du))
        if top: s.face([P(a0, y1, -g), P(a1, y1, -g), P(a1, y1, g), P(a0, y1, g)], (0, 1, 0), **kw)
        if ends:
            for u, d in ((a0, -1), (a1, 1)): s.face([P(u, y0, -g), P(u, y0, g), P(u, y1, g), P(u, y1, -g)], N(d, 0), **kw)
        for u0, u1, h0, h1 in holes:                                # the insides of the openings
            for u, d in ((u0, 1), (u1, -1)):
                if a0 < u < a1: s.face([P(u, h0, -g), P(u, h0, g), P(u, h1, g), P(u, h1, -g)], N(d, 0), **kw)
            if h1 < y1 - .01: s.face([P(u0, h1, -g), P(u1, h1, -g), P(u1, h1, g), P(u0, h1, g)], (0, -1, 0), **kw)
            if h0 > y0 + .01: s.face([P(u0, h0, -g), P(u1, h0, -g), P(u1, h0, g), P(u0, h0, g)], (0, 1, 0), **kw)
            if haunch and h1 < y1 - .01:
                k = min(haunch, (u1 - u0) * .2)
                for u, d in ((u0, 1), (u1, -1)): s.prism([(u, h1), (u + d * k, h1), (u, h1 - k)] if axis == "z" else [(u, h1), (u + d * k, h1), (u, h1 - k)], "z" if axis == "x" else "x", at - g, at + g, **kw)
            if frame and h1 < y1 - .3: s.frame(axis, at, t, u0, u1, h0, h1, y0, mat=frame, base=base)

    def frame(s, axis, at, t, u0, u1, h0, h1, y0, w=.22, out=.07, mat="steel", base=0.0):
        """A steel surround with cut corners on both faces of an opening."""
        put = "z" if axis == "x" else "x"
        k = .3
        foot = h0 if h0 > y0 + .01 else y0
        for side in (-1, 1):
            a, b = at + side * (t / 2 - .01), at + side * (t / 2 + out)
            for u, d in ((u0, -1), (u1, 1)):
                s.prism([(u, foot), (u + d * w, foot), (u + d * w, h1 + w - k), (u, h1)], put, a, b, mat=mat, base=base)
                s.prism([(u, h1), (u + d * w, h1 + w - k), (u + d * (w - k), h1 + w)], put, a, b, mat=mat, base=base)
            s.prism([(u0, h1), (u1, h1), (u1 + w - k, h1 + w), (u0 - w + k, h1 + w)], put, a, b, mat=mat, base=base)
            if foot > y0 + .01: s.prism([(u0 - w, foot - w), (u1 + w, foot - w), (u1 + w, foot), (u0 - w, foot)], put, a, b, mat=mat, base=base)

    # --- Small things ---
    def weed(s, a, b, out, base=0.0, high=.45, density=3.0, near=True):
        """Wrack along the foot of something from a to b (x, z), looking to `out` (x, z), with the silt that gathers under it. `high`
        .4 and more: it also hangs down from about twice that height, where there is something to hang from."""
        R, t = s.stack[-1]; p, q = (R @ np.array([v[0], base, v[1]], float) + t for v in (a, b)); o = R @ unit((out[0], 0, out[1])); o[1] = 0
        if np.linalg.norm((q - p)[[0, 2]]) > .12 and near: s.growth.append((p, q, unit(o), float(high), float(density)))

    def _behind(s, seg, box):
        """The large triangles near a segment, as corner and two sides."""
        P, lo, hi = seg; k = np.all((hi >= box[0]) & (lo <= box[1]), 1); q = P[k]; return q[:, 0], q[:, 1] - q[:, 0], q[:, 2] - q[:, 0]

    @staticmethod
    def _hit(tri, O, D, far):
        """How far it is from each O along D (one direction each, or one for all) to the nearest triangle, or inf."""
        A, U, V = tri; O = np.atleast_2d(O); D = np.broadcast_to(D, O.shape); out = np.full(len(O), np.inf)
        if not len(A): return out
        for i in range(0, len(O), 256):
            o, d = O[i:i + 256, None], D[i:i + 256, None]; h = np.cross(d, V[None]); det = (U[None] * h).sum(-1); inv = 1 / np.where(np.abs(det) < 1e-12, np.inf, det); e = o - A[None]
            x = (e * h).sum(-1) * inv; q = np.cross(e, U[None]); y = (d * q).sum(-1) * inv; t = (V[None] * q).sum(-1) * inv
            out[i:i + 256] = np.where((np.abs(det) > 1e-12) & (x >= -1e-4) & (y >= -1e-4) & (x + y <= 1.0001) & (t > 1e-3) & (t < far), t, np.inf).min(1)
        return out

    def _way(s, x, z):
        """0..1: how much is trodden here."""
        if not s.traffic: return 0.0
        if not hasattr(s, "_ways"): A = np.array([w[0] for w in s.traffic], float); s._ways = A, np.array([w[1] for w in s.traffic], float) - A
        A, d = s._ways; p = np.array([x, z]); f = np.clip(((p - A) * d).sum(1) / np.maximum((d * d).sum(1), 1e-9), 0, 1); return float(np.clip(1.7 - np.hypot(*(A + d * f[:, None] - p).T).min() / .9, 0, 1))

    def grow(s):
        """Hangs up all that `weed` asked for. Called by itself before a mesh is written or counted."""
        if s.grown: return
        s.grown = True; T = []
        for f in s.later: f()
        full = lambda: sum(sum(len(i) for i in v[3]) // 3 for v in s.parts.values()); wish = 0.0       # what the used edges may cost, so that something is left for the wrack
        for _, wear, (lo, hi, *_) in s.worn: d = hi - lo; wish += wear * (1.0 if d[1] < 3.2 else .3) * min(1.0, 14 / d.max()) * d.sum() * 3 * 21
        rest = s.limit - full() - 56 * len(s.worn); rest -= min(36000, 45 * sum(np.linalg.norm(q[1] - q[0]) for q in s.growth), max(rest, 0) * .55); fine = float(np.clip(rest / max(wish, 1), .08, 1)); s.fine = fine
        for at, wear, a in s.worn: s.stack.append(at); s.wear = wear * fine; s._worn(*a); s.stack.pop()
        s.wear = 1.0
        if not s.growth: return
        for (_, _, mat, near), (P, N, U, I) in s.parts.items():
            if near or mat in ("weed", "drift", "lamp"): continue
            p, i = np.vstack(P), np.concatenate(I).reshape(-1, 3); T.append(p[i])
        T = np.concatenate(T) if T else np.zeros((0, 3, 3)); seg = T, T.min(1), T.max(1)
        left = max(18000, s.limit - sum(sum(len(i) for i in v[3]) // 3 for v in s.parts.values())); s.stack.append((np.eye(3), np.zeros(3)))
        cells = []                                                   # half metres of wall: how much they would like to be overgrown
        for p, q, o, high, dense in s.growth:
            L = np.linalg.norm(q - p); t = (q - p) / L; g = at_random(*p, *q); n = max(1, round(L / .5)); tri = s._behind(seg, (np.minimum(p, q) - (1, .3, 1), np.maximum(p, q) + (1, high * 2.6 + .3, 1)))
            u = (np.arange(n) + .5) * L / n; at = p + t * u[:, None]; wall = s._hit(tri, at + o * .4 + (0, .10, 0), -o, .8)
            c = np.maximum(*(np.where(np.isfinite(s._hit(tri, at + o * .10 + (0, .35, 0), t * k, 1.1)), 1, 0) for k in (-1, 1)))      # an inner corner beside it
            ph = g.uniform(0, 6.28, 4); w = at @ t; patch = .5 + .32 * np.sin(w * 1.3 + ph[0]) * np.sin(w * .47 + ph[1]) + .20 * np.sin(w * 3.1 + ph[2]) + .10 * np.sin(w * .21 + ph[3])
            like = (patch + .30 * c + g.uniform(-.06, .06, n)) * np.clip(.7 + dense / 10, .75, 1.15) * (1 - .8 * np.array([s._way(a[0], a[2]) for a in at])) * np.isfinite(wall); cells.append((p, t, o, L / n, u, high, like, wall, tri, g, n))
        cost = lambda like, high, step: step * (10 + 330 * like if high >= .4 else 8 + 80 * like); every = sorted(((v, c[5], c[3]) for c in cells for v in c[6]), reverse=True); bar_, spent = .30, 0.0
        left = max(left - sum(c[3] * c[10] * 3 for c in cells), 15000); left = min(left, 22000)
        for v, h, st in every:                                       # the best places first, until the triangles are gone: thick there, bare elsewhere
            spent += cost(v, h, st)
            if spent > left or v < .30: bar_ = v; break
        s.share = bar_
        for p, t, o, step, u, high, like, wall, tri, g, n in cells: s._wrack(p, t, o, step, u, high, np.where(like >= bar_, np.clip(.35 + (like - bar_) * 1.6, 0, 1.1), 0), wall, tri, g, n)
        s.stack.pop()

    @staticmethod
    def _beard(out, c, t, o, w, l, g, slope=0.0, off=(.004, .03, .008), floor=None, rich=True, tip=.034, sway=0.0, least=5):
        """A clump of wrack: ribbons that hang side by side and over each other, long in the middle. c: its root on the wall, t: along
        the wall, o: away from it, `slope`: how far the wall comes forward for each metre down, `off`: how far it stands off at the root, in the
        middle and at the ends, or a function of the depth. What reaches the `floor` (a height) lies down on it."""
        P, N, U, I = out; n = int(np.clip(round(w / tip * 1.5), least, 20)); up = np.array([0, 1.0, 0]); u0 = v0 = 0.0; stand = off if callable(off) else (lambda d: np.interp(d / l, (0, .45, 1), off) + slope * d)
        def put(x, d, extra, turn, lift=0.0):
            q = c + t * (x + sway * d * d / l); y = q[1] - d; e = stand(d) + extra; flat = floor is not None and y < floor + .012
            if flat: e += (floor + .012 - y) * .8; y = floor + .007 + lift
            P.append(q * (1, 0, 1) + up * y + o * e); N.append(unit(o * (.25 if flat else 1) + up * (1 if flat else .12) + t * turn)); U.append((u0 + x, v0 - d)); return len(P) - 1
        for i in g.permutation(n):                               # ribbons side by side, not from one point: each with its own height, length and turn
            x = ((i + g.uniform(.1, .9)) / n - .5) * w; e = 1 - .45 * (x / w * 2) ** 2; d0 = l * (g.uniform(-.03, .10) + (.28 * g.random() if g.random() < .45 else 0)); long = max(l * e * g.uniform(.66, 1.10) - d0, .25 * l); q = tip * g.uniform(.24, .50); turn = g.uniform(-.55, .55); bend = g.normal(0, .10) * long; h = g.uniform(-.002, .010); u0, v0 = g.uniform(0, 1, 2)
            j = [put(x + bend * f * f + sg * q * k, d0 + long * f, h * f, turn + .3 * sg, .001 * (i % 5)) for f, k in (((0, .55), (.34, 1), (.72, .80)) if rich else ((0, .6), (.58, 1))) for sg in (-1, 1)]; z = put(x + bend, d0 + long, 0, turn, .001 * (i % 5))
            for r in range(0, len(j) - 2, 2): I += [(j[r], j[r + 2], j[r + 3]), (j[r], j[r + 3], j[r + 1])]
            I.append((j[-2], z, j[-1]))

    def _comb(s, P, N, U, T, near):
        """Tongues and strands of weed as a site drew them, made into clumps of fronds. What lies flat stays as it is."""
        who = np.arange(len(P))
        for _ in range(12):                                      # which triangles hang together
            m = who[T].min(1); new = who.copy()
            for k in range(3): np.minimum.at(new, T[:, k], m)
            new = new[new]
            if (new == who).all(): break
            who = new
        out = [], [], [], []; keep = []; jobs = []; up = np.array([0, 1.0, 0]); order = np.argsort(who[T[:, 0]], kind="stable"); T = T[order]; cut = np.flatnonzero(np.diff(who[T[:, 0]])) + 1
        for tri in np.split(T, cut) if len(T) else []:
            ids = np.unique(tri); V = P[ids]; n = N[ids].mean(0); h = np.ptp(V[:, 1])
            if abs(n[1]) > .75 * np.linalg.norm(n) or h < .06: keep.append(tri); continue
            o = unit((n[0], 0, n[2])); t = np.array([o[2], 0, -o[0]]); a, e, y = V @ t, V @ o, V[:, 1]; top = y > y.max() - .25 * h; low = y < y.max() - .6 * h; q = dict(o=o, t=t, a=a[top].mean(), w=np.ptp(a), y=y.max(), l=h, e=e[top].mean(), s=np.clip((e[low].mean() - e[top].mean()) / (.8 * h), -1, .12) if low.any() else 0.0, sw=(a[low].mean() - a[top].mean()) if low.any() else 0.0, k=1)
            j = jobs[-1] if jobs else None
            if j and j["o"] @ o > .95 and abs((a.mean()) - j["a"] - j["sw"]) < max(.10, .6 * j["w"]) and abs(q["y"] - (j["y"] - j["l"])) < .03: j["l"] += h; j["w"] = max(j["w"], q["w"]); continue      # goes on where the last one ended
            if j and j["o"] @ o > .95 and max(j["w"] / j["k"], q["w"]) < .13 and abs(q["a"] - j["a"]) < .13 and abs(q["y"] - j["y"]) < .16 and abs(q["e"] - j["e"]) < .12:      # strands side by side
                lo, hi = min(j["a"] - j["w"] / 2, q["a"] - q["w"] / 2), max(j["a"] + j["w"] / 2, q["a"] + q["w"] / 2); j.update(a=(lo + hi) / 2, w=hi - lo, y=max(j["y"], q["y"]), l=max(j["l"], h), k=j["k"] + 1); continue
            jobs.append(q)
        few = len(jobs) < 220; thin = s.ground_at is None      # ships out on the flats: many tongues, seen from farther away
        each = np.clip(1.6 * len(T) / 3 / max(len(jobs), 1), 2, 6)
        for j in jobs:
            c = j["t"] * j["a"] + j["o"] * j["e"] + up * j["y"]; g = at_random(*c, j["l"]); w = max(j["w"] * 1.08, min(.30, .85 * j["l"]) if j["k"] > 1 else .10); l = j["l"] * 1.04; off = (0.0, .012, .0)
            s._beard(out, c, j["t"], j["o"], w, l, g, j["s"], off, None, near and few and not thin and j["l"] > .42, max(w * 1.5 / each, .05) if thin else .029 if near and few else .040 if near else .06, np.clip(j["sw"], -.08, .08), 2 if thin else 5)
        A, B, C, I = (np.array(v, float).reshape(-1, k) for v, k in zip(out, (3, 3, 2, 3))); I = I.astype(int)
        if len(I): f = np.cross(A[I[:, 1]] - A[I[:, 0]], A[I[:, 2]] - A[I[:, 0]]); bad = (f * B[I[:, 0]]).sum(1) < 0; I[bad] = I[bad][:, ::-1]
        if keep: K = np.concatenate(keep); ids, inv = np.unique(K, return_inverse=True); I = np.vstack([I, inv.reshape(-1, 3) + len(A)]); A, B, C = np.vstack([A, P[ids]]), np.vstack([B, N[ids]]), np.vstack([C, U[ids]])
        return A, B, C, I

    def _crust(s, P, N, T):
        """Shells as a site scattered them, made into low crusts: where there was one, a few small ones sit against each other."""
        n = 11; k = len(P) // n
        if k * n != len(P): return P, N, np.c_[P[:, 0], P[:, 1]] % .4 / 2 + (.03, .55), T
        c = P.reshape(k, n, 3)[:, 10]; o = N.reshape(k, n, 3)[:, 10]; o = o / np.linalg.norm(o, axis=1, keepdims=True); r = np.linalg.norm(P.reshape(k, n, 3)[:, 0] - c, axis=1); g = at_random(*c.mean(0), k); A, B, C, I = [], [], [], []
        near_ = np.array([((np.abs(c - q) < .16).all(1)).sum() for q in c]); mid = np.array([c[(np.abs(c - q) < .16).all(1)].mean(0) for q in c])
        for q, u, z, m, e in zip(c, o, r, near_, mid):
            if m < 5: continue                                    # loners look like paint
            a = unit(np.cross((0, 1, 0) if abs(u[1]) < .9 else (1, 0, 0), u)); b = np.cross(u, a); q = q + (e - q) * .5; z = min(z, .015); q = q - u * z * .5
            for _ in range(3):
                x, y = g.normal(0, 1.0 * z, 2); w = z * g.uniform(.35, .72); h = w * g.uniform(.45, .85); f = q + a * x + b * y; p = g.uniform(0, 6.28); d = [a * math.cos(p + i * math.tau / 5) + b * math.sin(p + i * math.tau / 5) for i in range(5)]; i0 = len(A); at = g.uniform(.03, .47), g.uniform(.03, .47) + .5
                A += [f + v * w - u * .002 for v in d] + [f + u * h]; B += [unit(v + u * .55) for v in d] + [u]; C += [(at[0] + w / 2 * math.cos(p + i * math.tau / 5), at[1] + w / 2 * math.sin(p + i * math.tau / 5)) for i in range(5)] + [at]; I += [(i0 + i, i0 + (i + 1) % 5, i0 + 5) for i in range(5)]
        if not A: return np.zeros((0, 3)), np.zeros((0, 3)), np.zeros((0, 2)), np.zeros((0, 3), int)
        return np.array(A), np.array(B), np.array(C), np.array(I)

    def _wrack(s, p, t, o, step, u, high, much, wall, tri, g, n):
        """Clumps that hang over each other like thatch, others at the foot with their ends on the ground, and silt in the corner."""
        up = np.array([0, 1.0, 0]); L = step * n; hang = high >= .4; out = [], [], [], []; jobs = []      # (along, height it hangs from, width, length)
        for i in range(n):
            if not np.isfinite(wall[i]) or much[i] <= 0: continue
            k = much[i] * step
            if hang:
                rim = high * (.55 + .95 * much[i] ** 1.5)
                for _ in range(g.poisson(k * 9)): f = g.uniform(0, 1) ** .8; jobs.append((u[i] + g.uniform(-.6, .6) * step, .12 + max(rim - .12, .05) * f * g.uniform(.85, 1.1), g.uniform(.12, .26), g.uniform(.24, .48) * (.7 + .5 * f)))
            for _ in range(g.poisson(k * (4 if hang else 6))): jobs.append((u[i] + g.uniform(-.6, .6) * step, g.uniform(.06, .17), g.uniform(.14, .28), g.uniform(.18, .36)))
        jobs.sort(key=lambda q: q[1])                                # the upper over the lower
        if jobs:
            J = np.array(jobs); rows = 4; frac = np.array([0, .34, .7, 1.0]); J[:, 0] = np.clip(J[:, 0], .06, L - .06); y = np.maximum(J[:, 1, None] - J[:, 3, None] * frac, .012); O = p + t * J[:, 0, None, None] + up * y[..., None] + o * .4
            d = .4 - s._hit(tri, O.reshape(-1, 3), -o, .75).reshape(len(J), rows)       # where the wall is behind each of them
            for j, (x, h0, w, l) in enumerate(J):
                if not np.isfinite(d[j, 0]): continue
                e = np.where(np.isfinite(d[j]), d[j], d[j, 0]); e = np.maximum.accumulate(e) if h0 < .2 else e; w = min(w, 2 * min(x, L - x) + .04); base = .003 + .0012 * (j % 9)
                s._beard(out, p + t * x + up * h0, t, o, w, l, g, off=lambda q, e=e, l=l, b=base: np.interp(q, frac * l, e) + b + .022 * min(1, q / l * 2.5) * (1 - .5 * q / l), floor=p[1], rich=False, tip=.024, sway=g.normal(0, .04))
        if out[0]:
            P, N, U = (np.array(v) for v in out[:3]); I = np.array(out[3]); c = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]]); bad = (c * N[I[:, 0]]).sum(1) < 0; I[bad] = I[bad][:, ::-1]; s._own(P, N, U, I, "weed", True)
        # silt in the corner, trodden thin where the way is
        if not np.isfinite(wall).any(): return
        m = int(L / .50) + 2; x = np.linspace(0, L, m); x[1:-1] += g.uniform(-.3, .3, m - 2) * L / m; at = p + t * x[:, None].clip(.01, L - .01); e = .4 - s._hit(tri, at + up * .05 + o * .4, -o, .75); soft = s._soft(*(p + t * L / 2 + o * .2)[[0, 2]], p[1]); ph = g.uniform(0, 6.28, 3); w0 = at @ t
        w = .075 + .075 * np.sin(w0 * 1.1 + ph[0]) + .05 * np.sin(w0 * 2.7 + ph[1]) + .03 * np.sin(w0 * 7.1 + ph[2]) + g.uniform(-.03, .03, m) + .16 * g.random(m) ** 5 + .10 * np.interp(x, u, much); w *= np.clip(np.minimum(x, L - x) / .35, 0, 1); ok = np.isfinite(e) & (w > .045); e = np.where(ok, e, 0); w = np.maximum(w, .004)
        C = p + t * x[:, None] + o * e[:, None]; under = np.isfinite(s._hit(tri, C + o * (w + .02)[:, None] + up * .12, -up, .20))
        if s.ground_at is not None: under |= np.array([(lambda q: q is not None and abs(q[0] - p[1]) < .08)(s.ground_at(c[0] + o[0] * (d + .02), c[2] + o[2] * (d + .02))) for c, d in zip(C, w)])
        ok &= under; rows = [(C - o * .01 + up * (w * .17 + .004)[:, None], unit(up + o * .35)), (C + o * w[:, None] + up * .0015, up)]
        if soft == "drift": rows = [(C - o * .01 + up * (w * .17 + .026)[:, None], unit(up + o * .35)), (C + o * (w * 1.9 + .05)[:, None] + up * .022, up)]      # ends raggedly on the floor, like a heap (rim)
        P = np.vstack([r[0] for r in rows]); N = np.vstack([np.repeat(r[1][None], m, 0) for r in rows]); W, H = MATERIALS[soft]; I = [z for i in range(m - 1) if ok[i] or ok[i + 1] for r in (0,) for z in (r + i, r + m + i, r + m + i + 1, r + i, r + m + i + 1, r + i + 1) if np.isfinite(e[i] + e[i + 1]) and under[i] and under[i + 1]]
        if not I: return
        I = np.array(I).reshape(-1, 3); c = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]]); bad = c[:, 1] < 0; I[bad] = I[bad][:, ::-1]; s._own(P, N, np.c_[np.repeat((.30, 1.0), m), np.tile(w0, 2) / 4] if soft == "drift" else np.c_[P[:, 0] / W, -P[:, 2] / H], I, "rim" if soft == "drift" else soft, True)

    def _soft(s, x, z, y=0.0, mat="silt"):
        """What silt looks like here (x, z in the site's own coordinates): like what lies round it on open ground, dry and pale on a floor."""
        if s.ground_at is None or mat not in ("silt", "sand"): return mat
        q = s.ground_at(x, z); return mat if q is not None and abs(q[0]) < .01 and abs(y) < .06 and q[1] in ("silt", "sand", "deep", "road") else "drift"

    def _pool(s, c, mat, h):
        """On a cast floor a pool is the floor itself, wet: black mud would end in a hard line there."""
        q = s.ground_at(c[0], c[2]) if s.ground_at is not None else None
        return "floor" if h < .1 and q is not None and abs(q[0] - c[1]) < .06 and q[1] in ("floor", "floor_in") else mat

    def heap(s, x, z, rx, rz, h, y=0.0, mat="silt", yaw=0.0, sides=16, rings=4, near=False):
        """A low drift with an uneven edge. It thins out to nothing, in tongues, with crumbs round it. On open ground only a high one: the
        land has its own sand and silt, and a flat patch on it shows as a patch."""
        ph = s.rng.uniform(0, 6.28, 3); pos, uv, idx = [], [], []; R, o = s.stack[-1]; c = R @ np.array([x, y, z], float) + o; g = at_random(*c, rx, rz); mat = s._pool(c, mat, h) if mat == "deep" else s._soft(c[0], c[2], c[1], mat)
        if mat in ("silt", "sand", "drift") and s.open_at is not None and abs(c[1]) < .06 and s.open_at(c[0], c[2]):
            if h < .24: return
            mat = "drift"
        was = mat
        if mat == "silt" and min(rx, rz) > .45 and .04 <= h < 1.2: mat = "drift"      # silt has no hem of its own: it ended in a line
        near = near or (was == "drift" and h < .3)
        rim = mat == "drift" and h < 1.2 and min(rx, rz) > .45
        w, k0 = MATERIALS[mat]; ca, sa = math.cos(math.radians(yaw)), math.sin(math.radians(yaw)); big = max(rx, rz); hem = mat not in ("weed", "deep") and big > .3 and not rim
        sides = int(np.clip(math.tau * (rx + rz) / 2 / .5, 9, 22)) if hem else sides; rings = 3 if big < 1.2 else rings; pool = mat in ("deep", "floor") and big > .8 and h < .1
        if rim: sides = int(np.clip(math.tau * (rx + rz) / 2 / .42, 16, 40))
        if pool: sides, rings, q = max(sides, 44), 3, g.uniform(0, 6.28, 4)
        shape = lambda a, f: 1 + .16 * math.sin(2 * a + ph[0]) + .11 * math.sin(3 * a + ph[1]) + .09 * f * math.sin(5 * a + ph[2])
        put = lambda a, f: (lambda px, pz: (x + px * ca - pz * sa, z + px * sa + pz * ca))(rx * f * math.cos(a), rz * f * math.sin(a))
        thin = min(.016, h * .3)                                 # above, and 12 mm below at its rim: steep enough that the two grounds do not lie in one another
        for i in range(rings + 1):
            f = (0, .5, .8, 1)[i] if pool else i / rings
            for j in range(sides):
                a = j * math.tau / sides; X, Z = put(a, f * shape(a, f) * (.94 if hem and i == rings else 1) * (1 + f * sum(e * math.sin(k * a + b) for k, b, e in zip((4, 7, 11, 17), q, (.07, .06, .05, .035))) if pool else 1))
                pos.append((X, y + h * (1 - f * f) ** 1.7 * (1 + .30 * f * math.sin(3 * a + ph[1]) + .22 * f * math.sin(7 * f + 2 * a + ph[2])) + (thin if hem else .012 if rim else -.03) * (i == rings), Z)); uv.append((X / w, -Z / k0))
        n = rings + 1
        if hem:                                                  # tongues of it, down to nothing
            M = int(np.clip(math.tau * (rx + rz) / 2 / .19, 12, 30)); q = g.uniform(0, 6.28, 5); amp = min(1.0, .5 / big) ** .5; lobes = [(k, q[i], h_) for i, (k, h_) in enumerate(((5, .075), (8, .055), (13, .040), (21, .025)))]
            for j in range(M):
                a = (j + g.uniform(-.25, .25)) * math.tau / M; f = shape(a, 1) * (1 + amp * (.13 + sum(h_ * math.sin(k * a + p_) for k, p_, h_ in lobes) + .10 * g.random() ** 4)); X, Z = put(a, max(f, shape(a, 1) * .97)); pos.append((X, y - .012, Z)); uv.append((X / w, -Z / k0))
        P = np.array(pos); N = np.zeros_like(P)
        T = [q for i in range(n - 1) for j in range(sides) for a, b in ((i * sides + j, i * sides + (j + 1) % sides),) for q in ((a, b, b + sides), (a, b + sides, a + sides))]
        if hem:                                                  # the last ring to the rim, as the angles run
            i = j = 0; r0, r1 = rings * sides, n * sides
            while i < sides or j < M:
                if j >= M or (i < sides and (i + 1) / sides <= (j + 1) / M): T.append((r0 + i % sides, r0 + (i + 1) % sides, r1 + j % M)); i += 1
                else: T.append((r0 + i % sides, r1 + (j + 1) % M, r1 + j % M)); j += 1
        for t in T:
            q = np.cross(P[t[1]] - P[t[0]], P[t[2]] - P[t[0]])
            if q[1] < 0: t, q = t[::-1], -q
            if np.linalg.norm(q) > 1e-9: idx += t
            for v in t: N[v] += q
        N += (0, 1e-6, 0); N /= np.linalg.norm(N, axis=1, keepdims=True); N[:sides] = unit(N[:sides].mean(0))
        if pool: v = P[-sides:] - P[:sides].mean(0); v[:, 1] = 0; N[-sides:] = unit(unit(v) * .21 + (0, .978, 0))      # its rim leans as far as water still lies: puddles end softly
        s._own(P, N, uv, idx, mat, near)
        if not rim: return
        # its hem: a strip whose picture (textures.rim) ends raggedly in whatever floor it lies on
        out = min(.62, .34 * big); rows = ((1, 0), (.5, .22), (0, .46), (None, 1.0)); X, U = [], []; way = 0; last = None; up = g.uniform(.046, .054)      # over the wet lanes of a floor; settle.lift takes it over the rest
        for j in range(sides + 1):
            a = j * math.tau / sides; r1 = math.hypot(rx * math.cos(a), rz * math.sin(a)); p = put(a, shape(a, 1)); way += math.dist(p, last) if last else 0; last = p
            for f, u in rows:
                f = 1 - f * min(.24, .5 / r1) if f is not None else 1 + out * (1 + .35 * math.sin(3 * a + ph[0]) + .25 * math.sin(7 * a + ph[1])) / r1; c_ = min(f, 1.0); q = put(a, f * shape(a, c_))
                X.append((q[0], y + max(h * (1 - c_ * c_) ** 1.7 * (1 + .30 * c_ * math.sin(3 * a + ph[1]) + .22 * c_ * math.sin(7 * c_ + 2 * a + ph[2])), 0) + (up + .003 if u < 1 else up), q[1])); U.append((u, way / 4))
        X, k = np.array(X), len(rows); q = X.reshape(sides + 1, k, 3); n = np.cross(np.gradient(q, axis=0), np.gradient(q, axis=1)); n *= np.where(n[..., 1:2] < 0, -1, 1); n = n / np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-9); n[0] = n[-1] = (n[0] + n[-1]) / np.maximum(np.linalg.norm(n[0] + n[-1], axis=1, keepdims=True), 1e-9)
        I = [v for j in range(sides) for i in range(k - 1) for b in (j * k + i,) for v in (b, b + 1, b + k + 1, b, b + k + 1, b + k)]; t = np.array(I).reshape(-1, 3); bad = np.cross(X[t[:, 1]] - X[t[:, 0]], X[t[:, 2]] - X[t[:, 0]])[:, 1] < 0; t[bad] = t[bad][:, ::-1]
        s._own(X, n.reshape(-1, 3), U, t.reshape(-1).tolist(), "rim", True)

    def _crumb(s, x, y, z, r, mat, g, sides=5, high=.12):
        """A thin flat piece of something soft, lying loose."""
        w, k = MATERIALS[mat]; a = np.arange(sides) * math.tau / sides + g.uniform(0, 6); q = r * g.uniform(.5, 1.15, sides); st = g.uniform(.6, 1.6); P = np.vstack([(x, y + min(.014, r * high), z), np.c_[x + np.cos(a) * q * st, np.full(sides, y - .001), z + np.sin(a) * q / st]])
        N = np.vstack([(0, 1, 0), np.c_[np.cos(a) * .35, np.ones(sides), np.sin(a) * .35] / 1.06]); s._own(P, N, np.c_[P[:, 0] / w, -P[:, 2] / k], [i for j in range(sides) for i in (0, 1 + (j + 1) % sides, 1 + j)], mat, True)

    def spall(s, at, n, r, bars=2):
        """A place where the skin of a wall came off: broken stones in a shallow hollow, and the bars that were behind it. `at` on the wall."""
        n = unit(n); a = unit(np.cross((0, 1, 0), n)); at = np.asarray(at, float); R, o = s.stack[-1]; g = at_random(*(R @ at + o), r); m = 11; t = np.arange(m) * math.tau / m; q = r * g.uniform(.6, 1.1, m); d = np.cos(t)[:, None] * a * .75 + np.sin(t)[:, None] * np.array([0, 1.0, 0])
        P = np.vstack([at + n * .004, at + d * (q * .62)[:, None] + n * .005, at + d * q[:, None] + n * .003]); N = np.vstack([n, np.array([unit(n * 1.6 - v * .5) for v in d]), np.array([unit(n - v * 1.5) for v in d])]); T = [(0, 1 + i, 1 + (i + 1) % m) for i in range(m)] + [z for i in range(m) for z in ((1 + i, 1 + m + i, 1 + m + (i + 1) % m), (1 + i, 1 + m + (i + 1) % m, 1 + (i + 1) % m))]
        s.bits(P, T, n, "broken", True, N)
        for i in range(bars): x = (i - (bars - 1) / 2) * .17 + g.uniform(-.02, .02); h = r * math.sqrt(max(.05, 1 - (x / (r * .8)) ** 2)) * .92; s.tube([at + a * x - (0, h, 0) + n * .001, at + a * (x + g.uniform(-.01, .01)) + n * g.uniform(.010, .022), at + a * x + (0, h, 0) + n * .001], .008, 4, "steel", True)
        if r > .22: s.tube([at - a * r * .62 + n * .004 + (0, .05, 0), at + a * r * .62 + n * .010 + (0, .05, 0)], .007, 4, "steel", True)

    def litter(s, x, z, r, n, y=0.0, kind="mixed", size=1.0, squeeze=1.0, yaw=0.0):
        """What the tide left lying: `n` small things within `r` metres of (x, z), closer together toward the middle, seen from near only.
        kind: shells, pebbles, wrack, casts (worms), bits (broken concrete) or mixed; y: a height, or a function (x, z) -> height; size:
        1 is life size; squeeze below 1 makes a line of it (a tide mark) that runs along `yaw`. Up to 9 triangles each."""
        if not 0 <= squeeze <= 1: raise ValueError("litter squeeze must be a fraction of the patch radius")
        R, o = s.stack[-1]; g = at_random(*(R @ np.array([x, 0, z], float) + o), r, n); ca, sa = math.cos(math.radians(yaw)), math.sin(math.radians(yaw)); Y = y if callable(y) else lambda *_: y
        kinds = dict(mixed=("shells", "shells", "pebbles", "pebbles", "wrack", "casts"), tide=("wrack", "wrack", "shells", "pebbles")).get(kind, (kind,)); knots = g.normal(0, .45, (max(2, n // 9), 2))
        for _ in range(n):
            c = knots[g.integers(len(knots))] + g.normal(0, .16, 2) if g.random() < .75 else g.normal(0, .55, 2); c = c * min(1, 1 / max(np.hypot(*c), 1e-6)); c = c * (r, r * squeeze); X, Z = x + c[0] * ca + c[1] * sa, z - c[0] * sa + c[1] * ca; h = Y(X, Z); what = kinds[g.integers(len(kinds))]; a0 = g.uniform(0, 6.28)
            if what == "wrack": s._tuft(X, h, Z, g.uniform(.07, .24) * size, g)
            elif what == "casts":
                for q in range(2): u = g.uniform(.012, .026) * size; s._crumb(X + q * u, h, Z + g.uniform(-1, 1) * u, u, s._soft(*(R @ np.array([X, h, Z]) + o)[[0, 2, 1]]), g, 5, .75)
            else:
                u = (g.uniform(.012, .034) if what == "shells" else g.uniform(.015, .06) if what == "pebbles" else g.uniform(.03, .10)) * size; m = 5 if what != "bits" else 4; a = a0 + np.arange(m) * math.tau / m + g.uniform(-.3, .3, m); q = u * g.uniform(.7, 1.2, m); st = g.uniform(.65, 1.0); top = u * (.45 if what == "shells" else g.uniform(.6, 1.0)); off = g.uniform(-.35, .35, 2) * u
                P = np.vstack([(X + off[0], h + top, Z + off[1]), np.c_[X + np.cos(a) * q, h + g.uniform(-.1, .25, m) * top * (what != "shells"), Z + np.sin(a) * q * st]]); N = np.vstack([(0, 1, 0), np.c_[np.cos(a), np.full(m, .75 if what != "bits" else .35), np.sin(a)] / 1.25]); s.bits(P, [(0, 1 + (i + 1) % m, 1 + i) for i in range(m)], (0, 1, 0), dict(shells="shell", pebbles="stone", bits="broken")[what], True, N)

    def _tuft(s, x, y, z, r, g):
        """A torn piece of wrack, lying flat."""
        m = int(g.integers(5, 8)); a = np.sort(g.uniform(0, math.tau, m)) ; P, N, U, I = [(x, y + .012 + r * .08, z)], [(0, 1, 0)], [g.uniform(0, 1, 2)], []
        for i in range(m):
            l, w = r * g.uniform(.5, 1.3), r * g.uniform(.10, .22); d = np.array([math.cos(a[i]), 0, math.sin(a[i])]); t = np.array([-d[2], 0, d[0]]); c = np.array([x, y, z]); bend = t * g.normal(0, .3) * l; k = len(P)
            P += [c + d * l * .5 - t * w + (0, .010, 0), c + d * l * .5 + t * w + (0, .012, 0), c + d * l + bend + (0, .003, 0)]; N += [unit((0, 1, 0) - t * .4), unit((0, 1, 0) + t * .4), unit((0, 1, 0) + d * .4)]; U += [U[0] + (0, l * .5), U[0] + (w * 2, l * .5), U[0] + (w, l)]; I += [0, k + 1, k, k, k + 1, k + 2]
        P = np.array(P); I = np.array(I).reshape(-1, 3); c = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]]); I[c[:, 1] < 0] = I[c[:, 1] < 0][:, ::-1]; s._own(P, N, U, I, "weed", True)

    def rebar(s, x, y, z, n, along, out, length=.6, r=.011):
        """Bent bars out of a broken edge: `n` of them along `along` (metres on x or z) toward `out` (x, y, z)."""
        o = np.asarray(out, float); ax = np.array([1, 0, 0]) if along[0] == "x" else np.array([0, 0, 1])
        for i in range(n):
            p = np.array([x, y, z]) + ax * along[1] * (i + s.rng.uniform(.2, .8)) / n; l = length * s.rng.uniform(.5, 1.2); d = unit(o + s.rng.uniform(-.25, .25, 3)); drop = np.array([0, -1, 0]) * s.rng.uniform(.1, .7)
            s.tube([p - d * .05, p + d * l * .5, p + d * l * .8 + drop * l * .3, p + d * l * .95 + drop * l * .7], r, 4, "steel", True)

    def rubble(s, x, z, r, n, y=0.0, size=(.08, .3), near=True):
        """Loose lumps of broken concrete with crumbs between them. As for litter, y can be a function of x and z."""
        for _ in range(n):
            a, d = s.rng.uniform(0, 6.28), r * s.rng.uniform(0, 1) ** .62; w = s.rng.uniform(*size, 2); w *= .55 + .7 * s.rng.uniform(0, 1) ** 2; h = min(.22, s.rng.uniform(.45, .9) * w.min())
            X, Z = x + d * math.cos(a), z + d * math.sin(a)
            s.lump(X, y(X, Z) if callable(y) else y, Z, w[0], w[1], h, s.rng.uniform(0, 360), near)
        s.litter(x, z, r * 1.1, int(n * .5), y, "bits")

    def lump(s, x, y, z, w, d, h, yaw=0.0, near=True):
        """A piece of broken concrete with no two sides alike: some of its faces were cast, the others show the stones."""
        s.push(x, y, z, yaw); R, o = s.stack[-1]; g = at_random(*o, w, d); m = int(g.integers(4, 7)); a = np.arange(m) * math.tau / m + g.uniform(-.35, .35, m); e = g.uniform(.75, 1.1, m); k = g.uniform(.5, .95, m); lift = g.uniform(-.25, .12, m) * h
        low = np.c_[np.cos(a) * e * w / 2, np.full(m, -.02), np.sin(a) * e * d / 2]; c = g.uniform(-.1, .1, 2) * w; top = np.c_[np.cos(a) * e * k * w / 2 + c[0], h + lift, np.sin(a) * e * k * d / 2 + c[1]]
        n = np.zeros(3)
        for i in range(1, m - 1): q = np.cross(top[i] - top[0], top[i + 1] - top[0]); n += q if q[1] > 0 else -q
        T = [(0, i, i + 1) for i in range(1, m - 1)]
        if g.random() < .5 and max(w, d) > .12: s.sheet(top, T, unit(n), style="clean", near=near)
        else: s.bits(top, T, unit(n), "broken", near)
        for i in range(m): j = (i + 1) % m; q = np.array([low[i], low[j], top[j], top[i]]); f = np.cross(q[1] - q[0], q[3] - q[0]); f = f if f @ (np.cos(a[i]) + np.cos(a[j]), .2, np.sin(a[i]) + np.sin(a[j])) > 0 else -f; s.bits(q, [(0, 1, 2), (0, 2, 3)], f, "broken", near)
        s.pop()

    # --- Out ---
    def triangles(s, near=None): s.grow(); return sum(sum(len(i) for i in v[3]) // 3 for k, v in s.parts.items() if near is None or k[3] == near)

    def look(s, m, tex):
        """The glTF material called `m`; tex("name.jpg") adds a picture."""
        if m == "uplands_pine":
            return dict(name=m, alphaMode="MASK", alphaCutoff=.36,
                        pbrMetallicRoughness=dict(baseColorTexture=tex(m + "_cutout.png"),
                                                  metallicRoughnessTexture=tex(m + "_mr.jpg"),
                                                  metallicFactor=0, roughnessFactor=1),
                        normalTexture=tex(m + "_n.jpg"))
        if m == "rim": return dict(name=m, alphaMode="BLEND", pbrMetallicRoughness=dict(baseColorFactor=[1, 1, 1, .995], baseColorTexture=tex("rim.png"), metallicRoughnessTexture=tex("rim_mr.jpg"), metallicFactor=0, roughnessFactor=1), normalTexture=tex("rim_n.jpg"))
        if m in PLAIN:
            q = PLAIN[m]; d = dict(name=m, pbrMetallicRoughness=dict(baseColorFactor=[*q["color"], 1], metallicFactor=0, roughnessFactor=q["rough"]))
            if "glow" in q: d["emissiveFactor"] = list(q["glow"]); d["extensions"] = dict(KHR_materials_emissive_strength=dict(emissiveStrength=q["strength"]))
            return d
        return dict(name=m, pbrMetallicRoughness=dict(baseColorTexture=tex(m + ".jpg"), metallicRoughnessTexture=tex(m + "_mr.jpg"), metallicFactor=1 if m in METAL else 0, roughnessFactor=1), normalTexture=tex(m + "_n.jpg"))

    def write(s, path):
        s.grow()
        from settle import settle
        settle(s)                                            # no two faces in one plane
        used = sorted({k[2] for k in s.parts}); bin_, views, acc, meshes, nodes, mats, images, textures = bytearray(), [], [], [], [], [], [], []
        def view(a, target):
            while len(bin_) % 4: bin_.append(0)
            views.append(dict(buffer=0, byteOffset=len(bin_), byteLength=a.nbytes, target=target)); bin_.extend(a.tobytes()); return len(views) - 1
        def tex(uri): images.append(dict(uri=TEXTURES + uri)); textures.append(dict(source=len(images) - 1, sampler=0)); return dict(index=len(textures) - 1)
        for m in used: mats.append(s.look(m, tex))
        for (ix, iz, m, near), (P, N, U, I) in sorted(s.parts.items()):
            P, N, U, I = np.vstack(P).astype("<f4"), np.vstack(N).astype("<f4"), np.vstack(U).astype("<f4"), np.concatenate(I)
            I = I.astype("<u2" if len(P) < 65536 else "<u4")
            a = len(acc)
            acc.append(dict(bufferView=view(P, 34962), componentType=5126, count=len(P), type="VEC3", min=P.min(0).tolist(), max=P.max(0).tolist()))
            acc.append(dict(bufferView=view(N, 34962), componentType=5126, count=len(N), type="VEC3")); acc.append(dict(bufferView=view(U, 34962), componentType=5126, count=len(U), type="VEC2"))
            acc.append(dict(bufferView=view(I, 34963), componentType=5123 if I.dtype == "<u2" else 5125, count=len(I), type="SCALAR"))
            name = f"{'n' if near else 'c'}{ix}_{iz}_{m}"
            meshes.append(dict(name=name, primitives=[dict(attributes=dict(POSITION=a, NORMAL=a + 1, TEXCOORD_0=a + 2), indices=a + 3, material=used.index(m))])); nodes.append(dict(name=name, mesh=len(meshes) - 1))
        while len(bin_) % 4: bin_.append(0)
        doc = dict(asset=dict(version="2.0", generator="wrackline tools/env"), scene=0, scenes=[dict(nodes=list(range(len(nodes))))], nodes=nodes, meshes=meshes, materials=mats, accessors=acc, bufferViews=views, buffers=[dict(byteLength=len(bin_))],
                   samplers=[dict(magFilter=9729, minFilter=9987, wrapS=10497, wrapT=10497)])
        if images: doc.update(images=images, textures=textures)
        if any("extensions" in m for m in mats): doc["extensionsUsed"] = ["KHR_materials_emissive_strength"]
        j = json.dumps(doc, separators=(",", ":")).encode(); j += b" " * (-len(j) % 4)
        path = Path(path); path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(struct.pack("<III", 0x46546C67, 2, 28 + len(j) + len(bin_)) + struct.pack("<II", len(j), 0x4E4F534A) + j + struct.pack("<II", len(bin_), 0x004E4942) + bytes(bin_))
        return len(nodes)
