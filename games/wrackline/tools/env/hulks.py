"""Dead ships, drawn plate by plate: in and out strakes that have sunk between their frames, butt straps, rivets, torn lips where a
plate is gone, frames of web and flange, a skirt of weed up to the tide's line. flats.py says where a ship lies and what is left of it."""
import math
import numpy as np
import kit
from kit import MATERIALS, unit

kit.MATERIALS.setdefault("frond", (.5, .8)); kit.METAL.add("frond")      # a metal mirrors in its own colour: wet weed stays dark against the sky

REP = {"hull": (16, 8), "wreck": (16, 8), "frame": (4, 4), "steel": (4, 4), "cast": (8, 8), "concrete": (8, 8), "weed": (1, 1), "frond": (.5, .8), "floor": (8, 8)}
norm = lambda v: v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


class Pile:
    """Collects quads and triangles of one material, then hands them to the mesh in one piece."""
    def __init__(s): s.p, s.n, s.u, s.i = [], [], [], []
    def add(s, pts, nrm, uv, want=None):
        """A convex polygon. nrm: one normal or one for each point; `want`: the way it has to look, if not that of the normals."""
        o = len(s.p); k = len(pts); nrm = np.asarray(nrm, float); nrm = np.repeat(nrm[None], k, 0) if nrm.ndim == 1 else nrm; want = nrm.sum(0) if want is None else want
        e = np.cross(np.subtract(pts[1], pts[0]), np.subtract(pts[2], pts[0])); e = e if k < 4 else e + np.cross(np.subtract(pts[2], pts[0]), np.subtract(pts[3], pts[0])); turn = e @ want < 0
        s.p += list(pts); s.n += list(nrm); s.u += list(uv)
        for j in range(1, k - 1): s.i += [o, o + j + 1, o + j] if turn else [o, o + j, o + j + 1]
    def put(s, m, mat, near=False):
        if s.p: m.raw(s.p, s.n, s.u, s.i, mat, near)


def frame_bar(m, P, In, web=.28, t=.035, fl=.13, mat="frame", near=False, cant=0.0):
    """A ship's frame: a web that stands off the plating and a flange along its inner edge. P: along the plating, In: inward at each."""
    P, In = np.asarray(P, float), norm(np.asarray(In, float)); T = norm(np.gradient(P, axis=0)); S = norm(np.cross(T, In)); L = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]; Q = P + In * web + S * cant; a = Pile(); w = .25 * abs(hash(round(float(P[0][0]), 2))) % 1
    for i in range(len(P) - 1):
        j = i + 1; v0, v1 = L[i] / 4, L[j] / 4
        for sg in (-1, 1): a.add([P[i] + S[i] * t / 2 * sg, P[j] + S[j] * t / 2 * sg, Q[j] + S[j] * t / 2 * sg, Q[i] + S[i] * t / 2 * sg], np.stack([S[i], S[j], S[j], S[i]]) * sg, [(w, v0), (w, v1), (w + web / 4, v1), (w + web / 4, v0)])
        for d, sg in ((0, 1), (-.02, -1)): a.add([Q[i] - S[i] * fl / 2 + In[i] * d, Q[j] - S[j] * fl / 2 + In[j] * d, Q[j] + S[j] * fl / 2 + In[j] * d, Q[i] + S[i] * fl / 2 + In[i] * d], np.stack([In[i], In[j], In[j], In[i]]) * sg, [(w, v0), (w, v1), (w + fl / 4, v1), (w + fl / 4, v0)])
    a.put(m, mat, near)


def flat_bar(m, P, S, w, t, mat="frame", near=False):
    """A flat strip along P: `w` wide along S (one or one for each point), t thick, seen from all four sides."""
    P = np.asarray(P, float); S = np.asarray(S, float); S = norm(np.repeat(S[None], len(P), 0) if S.ndim == 1 else S); T = norm(np.gradient(P, axis=0)); U = norm(np.cross(T, S)); L = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]; a = Pile(); rep = REP[mat]
    c = [P + S * w / 2 * i + U * t / 2 * j for i, j in ((1, 1), (-1, 1), (-1, -1), (1, -1))]
    for k, N in enumerate((U, -S, -U, S)):
        A, B = c[k], c[(k + 1) % 4]; wide = (w if k % 2 == 0 else t) / rep[0]
        for i in range(len(P) - 1): a.add([A[i], A[i + 1], B[i + 1], B[i]], np.stack([N[i], N[i + 1], N[i + 1], N[i]]), [(0, L[i] / rep[1]), (0, L[i + 1] / rep[1]), (wide, L[i + 1] / rep[1]), (wide, L[i] / rep[1])])
    a.put(m, mat, near)


