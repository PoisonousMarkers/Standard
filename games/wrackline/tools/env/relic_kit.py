"""Shapes for the machines and gear that this world left on the flats (relic_models.py), and the one picture they all share.

Metres, +Y up, y = 0 the silt they lie in; front to -Z. The language is that of the robots: pale chamfered plates that stand off a dark
frame with thin gaps between them, slate for the second plates, graphite drums and steel rams where something moves.

All of it is one material with one picture of bands (`BANDS`), each 8 m long and wrapping along u, so a piece is one draw. What is painted
takes its v from the height over the silt: the weed, the crusts and the runs of the tide go on over every plate at one level, however it lies.
"""
import json, math, struct, zlib
import numpy as np

W = 2048; PPM = W / 8.0                                               # the picture's side; pixels a metre
_rows = dict(low=704, high=320, top=320, slate=192, mech=160, mud=128, steel=96, rubber=48, edge=24, edge2=16, black=12, weed=28)
BANDS = {}; _y = 0
for _k, _h in _rows.items(): BANDS[_k] = (_y, _h); _y += _h
assert _y <= W
TALL = 704 / PPM                                                      # m of wall in "low"


def unit(v): v = np.asarray(v, float); return v / max(np.linalg.norm(v), 1e-9)
def V(*a): return np.array(a, float)


def turn(yaw=0.0, pitch=0.0, roll=0.0):
    """Roll about z, then pitch about x, then yaw about y, in degrees."""
    a, b, c = (math.radians(k) for k in (yaw, pitch, roll))
    return np.array([[math.cos(a), 0, math.sin(a)], [0, 1, 0], [-math.sin(a), 0, math.cos(a)]]) @ np.array([[1, 0, 0], [0, math.cos(b), -math.sin(b)], [0, math.sin(b), math.cos(b)]]) @ np.array([[math.cos(c), -math.sin(c), 0], [math.sin(c), math.cos(c), 0], [0, 0, 1]])


def inset(P, n, d):
    """A flat polygon drawn in by d on every side."""
    P = np.asarray(P, float); k = len(P); out = []
    for i in range(k):
        a, b = unit(P[i] - P[i - 1]), unit(P[(i + 1) % k] - P[i]); na, nb = np.cross(n, a), np.cross(n, b); m = na + nb; f = m @ na; out.append(P[i] + m * d / max(f, .35))
    return np.array(out)