def rivets(m, pts, nrm, r=.026):
    """Domed heads seen from near: three faces each."""
    a = Pile()
    for p, n in zip(pts, nrm):
        n = unit(n); u = unit(np.cross(n, (0, 1, 0) if abs(n[1]) < .9 else (1, 0, 0))); v = np.cross(n, u); ring = [p + (u * math.cos(k) + v * math.sin(k)) * r for k in (.5, 2.6, 4.7)]; top = p + n * r * .75
        for i in range(3): e = unit((ring[i] + ring[(i + 1) % 3]) / 2 - p + n * r * .6); a.add([ring[i], ring[(i + 1) % 3], top], np.stack([e, e, n]), [(.3, .7)] * 3)
    a.put(m, "steel", True)


def plating(m, P, on, uv, mid, bare=None, rng=None, dish=.042, lap=.07, seam=True, clear=lambda q: 9.0, torn=.55, back="frame", deep_=.7):
    """The skin of a ship. P[i, j]: points, i along her every frame, j across every strake; on: which plates are there; mid: a point inside
    her for each i. clear(p) gives the height over the ground (rivets only where somebody can stand near)."""
    rng = rng or np.random.default_rng(1); ni, nj = on.shape; P = np.asarray(P, float); mid = np.asarray(mid, float)
    N = norm(np.cross(np.gradient(P, axis=0), np.gradient(P, axis=1))); out = P - mid[:, None]; N = N * np.sign((N * out).sum(-1, keepdims=True) + 1e-12)
    F = np.empty((2 * ni + 1, nj + 1, 3)); M = np.empty_like(F); V = np.empty((2 * ni + 1, nj + 1, 2)); F[::2], M[::2], V[::2] = P, N, uv; F[1::2] = (P[:-1] + P[1:]) / 2; M[1::2] = norm(N[:-1] + N[1:]); V[1::2] = (uv[:-1] + uv[1:]) / 2
    deep = dish * rng.uniform(.4, 1.5, (ni, nj + 1)) * (1 + 2.2 * (rng.uniform(size=(ni, nj + 1)) < .07)); flat = np.linalg.norm(P[:-1] - P[1:], axis=-1); deep *= np.clip(flat / 1.4, 0, 1)
    F[1::2] -= M[1::2] * deep[..., None]; A = norm(np.gradient(P, axis=0)); A2 = np.empty_like(F); A2[::2] = A; A2[1::2] = norm(A[:-1] + A[1:])
    front, naked, inner, edge, strap, fine = Pile(), Pile(), Pile(), Pile(), Pile(), Pile(); heads, hn = [], []
    tilt = np.zeros((2 * ni + 1, nj + 1, 1)); tilt[1::2, :, 0] = 0
    # the normals lean with the dish, so that the light shows each frame
    lap_u, lap_v = rng.uniform(-.02, .02, (ni // 4 + 3, nj)), rng.uniform(-.035, .035, (ni // 4 + 3, nj)); shift = lambda i, j: np.array((lap_u[(i + 2 * (j % 2)) // 4, j], lap_v[(i + 2 * (j % 2)) // 4, j]))      # every plate is cut from another part of the picture, or it would be one sheet with lines on it
    lean = np.zeros_like(F); d2 = deep / np.maximum(flat / 2, .2)
    for i in range(ni):
        for j in range(nj):
            if not on[i, j] or clear(P[i, j]) < -deep_ and clear(P[i + 1, j + 1]) < -deep_ and clear(P[i + 1, j]) < -deep_ and clear(P[i, j + 1]) < -deep_: continue      # what the sand covers
            o = lap * (j % 2) if seam else 0.0; k = 2 * i; b = bare is not None and bare[i, j]; rep = np.array(REP["frame" if b else "wreck"]); pile = naked if b else front
            for a, s0, s1 in ((k, 1, .0), (k + 1, .0, -1)):      # from the frame down into the dish, and out of it again
                c = [(a, j), (a + 1, j), (a + 1, j + 1), (a, j + 1)]; pts = [F[q] + M[q] * o for q in c]; w = [s0, s1, s1, s0]; nn = np.stack([unit(M[q] + A2[q] * d2[i, q[1]] * e * 1.25) for q, e in zip(c, w)]); pile.add(pts, nn, [V[q] / rep + shift(i, j) for q in c], want=nn.sum(0))
                if o:                                                # the edge of an outer strake
                    for q, r in ((c[0], c[1]), (c[3], c[2])): e = unit(F[q] - F[(q[0], j + 1 if q[1] == j else j)]); fine.add([F[q] - M[q] * .01, F[r] - M[r] * .01, F[r] + M[r] * o, F[q] + M[q] * o], unit(e * .3 + M[q]), [(0, 0), (.2, 0), (.2, .02), (0, .02)], want=e)
            c = [(k, j), (k + 2, j), (k + 2, j + 1), (k, j + 1)]; in_ = .03 + deep[i, j:j + 2].max(); inner.add([F[q] - M[q] * in_ for q in c], -np.stack([M[q] for q in c]), [V[q] / np.array(REP[back]) for q in c])
            if seam and (i + 2 * (j % 2)) % 4 == 0 and i and on[i - 1, j]:      # a butt strap
                h = .13; q0, q1 = P[i, j] * .97 + P[i, j + 1] * .03, P[i, j] * .03 + P[i, j + 1] * .97; n = unit(N[i, j] + N[i, j + 1]); t = A[i, j]; pts = [q0 - t * h, q0 + t * h, q1 + t * h, q1 - t * h]; pts = [q + n * (o + .022) for q in pts]; strap.add(pts, n, [V[2 * i, j] / REP["wreck"] + (dx, dy) for dx, dy in ((0, 0), (.02, 0), (.02, .1), (0, .1))])
                if clear(q0) < 2.05:
                    for f in np.arange(.12, .96, .25):
                        for sg in (-.07, .07): heads.append(q0 + (q1 - q0) * f + t * sg + n * (o + .022)); hn.append(n)
            if seam and j % 2 and clear(P[i, j]) < 2.05:                # and a row along both edges
                for jj, e in ((j, .05), (j + 1, .95)):
                    for f in (.5,): q = P[i] * (1 - f) + P[i + 1] * f; w = 1 - abs(2 * f - 1); heads.append(q[j] * (1 - e) + q[j + 1] * e + N[i, jj] * (o - .8 * w * deep[i, jj])); hn.append(N[i, jj])
    for i in range(ni):                                              # torn lips round every opening: teeth, bent in or out
        for j in range(nj):
            if not on[i, j] or clear(P[i, j]) < -deep_ and clear(P[i + 1, j + 1]) < -deep_: continue
            c = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]; cm = sum(P[q] for q in c) / 4
            for a, b, (x, y) in ((c[0], c[1], (i, j - 1)), (c[1], c[2], (i + 1, j)), (c[2], c[3], (i, j + 1)), (c[3], c[0], (i - 1, j))):
                if 0 <= x < ni and 0 <= y < nj and on[x, y]: continue
                rim = not (0 <= x < ni and 0 <= y < nj); o = lap * (j % 2) if seam else 0; p, q = P[a] + N[a] * o, P[b] + N[b] * o; d = (P[a] + P[b]) / 2 - cm; n = unit(N[a] + N[b]); e = unit(q - p); d = unit(d - e * (d @ e)); L = np.linalg.norm(q - p); k = max(2, round(L / .46)); f = np.linspace(0, 1, k + 1); f[1:-1] += rng.uniform(-.3, .3, k - 1) / k
                size = 0.0 if rim and y in (-1, nj) else torn * (.45 if rim else 1); reach = size * rng.uniform(.04, 1, k + 1) ** 1.6; curl = rng.uniform(-.55, .8); u0 = V[2 * a[0], a[1]]; tip = [p + (q - p) * f[z] + d * reach[z] + n * curl * reach[z] ** 1.4 for z in range(k + 1)]; root = [p + (q - p) * z for z in f]
                if size == 0: edge.add([p, q, q - n * .05, p - n * .05], d, [(0, 0), (.3, 0), (.3, .02), (0, .02)]); continue
                for z in range(k):
                    quad = [root[z], root[z + 1], tip[z + 1], tip[z]]; r = [(u0 + (f[g] * L * .7, h)) / 4 for g, h in ((z, 0), (z + 1, 0), (z + 1, reach[z + 1]), (z, reach[z]))]; naked.add(quad, n, r); inner.add([g - n * .025 for g in quad], -n, r); edge.add([tip[z], tip[z + 1], tip[z + 1] - n * .025, tip[z] - n * .025], d, [(0, 0), (.1, 0), (.1, .01), (0, .01)])
    for pile, mat in ((front, "wreck"), (naked, "frame"), (inner, back), (edge, "frame")): split(m, pile, mat)
    split(m, strap, "wreck", near=True); split(m, fine, "frame", near=True)
    if heads: near_split(m, heads, hn)


def peel(m, a, b, d, n, length, curl, narrow=.55, rows=5, seed=0, mat="frame"):
    """A plate torn loose along three sides: from its root a-b it runs on toward d and rolls up toward n, `curl` radians at its tip."""
    r = np.random.default_rng(seed); a, b, d, n = np.asarray(a, float), np.asarray(b, float), unit(d), unit(n); L, R_, N = [a], [b], [n]; mid, w = (a + b) / 2, (b - a) / 2; p = mid.copy(); twist = r.uniform(-.25, .25)
    for i in range(1, rows + 1):
        t = curl * (i / rows) ** 1.3; way = d * math.cos(t) + n * math.sin(t); nn = n * math.cos(t) - d * math.sin(t); p = p + way * length / rows; k = 1 - (1 - narrow) * i / rows; v = w * k + nn * np.linalg.norm(w) * twist * i / rows; L.append(p - v * r.uniform(.8, 1.05) + way * r.uniform(-.1, .1)); R_.append(p + v * r.uniform(.8, 1.05) + way * r.uniform(-.1, .1)); N.append(nn)
    out, inn, rim = Pile(), Pile(), Pile(); W_ = np.linalg.norm(b - a) / 4; u = r.uniform(0, 1, 2)
    for i in range(rows):
        q = [L[i], R_[i], R_[i + 1], L[i + 1]]; nn = np.stack([N[i], N[i], N[i + 1], N[i + 1]]); uv = [u + (0, i * length / rows / 4), u + (W_, i * length / rows / 4), u + (W_, (i + 1) * length / rows / 4), u + (0, (i + 1) * length / rows / 4)]
        out.add(q, nn, uv); inn.add([x - y * .035 for x, y in zip(q, nn)], -nn, uv)
        for x, y, sg in ((0, 3, -1), (1, 2, 1)): rim.add([q[x], q[y], q[y] - nn[y] * .035, q[x] - nn[x] * .035], w * sg, [(0, 0), (.1, 0), (.1, .01), (0, .01)])
    rim.add([L[-1], R_[-1], R_[-1] - N[-1] * .035, L[-1] - N[-1] * .035], L[-1] - L[-2], [(0, 0), (.1, 0), (.1, .01), (0, .01)])
    out.put(m, mat); inn.put(m, "frame"); rim.put(m, "frame")


def nose(m, P, r, v):
    """A rounded stem along P (from its foot to its head), looking to +z, as wide as 2 r. v: where on the picture of the hull it is at each."""
    P = np.asarray(P, float); A = np.linspace(-1.45, 1.45, 6); T = norm(np.gradient(P, axis=0)); X = np.array([1.0, 0, 0]); a = Pile()
    F = norm(np.cross(X, T)); F *= np.where(F[:, 2:] < 0, -1, 1); Q = np.array([[p + (X * math.sin(t) + f * (math.cos(t) - .55)) * r for t in A] for p, f in zip(P, F)]); N = np.array([[X * math.sin(t) + f * math.cos(t) for t in A] for f in F])
    for i in range(len(P) - 1):
        for j in range(5): c = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]; a.add([Q[q] for q in c], np.stack([N[q] for q in c]), [(.31 + q[1] * r * .5 / 16, v[q[0]] / 8) for q in c])
    a.put(m, "wreck")


def anchor(m, at, n, up, s=1.0):
    """A stockless anchor drawn home: its shank in the pipe, the crown and both flukes flat on the plating. n: outward, up: along the plating."""
    n, up = unit(n), unit(up); up = unit(up - n * (up @ n)); X = np.cross(up, n); R = np.stack([X, up, n], 1); m.stack.append((m.stack[-1][0] @ R, m.stack[-1][0] @ np.asarray(at, float) + m.stack[-1][1]))
    m.lathe((0, -.1 * s, .22 * s), "y", [(-1.0 * s, .16 * s), (.25 * s, .19 * s)], 8, "steel"); m.box((-.95 * s, -1.45 * s, .02), (.95 * s, -.95 * s, .62 * s), .12 * s, "steel", skip="n")
    for sg in (-1, 1):
        o = [(sg * .42 * s, -1.05 * s), (sg * .98 * s, -1.0 * s), (sg * .92 * s, -.2 * s), (sg * .66 * s, .55 * s), (sg * .46 * s, -.1 * s)]; m.prism(o, "z", .06 * s, .36 * s, "steel")
    m.stack.pop()


def split(m, pile, mat, cell=24.0, near=False):
    """Hands a pile to the mesh in pieces of `cell` metres along her, so that they can be culled."""
    if not pile.p: return
    P, N, U, I = np.array(pile.p), np.array(pile.n), np.array(pile.u), np.array(pile.i).reshape(-1, 3); key = np.floor(P[I[:, 0], 2] / cell).astype(int)
    for k in np.unique(key): t = I[key == k]; q, inv = np.unique(t, return_inverse=True); m.raw(P[q], N[q], U[q], inv.reshape(-1), mat, near)