class Kit:
    def __init__(s, seed=1, far=False):
        s.g = np.random.default_rng(seed); s.far = far; s.stack = [(np.eye(3), np.zeros(3))]; s.out = {}; s.cols = []; s.id = 0

    # --- where ---
    def push(s, at=(0, 0, 0), yaw=0.0, pitch=0.0, roll=0.0, scale=1.0): R, t = s.stack[-1]; s.stack.append((R @ turn(yaw, pitch, roll) * scale, R @ np.asarray(at, float) + t))
    def pop(s): s.stack.pop()
    def world(s, p): R, t = s.stack[-1]; return np.asarray(p, float) @ R.T + t
    def col(s, x, y, z, w, h, d, yaw=0.0): s.cols.append((x, y, z, w, h, d, yaw))   # the middle of its foot, in the piece's own place

    # --- faces ---
    def poly(s, P, mat, N=None, n=None):
        """A convex polygon, counterclockwise from outside; n: roughly the way it looks, to settle that."""
        P = np.asarray(P, float); a = np.zeros(3)
        for i in range(1, len(P) - 1): a += np.cross(P[i] - P[0], P[i + 1] - P[0])
        if np.linalg.norm(a) < 1e-10: return
        if n is not None and a @ np.asarray(n, float) < 0: P, a = P[::-1], -a; N = None if N is None else np.asarray(N)[::-1]
        a = unit(a); N = np.repeat(a[None], len(P), 0) if N is None else np.asarray(N, float); R, t = s.stack[-1]; P = P @ R.T + t; N = N @ R.T; N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
        s._map(P, N, unit(R @ a), mat)

    def _add(s, mat, P, N, U): s.out.setdefault("lamp" if mat == "lamp" else "relic", []).append((P, N, U))

    def _map(s, P, N, a, mat):
        """Finds the place in the picture."""
        if P[:, 1].max() < -.9: return                               # deep in the sand
        if mat == "lamp": return s._add(mat, P, N, np.zeros((len(P), 2)))
        r = (zlib.crc32(f"{s.id} {mat} {a.round(1) + 0.0}".encode()) % 9973) / 9973; level = abs(a[1]) > .72; h = P[:, 1]; k = mat
        if level: u, v = P[:, 0], P[:, 2]; k = dict(shell="top").get(mat, mat)
        else: t = unit((a[2], 0, -a[0])); u, v = P @ t, h
        if mat == "shell" and not level:
            if h.min() > TALL - .4: k = "high"
            elif h.max() <= TALL: return s._band("low", P, N, u / 8 + r, np.maximum(h, 0.02))
            else:
                for q in s._cut(P, N, u, h, TALL): s._band("low" if q[3].max() <= TALL + 1e-6 else "high", q[0], q[1], q[2] / 8 + r, np.maximum(q[3], .02) if q[3].max() <= TALL + 1e-6 else q[3] - TALL, True)
                return
        if mat in ("mech", "steel") and h.mean() < .55 or mat in ("edge", "edge2") and h.mean() < 1.0 + .5 * r - .25: k = mat = "mud"
        H = BANDS[k][1] / PPM; lo, hi = v.min(), v.max()
        if mat in ("edge", "edge2", "black", "weed"):                  # along the longest side
            e = P[1] - P[0]; e2 = P[-1] - P[0]; e = e if e @ e > e2 @ e2 else e2; e = unit(e); w = np.cross(a, e); u, v = P @ e, P @ w; v = (v - v.min()) / max(np.ptp(v), 1e-6) * H * .96 + H * .02; return s._band(k, P, N, u / 8 + r, v)
        if hi - lo <= H * .97: return s._band(k, P, N, u / 8 + r, v - lo + H * .015 + r * (H * .97 - (hi - lo)))
        f = min(1.0, max(H / (hi - lo), .55)); v = (v - lo) * f       # a little stretched rather than cut
        if v.max() <= H * 1.001: return s._band(k, P, N, u / 8 + r, np.clip(v, .004, H - .004))
        todo = [(P, N, u, v)]; c = H
        while c < v.max(): todo = [q for w in todo for q in s._cut(*w, c)]; c += H
        for p, n, x, y in todo: m = int((y.min() + y.max()) / 2 / H); y = y - m * H; s._band(k, p, n, x / 8 + r, H - y if m % 2 else y)

    @staticmethod
    def _cut(P, N, u, v, c):
        if v.max() <= c + 1e-6 or v.min() >= c - 1e-6: return [(P, N, u, v)]
        out = []
        for sg in (1, -1):
            q = []
            for i in range(len(P)):
                j = (i + 1) % len(P); a, b = (v[i] - c) * sg, (v[j] - c) * sg
                if a <= 0: q.append((P[i], N[i], u[i], v[i]))
                if (a < 0 < b) or (b < 0 < a): f = a / (a - b); q.append((P[i] + (P[j] - P[i]) * f, N[i] + (N[j] - N[i]) * f, u[i] + (u[j] - u[i]) * f, c))
            if len(q) > 2: out.append(tuple(np.array(x) for x in zip(*q)))
        return out

    def _band(s, k, P, N, u, v, mirror=False):
        y, h = BANDS[k]; H = h / PPM
        if mirror and k == "high": m = np.floor(v.mean() / H); v = v - m * H; v = H - v if m % 2 else v
        v = np.clip(v, 2.5 / PPM, H - 2.5 / PPM); s._add(k, P, N, np.c_[u, (y + h - v * PPM) / W])      # v up in a band

    # --- plates ---
    def plate(s, P, n, th=.04, c=.012, mat="shell", bolts=0, back=False, gap=0.0):
        """A plate on a flat polygon, `th` thick, its rim cut at 45 degrees."""
        s.id += 1; P = np.asarray(P, float); a = np.zeros(3)
        for i in range(1, len(P) - 1): a += np.cross(P[i] - P[0], P[i + 1] - P[0])
        if a @ np.asarray(n, float) < 0: P, a = P[::-1], -a
        n = unit(a)
        if gap: P = inset(P, n, gap)
        if np.linalg.norm(P - P.mean(0), axis=1).max() < (.35 if s.far else .02): return
        k = len(P); e = "edge" if mat == "shell" else "edge2"
        if s.far: s.poly(P + n * th, mat); return
        A, B, C = P, P + n * (th - c), inset(P, n, c) + n * th; s.poly(C, mat, n=n)
        for i in range(k): j = (i + 1) % k; o = np.cross(P[j] - P[i], n); s.poly([A[i], A[j], B[j], B[i]], "mech", n=o); s.poly([B[i], B[j], C[j], C[i]], e, n=o + n * .01)
        if back: s.poly(P, "mech", n=-n)
        if bolts:
            q = inset(P, n, c + bolts * 2.4)
            for p in q: s.bolt(p + n * th, n, bolts)

    def bolt(s, p, n, r=.018, mat="steel"):
        if s.far: return
        n = unit(n); a = unit(np.cross(n, (0, 1, 0) if abs(n[1]) < .9 else (1, 0, 0))); b = np.cross(n, a); q = [a * math.cos(i * math.tau / 6) + b * math.sin(i * math.tau / 6) for i in range(6)]; p = np.asarray(p, float)
        s.poly([p + v * r + n * r * .7 for v in q], mat, n=n)
        for i in range(6): s.poly([p + q[i] * r, p + q[i - 1] * r, p + q[i - 1] * r + n * r * .7, p + q[i] * r + n * r * .7], mat, n=q[i] + q[i - 1])

    def loft(s, rings, mat, caps=(True, True), both=False):
        """Hard-edged, through rings of as many corners each."""
        rings = [np.asarray(r, float) for r in rings]; s.id += 1; k = len(rings[0]); mid = [r.mean(0) for r in rings]
        for i, (A, B) in enumerate(zip(rings, rings[1:])):
            c = (mid[i] + mid[i + 1]) / 2
            for j in range(k):
                e = (j + 1) % k; q = np.array([A[j], A[e], B[e], B[j]]); o = q.mean(0) - c; s.poly(q, mat, n=o)
                if both: s.poly(q, "mud", n=-o)
        for r, w, d in ((rings[0], caps[0], mid[0] - mid[1]), (rings[-1], caps[1], mid[-1] - mid[-2])):
            if w: s.poly(r, mat if w is True else w, n=d)

    def clad(s, rings, mat="shell", th=.045, gap=.012, c=.012, skip=(), torn=(), other={}, core=True, caps=("mech", "mech"), bolts=0, ribs=.0, bare=()):
        """Plates over a dark frame, one for every field between the rings' corners. skip: (i, j) fields that are open, torn: open but for shreds,
        bare: the plate is gone but not the frame; other: {(i, j): material}; ribs: depth of the frames that show inside."""
        rings = [np.asarray(r, float) for r in rings]; k = len(rings[0]); mid = [r.mean(0) for r in rings]; hole = set(skip) | set(torn)
        for i, (A, B) in enumerate(zip(rings, rings[1:])):
            c0 = (mid[i] + mid[i + 1]) / 2
            for j in range(k):
                e = (j + 1) % k; q = np.array([A[j], A[e], B[e], B[j]]); a = np.cross(q[2] - q[0], q[3] - q[1])
                if np.linalg.norm(a) < 1e-6: continue
                n = unit(a); n = n if n @ (q.mean(0) - c0) > 0 else -n
                if core and (i, j) not in hole:
                    s.poly(q, "mech", n=n)
                    if hole and not s.far: s.poly(q - n * .05, "mud", n=-n)
                if (i, j) in torn: s.shred(q, n, mat)
                if (i, j) in hole:
                    if s.far: s.poly(q - n * .3, "black", n=n)
                    continue
                if (i, j) in bare: s.guts(q, n); continue
                if np.linalg.norm(q[0] - q[1]) < gap * 3 and np.linalg.norm(q[2] - q[3]) < gap * 3: continue
                if np.linalg.norm(q[0] - q[1]) < gap * 3: q = q[1:]
                elif np.linalg.norm(q[2] - q[3]) < gap * 3: q = q[:3]
                m = other.get((i, j), mat); 
                if m: s.plate(q, n, th, c, m, bolts if (i + j) % 2 else 0, gap=gap)
        for r, cap, o in ((rings[0], caps[0], mid[0] - mid[1]), (rings[-1], caps[1], mid[-1] - mid[-2])):
            if cap: s.poly(r, cap, n=o)
        if ribs and not s.far:
            for i, r in enumerate(rings):
                near = [j for j in range(k) if (i, j) in hole or (i - 1, j) in hole]
                if not near: continue
                m = mid[i]; ax = unit(mid[min(i + 1, len(rings) - 1)] - mid[max(i - 1, 0)])
                for j in range(k):
                    a, b = r[j], r[(j + 1) % k]; 
                    if np.linalg.norm(a - b) > .1: ia, ib = a + unit(m - a) * ribs, b + unit(m - b) * ribs; w = ax * .05; s.loft([[a - w, a + w, ia + w, ia - w], [b - w, b + w, ib + w, ib - w]], "mech", (False, False))

    def guts(s, q, n):
        """What is under a plate that has gone: a frame, stiffeners, a pipe or two, the bolts that held it."""
        if s.far: return
        u, v = unit(q[1] - q[0]), unit(q[3] - q[0]); L, H = np.linalg.norm(q[1] - q[0]), np.linalg.norm(q[3] - q[0]); at = lambda x, y, d=0.0: q[0] * (1 - x) * (1 - y) + q[1] * x * (1 - y) + q[2] * x * y + q[3] * (1 - x) * y + n * d
        for x in np.linspace(.12, .88, max(2, int(L / .45))): s.beam(at(x, .04), at(x, .96), .05, .05, "mech", up=n)
        for y in (.3, .62): s.tube([at(.04, y, .05), at(.5, y + .05, .055), at(.96, y, .05)], .022, "steel")
        for x, y in ((.05, .06), (.95, .06), (.95, .94), (.05, .94)): s.bolt(at(x, y), n, .022)

    def shred(s, q, n, mat, deep=.55):
        """Strips of a burst plate, bent out and in along two sides of the hole."""
        if s.far: return
        q = np.asarray(q, float)
        for a, b, d, c in ((q[0], q[1], q[3], q[2]), (q[3], q[2], q[0], q[1])):
            L = np.linalg.norm(b - a); k = max(2, int(L / .28)); xs = np.r_[0, np.sort(s.g.uniform(.05, .95, k - 1)), 1]
            for x0, x1 in zip(xs, xs[1:]):
                p0, p1 = a + (b - a) * x0, a + (b - a) * x1; r0, r1 = d + (c - d) * x0 - p0, d + (c - d) * x1 - p1; l = s.g.uniform(.08, .42); f = s.g.uniform(-.5, 1.0) * deep * l * 1.6; m0, m1 = p0 + r0 * l * .5 + n * f * .25, p1 + r1 * l * .5 + n * f * .3; t = (p0 + r0 * l + p1 + r1 * l * s.g.uniform(.7, 1.1)) / 2 + n * f; w = s.g.uniform(.15, .6); t0, t1 = t + (p0 - t) * 0 - (p1 - p0) * w / 2, t + (p1 - p0) * w / 2
                for g in ([p0, p1, m1, m0], [m0, m1, t1, t0]): s.poly(g, mat, n=n); s.poly([z - n * .014 for z in g], "mech", n=-n)

    # --- bars and round things ---
    def box(s, lo, hi, c=.015, mat="shell", skip=""):
        lo, hi = np.minimum(lo, hi).astype(float), np.maximum(lo, hi).astype(float); s.id += 1; size = hi - lo
        if s.far and size.max() < .35: return
        c = 0 if s.far else min(c, size.min() * .3); e = "edge" if mat == "shell" else "edge2"
        for ax in range(3):
            u, v = [a for a in range(3) if a != ax]
            for sd in (0, 1):
                if "xyz"[ax] + "-+"[sd] in skip: continue
                n = np.zeros(3); n[ax] = 1 if sd else -1; q = []
                for a, b in ((0, 0), (1, 0), (1, 1), (0, 1)): p = np.zeros(3); p[ax] = hi[ax] if sd else lo[ax]; p[u] = hi[u] - c if a else lo[u] + c; p[v] = hi[v] - c if b else lo[v] + c; q.append(p)
                s.poly(q, mat, n=n)
        if c <= 0: return
        for ax in range(3):
            u, v = [a for a in range(3) if a != ax]
            for a in (0, 1):
                for b in (0, 1):
                    n = np.zeros(3); n[u], n[v] = 2 * a - 1, 2 * b - 1; q = []
                    for t, (du, dv) in ((lo[ax] + c, (0, c)), (hi[ax] - c, (0, c)), (hi[ax] - c, (c, 0)), (lo[ax] + c, (c, 0))): p = np.zeros(3); p[ax] = t; p[u] = hi[u] - du if a else lo[u] + du; p[v] = hi[v] - dv if b else lo[v] + dv; q.append(p)
                    s.poly(q, e, n=n)
        for i in range(8):
            f = np.array([i & 1, i >> 1 & 1, i >> 2 & 1]); k = np.where(f, hi, lo); g = np.where(f, -c, c); s.poly([k + g * (0, 1, 1), k + g * (1, 0, 1), k + g * (1, 1, 0)], e, n=-g)

    def beam(s, p, q, w, h, mat="mech", up=(0, 1, 0), w2=None, h2=None, c=0.0, caps=(True, True)):
        """A bar from p to q, w wide and h high (h along `up`), its long edges cut by c."""
        if s.far and max(w, h) < .09: return
        p, q = np.asarray(p, float), np.asarray(q, float); t = unit(q - p); u = np.asarray(up, float); u = u if abs(unit(u) @ t) < .98 else V(1, 0, 0) if abs(t[0]) < .9 else V(0, 0, 1); x = unit(np.cross(t, u)); y = np.cross(x, t); w2, h2 = w if w2 is None else w2, h if h2 is None else h2
        def ring(o, a, b):
            if c <= 0 or s.far: return [o + x * i * a / 2 + y * j * b / 2 for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
            d = min(c, a * .4, b * .4); return [o + x * i + y * j for i, j in ((-a / 2 + d, -b / 2), (a / 2 - d, -b / 2), (a / 2, -b / 2 + d), (a / 2, b / 2 - d), (a / 2 - d, b / 2), (-a / 2 + d, b / 2), (-a / 2, b / 2 - d), (-a / 2, -b / 2 + d))]
        s.loft([ring(p, w, h), ring(q, w2, h2)], mat, caps)

    def turned(s, at, axis, prof, mat="mech", n=16, smooth=True):
        """Turned round an axis. prof: (along, radius[, material of the step to the next])."""
        s.id += 1; at = np.asarray(at, float); a = unit(axis); u = unit(np.cross(a, (0, 1, 0) if abs(a[1]) < .9 else (1, 0, 0))); v = np.cross(a, u); n = max(6, n // 2) if s.far else n; D = [u * math.cos(i * math.tau / n) + v * math.sin(i * math.tau / n) for i in range(n + 1)]
        if s.far and max(p[1] for p in prof) < .10: return
        for p, q in zip(prof, prof[1:]):
            h, r = q[0] - p[0], q[1] - p[1]
            if abs(h) + abs(r) < 1e-6: continue
            m = p[2] if len(p) > 2 else mat; nr, na = unit((h, -r))
            for i in range(n):
                A, B = D[i], D[i + 1]; P = [at + a * p[0] + A * p[1], at + a * p[0] + B * p[1], at + a * q[0] + B * q[1], at + a * q[0] + A * q[1]]; Q = [A * nr + a * na, B * nr + a * na, B * nr + a * na, A * nr + a * na]; o = (A + B) * nr / 2 + a * na
                if p[1] < 1e-6: P, Q = P[1:], Q[1:]
                elif q[1] < 1e-6: P, Q = P[:3], Q[:3]
                s.poly(P, m, Q if smooth else None, n=o)

    def drum(s, p, q, r, mat="mech", c=.02, n=16, cap=None):
        """A solid cylinder with a cut rim."""
        p, q = np.asarray(p, float), np.asarray(q, float); L = np.linalg.norm(q - p); c = min(c, r * .4, L * .3); m = cap or mat; s.turned(p, q - p, [(0, 0, m), (0, r - c, "edge2"), (c, r, mat), (L - c, r, "edge2"), (L, r - c, m), (L, 0)], mat, n)

    def tube(s, path, r, mat="rubber", n=6, res=0, caps=False):
        """A round thing along points, or along a soft curve through them with `res` steps between."""
        if s.far and r < .05: return
        P = np.asarray(path, float); s.id += 1
        if res:
            Q = np.vstack([2 * P[0] - P[1], P, 2 * P[-1] - P[-2]]); o = []
            for i in range(1, len(Q) - 2):
                a, b, c, d = Q[i - 1:i + 3]
                for t in np.arange(res) / res: o.append(.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
            P = np.array(o + [Q[-2]])
        T = np.array([unit(P[min(i + 1, len(P) - 1)] - P[max(i - 1, 0)]) for i in range(len(P))]); U = unit(np.cross(T[0], (0, 1, 0) if abs(T[0][1]) < .9 else (1, 0, 0))); R = []; n = 4 if s.far else n
        for i in range(len(P)): U = unit(U - T[i] * (U @ T[i])); X = np.cross(T[i], U); R.append([U * math.cos(k * math.tau / n) + X * math.sin(k * math.tau / n) for k in range(n)])
        for i in range(len(P) - 1):
            for k in range(n): j = (k + 1) % n; s.poly([P[i] + R[i][k] * r, P[i] + R[i][j] * r, P[i + 1] + R[i + 1][j] * r, P[i + 1] + R[i + 1][k] * r], mat, [R[i][k], R[i][j], R[i + 1][j], R[i + 1][k]], n=R[i][k] + R[i][j])
        if caps:
            for i, d in ((0, -1), (-1, 1)): s.poly([P[i] + v * r for v in R[i]], mat, n=T[i] * d)

    # --- assemblies ---
    def ram(s, p, q, r, split=.55, eyes=True):
        """A hydraulic ram: sleeve, gland, bright rod, an eye at both ends."""
        p, q = np.asarray(p, float), np.asarray(q, float); L = np.linalg.norm(q - p); d = (q - p) / L; m = split * L; s.turned(p, d, [(r, 0), (r, r * .8), (r * 1.3, r), (m, r), (m, r * 1.22), (m + r * .9, r * 1.22), (m + r * .9, r * .55, "steel"), (L - r, r * .55, "steel"), (L - r, 0)], "mech", 12)
        if eyes and not s.far:
            x = unit(np.cross(d, (0, 1, 0) if abs(d[1]) < .9 else (1, 0, 0)))
            for e in (p, q): s.drum(e - x * r * .8, e + x * r * .8, r * 1.05, "mech", .01, 10)
            s.tube([p + d * L * .12 + x * r, p + d * L * .12 + x * r * 2.0, p + d * m * .9 + x * r * 1.9, p + d * m * .95 + x * r], r * .16, "steel", 5)

    def hub(s, p, axis, r, w, fins=5, cap="slate", bolts=8, n=24):
        """The drum of a joint: cooling fins round its middle, a cap with bolts on either end."""
        a = unit(axis); p = np.asarray(p, float); f = w * .30; pr = [(-w / 2, 0, cap), (-w / 2, r * .62, "edge2"), (-w / 2 + r * .05, r * .68, "mech"), (-w * .42, r * .70, "mech"), (-w * .42, r * .94, "edge2"), (-w * .42 + r * .05, r)]
        for i in range(fins): x = -f + 2 * f * i / fins; pr += [(x, r), (x, r * .90), (x + f / fins, r * .90), (x + f / fins, r)]
        pr += [(w * .42 - r * .05, r, "edge2"), (w * .42, r * .94), (w * .42, r * .70), (w / 2 - r * .05, r * .68, "edge2"), (w / 2, r * .62, cap), (w / 2, 0)]; s.turned(p, a, pr, "mech", n)
        u = unit(np.cross(a, (0, 1, 0) if abs(a[1]) < .9 else (1, 0, 0))); v = np.cross(a, u)
        for sg in (-1, 1):
            for i in range(bolts): t = i * math.tau / bolts; s.bolt(p + a * sg * w / 2 + (u * math.cos(t) + v * math.sin(t)) * r * .48, a * sg, max(.012, r * .06))
            s.drum(p + a * sg * w * .49, p + a * sg * (w * .5 + r * .10), r * .22, "steel", .008, 10)

    def bellows(s, p, q, r, k=4, mat="rubber"):
        p, q = np.asarray(p, float), np.asarray(q, float); L = np.linalg.norm(q - p); pr = []
        for i in range(k): pr += [(L * i / k, r * .86), (L * (i + .5) / k, r)]
        s.turned(p, q - p, pr + [(L, r * .86)], mat, 18)

    def frame(s, c, n, up): n = unit(n); y = unit(np.asarray(up, float) - n * (np.asarray(up, float) @ n)); return np.asarray(c, float), np.cross(y, n), y, n

    def vent(s, c, n, up, w, h, k=5, d=.05, mat="slate"):
        """Louvres in a raised frame."""
        c, x, y, z = s.frame(c, n, up); at = lambda a, b, e: c + x * a + y * b + z * e
        s.poly([at(-w / 2, -h / 2, .016), at(w / 2, -h / 2, .016), at(w / 2, h / 2, .016), at(-w / 2, h / 2, .016)], "black", n=z)
        if s.far: return
        f = .035
        for a, b in ((-1, 0), (1, 0)): s.beam(at(a * (w / 2 + f / 2), -h / 2 - f, d / 2), at(a * (w / 2 + f / 2), h / 2 + f, d / 2), f, d, mat, up=z, c=.008)
        for b in (-1, 1): s.beam(at(-w / 2, b * (h / 2 + f / 2), d / 2), at(w / 2, b * (h / 2 + f / 2), d / 2), f, d, mat, up=z, c=.008)
        for i in range(k): b = (i + .5) / k * h - h / 2; o = h / k * .33; q = [at(-w / 2, b + o, .02), at(w / 2, b + o, .02), at(w / 2, b - o, d * .85), at(-w / 2, b - o, d * .85)]; s.poly(q, "mech", n=y + z)

    def hatch(s, c, n, up, w, h, mat="slate", th=.03, cut=.06):
        """A cover with cut corners on two hinges, a grip in it and its bolts."""
        c, x, y, z = s.frame(c, n, up); a, b, k = w / 2, h / 2, min(cut, w * .25, h * .25); at = lambda i, j, e=0.0: c + x * i + y * j + z * e
        ring = lambda a, b, k: [(-a + k, -b), (a - k, -b), (a, -b + k), (a, b - k), (a - k, b), (-a + k, b), (-a, b - k), (-a, -b + k)]
        if not s.far: s.plate([at(*q) for q in ring(a + .02, b + .02, k)], z, .014, .003, "black")
        s.plate([at(*q, .0) for q in ring(a, b, k)], z, th + .014, .010, mat, .013)
        if s.far: return
        for j in (-.55, .55): s.drum(at(-a - .012, j * b - .05, .03), at(-a - .012, j * b + .05, .03), .020, "steel", .004, 8)
        s.tube([at(a * .55, -.09, th + .01), at(a * .55, -.09, th + .055), at(a * .55, .09, th + .055), at(a * .55, .09, th + .01)], .011, "steel", 5)

    def grip(s, p, q, n, r=.014, d=.07): p, q, n = np.asarray(p, float), np.asarray(q, float), unit(n); s.tube([p, p + n * d, q + n * d, q], r, "steel", 5)

    def eyelet(s, p, n, t, r=.07):
        """A lifting eye on a foot plate."""
        c, x, y, z = s.frame(p, n, t); s.plate([c + x * a * r * 1.1 + y * b * r * 1.6 for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))], z, .02, .005, "mech")
        s.tube([c + y * r * math.cos(k) + z * (r * 1.0 + r * math.sin(k) * 1.1) for k in np.linspace(-.6, math.pi + .6, 9)], r * .22, "steel", 6)

    def limb(s, p, q, prof, up, mat="shell", k=6, th=.03, gap=.01, other={}, bare=(), torn=(), skip=(), turnby=0.0, bolts=0, caps=("mech", "mech"), ribs=.0):
        """A clad arm from p to q. prof: (share of the way, half width, half height)."""
        p, q = np.asarray(p, float), np.asarray(q, float); t = unit(q - p); u = unit(np.asarray(up, float) - t * (np.asarray(up, float) @ t)); x = np.cross(t, u); L = np.linalg.norm(q - p)
        shape = {6: [(-1, -.45), (0, -1), (1, -.45), (1, .45), (0, 1), (-1, .45)], 8: [(-1, -.42), (-.5, -1), (.5, -1), (1, -.42), (1, .42), (.5, 1), (-.5, 1), (-1, .42)]}[k]
        s.clad([[p + t * L * f + x * a * w + u * b * h for a, b in shape] for f, w, h in prof], mat, th, gap, min(.012, th * .4), skip, torn, other, True, caps, bolts, ribs, bare)

    def weed(s, a, b, n, top, share=1.0, long=(.25, .7)):
        """Wrack that hangs from a line a-b on something that looks to n."""
        if s.far: return
        a, b = s.world(a), s.world(b); n = unit(s.stack[-1][0] @ np.asarray(n, float)); L = np.linalg.norm(b - a); t = (b - a) / max(L, 1e-6); s.stack.append((np.eye(3), np.zeros(3)))
        Q = [p for p, _, _ in s.out.get("relic", ()) if p[:, 1].max() > a[1]]; A, U_, V_ = (np.array(v) for v in zip(*((p[0], p[i] - p[0], p[i + 1] - p[0]) for p in Q for i in range(1, len(p) - 1)))) if Q else (np.zeros((0, 3)),) * 3
        def wall(o):                                                 # how far it is from here to what hangs behind it
            h = np.cross(-n, V_); d = (U_ * h).sum(1); i = 1 / np.where(np.abs(d) < 1e-12, np.inf, d); e = o - A; x = (e * h).sum(1) * i; q = np.cross(e, U_); y = -(q @ n) * i; w = (V_ * q).sum(1) * i; k = (x >= 0) & (y >= 0) & (x + y <= 1) & (w > 0) & (w < 2.4); return w[k].min() if k.any() else None
        for _ in range(int(L * 5 * share) + 1):
            c = a + (b - a) * s.g.uniform(); l0 = s.g.uniform(*long); y0 = c[1] + top * s.g.uniform(-.25, .1); w = wall(V(c[0], y0, c[2]) + n * 1.0)
            if w is None: continue
            c = c + n * (1.0 - w)
            for _ in range(int(s.g.integers(3, 7))):
                o = c + t * s.g.normal(0, .07); l = min(l0 * s.g.uniform(.6, 1.2), y0 + .02); w = s.g.uniform(.008, .020); dr = t * s.g.normal(0, .06) * l; e = n * s.g.uniform(.012, .03); q = [(V(o[0], y0, o[2]) + n * .004, .6), (V(o[0], y0 - l * .45, o[2]) + dr * .4 + e, 1.0), (V(o[0], y0 - l, o[2]) + dr + e * .8, .15)]
                for (p0, w0), (p1, w1) in zip(q, q[1:]): s.poly([p0 - t * w * w0, p0 + t * w * w0, p1 + t * w * w1, p1 - t * w * w1], "weed", n=n)
        s.pop()

    # --- out ---
    def triangles(s): return sum(len(P) - 2 for v in s.out.values() for P, _, _ in v)

    def write(s, path):
        bin_, views, acc, meshes, nodes, mats, images, textures = bytearray(), [], [], [], [], [], [], []
        def view(a, target):
            while len(bin_) % 4: bin_.append(0)
            views.append(dict(buffer=0, byteOffset=len(bin_), byteLength=a.nbytes, target=target)); bin_.extend(a.tobytes()); return len(views) - 1
        def tex(uri): images.append(dict(uri="../../textures/env/" + uri)); textures.append(dict(source=len(images) - 1, sampler=0)); return dict(index=len(textures) - 1)
        def mesh(name, P, N, U, I, m):
            a = len(acc); acc.append(dict(bufferView=view(P, 34962), componentType=5126, count=len(P), type="VEC3", min=P.min(0).tolist(), max=P.max(0).tolist())); acc.append(dict(bufferView=view(N, 34962), componentType=5126, count=len(N), type="VEC3")); acc.append(dict(bufferView=view(U, 34962), componentType=5126, count=len(U), type="VEC2")); I = I.astype("<u2" if len(P) < 65536 else "<u4"); acc.append(dict(bufferView=view(I, 34963), componentType=5123 if I.dtype == "<u2" else 5125, count=len(I), type="SCALAR"))
            meshes.append(dict(name=name, primitives=[dict(attributes=dict(POSITION=a, NORMAL=a + 1, TEXCOORD_0=a + 2), indices=a + 3, material=m)])); return len(meshes) - 1
        for k, v in s.out.items():
            if k == "lamp": mats.append(dict(name="lamp", pbrMetallicRoughness=dict(baseColorFactor=[.75, .8, .82, 1], metallicFactor=0, roughnessFactor=.4), emissiveFactor=[.80, .95, 1.0], extensions=dict(KHR_materials_emissive_strength=dict(emissiveStrength=2.2))))
            else: mats.append(dict(name="relic", pbrMetallicRoughness=dict(baseColorTexture=tex("relic.jpg"), metallicRoughnessTexture=tex("relic_mr.jpg"), metallicFactor=1, roughnessFactor=1), normalTexture=tex("relic_n.jpg")))
            c = 0; I = []; P, N, U = [], [], []
            for p, n, u in v: u = u.copy(); u[:, 0] -= math.floor(u[:, 0].min()); P.append(p); N.append(n); U.append(u); I += [c + z for i in range(1, len(p) - 1) for z in (0, i, i + 1)]; c += len(p)
            P, N, U = (np.vstack(q).astype("<f4") for q in (P, N, U)); A = np.round(np.c_[P, N, U], 4); _, first, inv = np.unique(A, axis=0, return_index=True, return_inverse=True); I = inv.reshape(-1)[np.array(I)]
            nodes.append(dict(name=k, mesh=mesh(k, P[first], N[first], U[first], I, len(mats) - 1)))
        if not s.far:
            for i, (x, y, z, w, h, d, yaw) in enumerate(s.cols):
                q = np.array([[a * w / 2, b * h, c * d / 2] for a in (-1, 1) for b in (0, 1) for c in (-1, 1)], "<f4"); a = math.radians(yaw) / 2
                nodes.append(dict(name=f"col_{i}", mesh=mesh(f"col_{i}", q, np.repeat([[0, 1, 0]], 8, 0).astype("<f4"), np.zeros((8, 2), "<f4"), np.array([0, 1, 3, 0, 3, 2, 4, 6, 7, 4, 7, 5, 0, 4, 5, 0, 5, 1, 2, 3, 7, 2, 7, 6, 0, 2, 6, 0, 6, 4, 1, 5, 7, 1, 7, 3]), 0), translation=[x, y, z], rotation=[0, math.sin(a), 0, math.cos(a)]))
        while len(bin_) % 4: bin_.append(0)
        doc = dict(asset=dict(version="2.0", generator="wrackline tools/env/relic_models"), scene=0, scenes=[dict(nodes=list(range(len(nodes))))], nodes=nodes, meshes=meshes, materials=mats, accessors=acc, bufferViews=views, buffers=[dict(byteLength=len(bin_))], samplers=[dict(magFilter=9729, minFilter=9987, wrapS=10497, wrapT=10497)], images=images, textures=textures)
        if "lamp" in s.out: doc["extensionsUsed"] = ["KHR_materials_emissive_strength"]
        j = json.dumps(doc, separators=(",", ":")).encode(); j += b" " * (-len(j) % 4); path.write_bytes(struct.pack("<III", 0x46546C67, 2, 28 + len(j) + len(bin_)) + struct.pack("<II", len(j), 0x4E4F534A) + j + struct.pack("<II", len(bin_), 0x004E4942) + bytes(bin_))


# --- The picture ------------------------------------------------------------------------------------------------------------------
def texture(folder):
    """relic.jpg, relic_n.jpg, relic_mr.jpg: paint that has faded and chipped, slate, graphite, mud, steel, rubber, worn edges, wrack."""
    from PIL import Image
    from scipy.ndimage import gaussian_filter
    g = np.random.default_rng(77); C = np.zeros((W, W, 3)); H = np.zeros((W, W)); Ro = np.full((W, W), .7); Me = np.zeros((W, W)); sm = lambda x, a=0.0, b=1.0: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))
    def noise(h, sy, sx=None): sx = sx or sy; a = gaussian_filter(g.normal(size=(h + int(8 * sy), W)), (sy, sx), mode=("nearest", "wrap"))[int(4 * sy):int(4 * sy) + h]; return (a - a.mean()) / a.std()
    rgb = lambda *c: np.array(c, float) / 255
    mix = lambda a, b, t: a + (b - a) * np.clip(t, 0, 1)[..., None]
    def paint(h, base, spots=1.0, run=1.0):
        """Old paint: mottled, bleached, chips down to the primer and the metal, thin rust and dirt that has run down from them."""
        c = np.ones((h, W, 3)) * base; c = c * (1 + .045 * noise(h, 40, 60) + .025 * noise(h, 9) + .012 * noise(h, 1.2))[..., None]; c = mix(c, c * .80 + .012, sm(noise(h, 26, 50), .3, 2.0) * .6)
        s_ = noise(h, 46, 2.2) + .5 * noise(h, 30, 6); c = mix(c, c * rgb(150, 138, 118), sm(s_, .9, 2.6) * .85 * run); c = mix(c, np.minimum(c * 1.10 + .02, .82), sm(noise(h, 60, 1.6), 1.3, 3.0) * .45 * run)      # dirt, and salt
        chip = noise(h, 2.4) * .8 + noise(h, 7) * .8 + 1.0 * noise(h, 30); a = sm(chip, 3.05 - .25 * spots, 3.15 - .25 * spots) * (spots > 0); rim = sm(chip, 2.75 - .25 * spots, 3.05 - .25 * spots) * (spots > 0); fine = sm(noise(h, 1.1, 1.6), 3.4, 3.6) * (spots > 0)
        halo = np.zeros((h, W)); acc = np.zeros(W)
        for y in range(h): acc = np.maximum(acc * .975, a[y]); halo[y] = acc
        halo = gaussian_filter(halo, (1, 1.2), mode=("nearest", "wrap")) * sm(noise(h, 20, 1.5) + .6, 0, 1.5); c = mix(c, c * rgb(150, 112, 82), halo * .55 * run); c = mix(c, base * .62, rim * .5); c = mix(c, mix(np.ones((h, W, 3)) * rgb(58, 54, 50), rgb(92, 64, 46), sm(noise(h, 5), -.3, 1)), np.maximum(a, fine * .7))
        z = -.9 * a + .06 * noise(h, 14, 18) - .3 * fine; return c, z, .56 + .05 * noise(h, 12) + .22 * a, a * .25
    def put(k, c, z, r, m=0.0): y, h = BANDS[k]; C[y:y + h], H[y:y + h], Ro[y:y + h], Me[y:y + h] = c, z, r, m
    SH = rgb(176, 173, 164); SL = rgb(76, 80, 83)
    # the lower wall: v up is the height over the silt
    h = BANDS["low"][1]; y = ((h - .5 - np.arange(h)) / PPM)[:, None]; c, z, r, m = paint(h, SH, 1.0)
    big, mid, fine = noise(h, 60, 90), noise(h, 18, 10), noise(h, 5, 2.5); strands = noise(h, 24, 1.6)
    c = mix(c, c * rgb(190, 176, 142) * 1.06, sm(1.9 + .28 * big + .10 * strands - y, 0, .9) * .75); c = c * (1 - .42 * sm(1.25 + .24 * big + .12 * strands + .10 * mid - y, 0, 1.0))[..., None]           # what the water has stained
    line = np.exp(-((y - 2.12 - .05 * big) / .035) ** 2) + .6 * np.exp(-((y - 1.86 - .06 * big) / .02) ** 2); c = mix(c, c * rgb(130, 116, 92), line * (.35 + .3 * sm(mid)))
    grow = 1.02 + .26 * big + .17 * mid + .16 * strands + .06 * fine - y; w = sm(grow, 0, .22) * sm(.75 + .45 * mid + .45 * strands + .7 * sm(1.0 - y), 0, .8); gr = mix(np.ones((h, W, 3)) * rgb(40, 41, 25), rgb(70, 66, 38), sm(strands * .6 + fine * .5, -.6, 1.8)); gr = mix(gr, rgb(24, 25, 17), sm(-strands, .2, 1.6)); c = mix(c, gr, w * .93); z = z * (1 - w) + w * (.9 + .8 * strands + .5 * fine); r = r * (1 - w) + w * .52; m = m * (1 - w)
    bz = np.exp(-((y - 1.28 - .22 * big) / .34) ** 2) + .35 * np.exp(-((y - .8) / .5) ** 2); n_ = 9000; px, py = g.uniform(0, W, n_), g.uniform(0, h, n_); clump = noise(h, 14)
    for x, q in zip(px, py):                                         # barnacles: small cones with a hole, in crusts
        i, j = int(q), int(x)
        if g.random() > bz[i, 0 if bz.shape[1] == 1 else j] * sm(clump[i, j], .1, 1.3): continue
        R = g.uniform(1.6, 4.0); k = int(R) + 2; yy, xx = np.mgrid[max(0, i - k):min(h, i + k + 1), j - k:j + k + 1]; d = np.hypot(yy - q, xx - x) / R; f = np.clip(1 - d, 0, 1); a = sm(1.05 - d, 0, .35); hole = sm(.34 - d, 0, .12); X = xx % W; tone = g.uniform(.75, 1.05)
        c[yy, X] = mix(c[yy, X], rgb(168, 162, 146) * tone, a * .92); c[yy, X] = mix(c[yy, X], rgb(52, 48, 40), hole * .8); z[yy, X] = np.maximum(z[yy, X] * (1 - a), 2.4 * np.minimum(f * 2.2, 1) * a - 1.4 * hole); r[yy, X] = np.maximum(r[yy, X], .8 * a)
    mud = sm(.34 + .10 * big + .07 * mid + .03 * fine - y, 0, .22); c = mix(c, rgb(86, 76, 62) * (1 + .07 * mid[..., None] + .05 * fine[..., None]), mud * .95); z = z * (1 - mud) + mud * .25 * fine; r = r * (1 - mud) + mud * .62; put("low", c, z, r, m * (1 - mud))
    h = BANDS["high"][1]; c, z, r, m = paint(h, SH, 1.15); put("high", c, z, r, m)
    h = BANDS["top"][1]; c, z, r, m = paint(h, SH * .94, .8, 0.0); d = sm(.35 * noise(h, 34, 44) + .5 * noise(h, 12) + .25 * noise(h, 3), -.6, 1.6); c = mix(c, rgb(104, 95, 80) * (1 + .06 * noise(h, 2)[..., None]), d * .72); ring_ = np.exp(-((noise(h, 22) - .5) / .06) ** 2); c = mix(c, rgb(150, 146, 134), ring_ * .30); put("top", c, z * (1 - .6 * d) + .18 * d * noise(h, 1.5), r + .14 * d, m * (1 - d))
    h = BANDS["slate"][1]; c, z, r, m = paint(h, SL, .9, .8); put("slate", c, z, r - .04, m)
    def dark(h, base, rust, wet=.0): c = np.ones((h, W, 3)) * base * (1 + .12 * noise(h, 8) + .07 * noise(h, 1.4))[..., None]; a = sm(noise(h, 11) + .6 * noise(h, 3), 1.0, 2.6) * rust; c = mix(c, rgb(86, 60, 42) * (1 + .15 * noise(h, 1.5))[..., None], a); s_ = sm(noise(h, 26, 2), .9, 2.4); c = mix(c, rgb(96, 88, 76), s_ * .35); return c, .25 * noise(h, 1.6) * (.4 + a), .52 + .25 * a + .05 * noise(h, 5) + .1 * s_, a
    h = BANDS["mech"][1]; c, z, r, a = dark(h, rgb(47, 49, 51), .75); put("mech", c, z, r, .30 * (1 - a))
    h = BANDS["mud"][1]; c, z, r, a = dark(h, rgb(48, 45, 40), .8); q = sm(noise(h, 16) + .5 * noise(h, 4), -.4, 1.2); c = mix(c, rgb(84, 74, 60) * (1 + .08 * noise(h, 2))[..., None], q * .75); w = sm(noise(h, 12, 5) + .5 * noise(h, 8, 1.5), .9, 1.7); c = mix(c, rgb(48, 49, 28), w * .8); put("mud", c, z + .5 * w * noise(h, 6, 1.5), r + .1, 0.0)
    h = BANDS["steel"][1]; c, z, r, a = dark(h, rgb(122, 121, 117), 1.0); put("steel", c, z * .5, r - .10, .75 * (1 - a) + .1)
    h = BANDS["rubber"][1]; c, z, r, a = dark(h, rgb(33, 33, 33), .0); put("rubber", c, z * .4, r + .22, 0.0)
    h = BANDS["edge"][1]; c, z, r, m = paint(h, SH * .97, 0.0, .3); q = sm(noise(h, 8, 7) + .5 * noise(h, 3, 2.5), .55, .8); c = mix(c, mix(np.ones((h, W, 3)) * rgb(108, 104, 98), rgb(74, 58, 46), sm(noise(h, 6), 0, 1)), q); put("edge", c, z - .3 * q, r - .05 + .05 * q, .5 * q)
    h = BANDS["edge2"][1]; c, z, r, m = paint(h, rgb(68, 71, 74), 0.0, .3); q = sm(noise(h, 8, 9) + .5 * noise(h, 3, 3), .3, .7); c = mix(c, rgb(124, 122, 117), q * .85); put("edge2", c, z, r - .06, .55 * q)
    put("black", np.ones((BANDS["black"][1], W, 3)) * rgb(13, 14, 15), 0.0, .85)
    h = BANDS["weed"][1]; s_ = noise(h, 2, 12); put("weed", mix(np.ones((h, W, 3)) * rgb(38, 40, 22), rgb(86, 80, 42), sm(s_, -.8, 2)), .3 * s_, .46)
    HH = gaussian_filter(H, .6, mode=("nearest", "wrap")); dy, dx = np.gradient(np.pad(HH, ((0, 0), (1, 1)), mode="wrap")); dx, dy = dx[:, 1:-1], dy[:, 1:-1]; k = 1.15; n = np.dstack([-dx * k, dy * k, np.ones_like(HH)]); n /= np.linalg.norm(n, axis=2, keepdims=True)
    save = lambda a, name: Image.fromarray(np.clip(np.round(a * 255), 0, 255).astype(np.uint8)).save(folder / name, quality=92, subsampling=0)
    save(C, "relic.jpg"); save(n * .5 + .5, "relic_n.jpg"); save(np.dstack([np.zeros_like(Ro), np.clip(Ro, .25, 1), np.clip(Me, 0, 1)]), "relic_mr.jpg")