def near_split(m, pts, nrm, cell=18.0):
    z = np.floor(np.array([p[2] for p in pts]) / cell)
    for k in np.unique(z): i = np.flatnonzero(z == k); rivets(m, [pts[a] for a in i], [nrm[a] for a in i])


def skirt(m, spots, size=(.5, 1.25), density=.55, near=False):
    """Weed that hangs. spots: (point, outward, how thick 0..1); every one gets a clump of tapering tongues that follow the surface down."""
    r = m.rng; a = Pile()
    for p, n, k in spots:
        if r.uniform() > density: continue
        p = np.asarray(p, float); n = unit(n); down = np.array([0, -1.0, 0]); down = unit(down - n * (down @ n)) if n[1] > -.35 else down; side = unit(np.cross(n, down)); L = r.uniform(*size) * (.6 + .7 * k)
        for z in range(2 if k > .8 else 1):
            c = p + side * r.uniform(-.2, .2) + n * r.uniform(.0, .025); w = r.uniform(.09, .22) * (.7 + .5 * k); l = L * r.uniform(.6, 1.15); s_ = side * r.uniform(-.12, .12); q = c + down * l * .5 + n * r.uniform(.01, .05) + s_; e = c + down * l + n * r.uniform(.0, .06) + s_ * 2; u, v = r.uniform(0, 1, 2)
            nn = unit(n + (0, .06, 0) + side * r.uniform(-.2, .2)); a.add([c - side * w * .3, c + side * w * .3, q + side * w * .62, q - side * w * .5], nn, [(u, v), (u + w, v), (u + w, v + l * .5), (u, v + l * .5)], want=n)
            a.add([q - side * w * .5, q + side * w * .62, e + side * w * r.uniform(-.25, .3)], nn, [(u, v + l * .5), (u + w, v + l * .5), (u + w * .4, v + l)], want=n)
    split(m, a, "frond") if not near else a.put(m, "frond", True)


def runs(m, spots, mat="frame", at=(.79, .28), near=False):
    """Rust that ran down from a hole or a rivet: thin tapering strips. spots: (point, outward, length, width)."""
    a = Pile(); r = m.rng
    for p, n, l, w in spots:
        n = unit(n); down = np.array([0, -1.0, 0]); down = unit(down - n * (down @ n)); side = unit(np.cross(n, down)); p = np.asarray(p, float) + n * .012; q = p + down * l + n * .012; u, v = at
        a.add([p - side * w / 2, p + side * w / 2, q + side * w * .12, q - side * w * .12], n, [(u, v), (u + .035, v), (u + .035, v + .05), (u, v + .05)], want=n)
    a.put(m, mat, near)


def bank(m, line, out, ground, high, wide, mat="silt"):
    """Sand heaped along something: line of points (x, z), the way out at each, its height and width there. It follows the ground."""
    n = len(line); prof = ((0, 1), (.22, .86), (.5, .42), (.78, .1), (1, -.06)); P = np.zeros((n, 5, 3))
    for i in range(n):
        for j, (d, h) in enumerate(prof): x, z = np.asarray(line[i]) + np.asarray(out[i]) * d * wide[i]; P[i, j] = x, ground(x, z) + h * high[i] - .03 * (j == 4) + .012, z
    N = norm(np.cross(np.gradient(P, axis=0), np.gradient(P, axis=1))); N = N * np.where(N[..., 1:2] < 0, -1, 1); a = Pile()
    for i in range(n - 1):
        for j in range(4): c = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]; a.add([P[q] for q in c], np.stack([N[q] for q in c]), [(P[q][0] / 8, P[q][2] / 8) for q in c])
    split(m, a, mat, 48)


def hawse(m, at, n, r=.42):
    """The mouth a chain comes out of: a cast ring as thick as an arm on a doubled plate."""
    from pieces import spin
    n = unit(n); m.push(*at, math.degrees(math.atan2(-n[0], -n[2]))); spin(m, 0, 0, 0, 0, math.degrees(math.asin(np.clip(n[1], -1, 1))), 0)
    m.lathe((0, 0, 0), "z", [(-.02, r * 1.9), (-.05, r * 1.9), (-.05, r * 1.35), (-.2, r * 1.28), (-.3, r * 1.1), (-.28, r * .84), (.1, r * .72)], 18, "steel"); m.lathe((0, 0, 0), "z", [(-.02, 0), (-.02, r * .8)], 16, "seal"); m.pop(); m.pop()


def screw(m, r=1.5, blades=4):
    """A propeller round the z axis of the frame it is drawn in."""
    m.lathe((0, 0, 0), "z", [(-.5, 0), (-.42, .12 * r), (-.2, .2 * r), (.25, .22 * r), (.25, 0)], 12, "steel"); a = Pile()
    for k in range(blades):
        t = k * math.tau / blades; u, v = np.array([math.cos(t), math.sin(t), 0]), np.array([-math.sin(t), math.cos(t), 0]); z = np.array([0, 0, 1.0]); rows = [(.16, .16, .22), (.45, .30, .16), (.75, .34, .08), (.94, .22, .03)]; R = [[u * a_ * r + v * w * r * s_ + z * s_ * w * r * .55 for s_ in (-1, 0, 1)] for a_, w, _ in rows]
        for i in range(3):
            for j in range(2):
                q = [R[i][j], R[i + 1][j], R[i + 1][j + 1], R[i][j + 1]]; n = unit(np.cross(q[1] - q[0], q[2] - q[0]))
                for sg in (-1, 1): a.add([p + n * .02 * sg for p in q], n * sg, [(.1 * i, .1 * j)] * 4)
        q = [R[3][0], R[3][1], R[3][2], u * r]; n = unit(np.cross(q[1] - q[0], q[2] - q[0]) + z * .2); [a.add([p + n * .02 * sg for p in q[:3]] + [q[3]], n * sg, [(0, 0)] * 4) for sg in (-1, 1)]
    a.put(m, "steel")
