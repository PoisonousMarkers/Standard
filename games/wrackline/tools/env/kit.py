"""Shapes for the places of WRACKLINE, and the GLB they are written to.    (NumPy only)

Metres, +X east, +Y up, +Z toward the Barrage; faces are counterclockwise from outside, as in glTF. A `Mesh` collects faces
by material in chunks of 24 m. `near=True` is for small things that the game hides from afar.

Materials: `concrete` is a rule, not a picture. It becomes `cast_low` (silt, weed, barnacles) up to 4 m over `base` and
`cast` above that and on level faces. `style` says how high the weed goes: "wall" about 3 m, "block" about 1.4 m, "clean" none.
"""
from collections import defaultdict
from pathlib import Path
import json, math, struct, zlib
import numpy as np

CHUNK = 24.0
TEXTURES = "../../textures/env/"
LOW = 4.0                       # metres of wall in each half of cast_low
# name: metres the picture covers (u, v), then colour, roughness, metal, emissive where there is no picture
MATERIALS = dict(cast=(8, 8), cast_low=(16, 8), floor=(8, 8), steel=(4, 4), hull=(16, 8), cable=(1, 2), weed=(1, 1),
                 sand=(8, 8), silt=(8, 8), deep=(8, 8), road=(8, 8))
PLAIN = dict(seal=dict(color=(.012, .013, .014), rough=.8), rubber=dict(color=(.02, .02, .022), rough=.55),
             lamp=dict(color=(.75, .78, .78), rough=.4, glow=(.86, .93, 1.0), strength=5.0),
             blue=dict(color=(.03, .17, .55), rough=.5))
METAL = {"steel", "hull"}


def unit(v):
    v = np.asarray(v, float)
    return v / max(np.linalg.norm(v), 1e-9)


def _hash(*k):
    return (zlib.crc32(repr(k).encode()) % 997) / 997


class Mesh:
    def __init__(s, seed=1, chunk=CHUNK):
        s.chunk = chunk
        s.parts = defaultdict(lambda: ([], [], [], []))      # (chunk x, chunk z, material, near): positions, normals, uvs, indices
        s.counts = defaultdict(int)
        s.rng = np.random.default_rng(seed)
        s.stack = [(np.eye(3), np.zeros(3))]

    # --- Where things go ---
    def push(s, x, y, z, yaw=0.0):
        """What follows is drawn around this point, turned `yaw` degrees counterclockwise from above."""
        a = math.radians(yaw)
        r = np.array([[math.cos(a), 0, math.sin(a)], [0, 1, 0], [-math.sin(a), 0, math.cos(a)]])
        R, t = s.stack[-1]
        s.stack.append((R @ r, R @ np.array([x, y, z], float) + t))

    def pop(s): s.stack.pop()

    def raw(s, pos, nrm, uv, idx, mat, near=False):
        """A piece with its own normals and uvs (v up, 0..1 per repeat)."""
        R, t = s.stack[-1]
        pos = np.asarray(pos, float) @ R.T + t
        nrm = np.asarray(nrm, float) @ R.T
        c = pos.mean(0)
        key = (math.floor(c[0] / s.chunk), math.floor(c[2] / s.chunk), mat, near)
        P, N, U, I = s.parts[key]
        uv = np.array(uv, float)
        uv[:, 1] = 1 - uv[:, 1]
        P.append(pos), N.append(nrm), U.append(uv), I.append(np.asarray(idx).reshape(-1) + s.counts[key])
        s.counts[key] += len(pos)

    # --- Faces ---
    def face(s, pts, n, mat="concrete", base=0.0, style="wall", near=False):
        """One flat convex polygon. `n` is only roughly the way it looks: it settles the winding."""
        pts = [np.asarray(p, float) for p in pts]
        real = np.cross(pts[1] - pts[0], pts[2] - pts[0])
        if len(pts) > 3 and np.linalg.norm(real) < 1e-9: real = np.cross(pts[2] - pts[0], pts[3] - pts[0])
        if np.linalg.norm(real) < 1e-9: return
        if real @ np.asarray(n, float) < 0: pts, real = pts[::-1], -real
        n = unit(real)
        if mat == "concrete":
            if n[1] > .72 or n[1] < -.72 or style == "clean": return s._put(pts, n, "cast", 0, near)
            lo, hi = s._cut(pts, base + LOW)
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
        if abs(n[1]) > .72: uv = np.c_[p[:, 0] / w, -p[:, 2] / h]
        else:
            t = unit((n[2], 0, -n[0]))                       # to the right, looking at it
            off = _hash(round(n[0], 1), round(n[2], 1), round(float(n @ p[0]) * 2)) if mat in ("cast_low", "cast", "hull", "steel") else 0
            uv = np.c_[p @ t / w + off, (p[:, 1] - base) / h]
            if mat == "cast_low": uv[:, 1] = np.clip(uv[:, 1], .004, .496) + half
            if mat == "hull": uv[:, 1] = np.clip(uv[:, 1], .004, .996)
        k = len(pts)
        s.raw(p, np.repeat(n[None], k, 0), uv, [i for j in range(1, k - 1) for i in (0, j, j + 1)], mat, near)

    # --- Solids ---
    def box(s, lo, hi, c=.06, mat="concrete", base=None, style="block", skip="b", near=False):
        """A box with 45 degree edges `c` wide. `skip` leaves out sides: b(ottom) t(op) w e n s. Edges next to those stay sharp."""
        lo, hi = np.minimum(lo, hi).astype(float), np.maximum(lo, hi).astype(float)
        base = lo[1] if base is None else base
        c = min(c, *(.45 * (hi - lo)))
        names = {"w": (0, 0), "e": (0, 1), "b": (1, 0), "t": (1, 1), "n": (2, 0), "s": (2, 1)}
        gone = {names[k] for k in skip}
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
        """A convex outline drawn along x or z. Outline points are (across, up); across is z for axis x and x for axis z."""
        put = (lambda p, t: (t, p[1], p[0])) if axis == "x" else (lambda p, t: (p[0], p[1], t))
        c = np.mean(np.asarray(outline, float), 0)
        kw = dict(mat=mat, base=base, style=style, near=near)
        for p, q in zip(outline, list(outline[1:]) + [outline[0]]):
            d = np.array([q[1] - p[1], -(q[0] - p[0])], float)      # one of the two normals of this edge
            if d @ (np.asarray(p) - c) < 0: d = -d
            s.face([put(p, a), put(p, b), put(q, b), put(q, a)], put(d, 0), **kw)
        if caps:
            along = (1, 0, 0) if axis == "x" else (0, 0, 1)
            s.face([put(p, a) for p in outline], -np.array(along) * np.sign(b - a), **kw)
            s.face([put(p, b) for p in outline], np.array(along) * np.sign(b - a), **kw)

    def tube(s, path, r, sides=8, mat="cable", near=False, closed=False, squash=1.0):
        """A round thing along points."""
        P = np.asarray(path, float); n = len(P)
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
        s.raw(pos, nrm, uv, idx, mat, near)

    def lathe(s, at, axis, profile, sides=20, mat="steel", near=False, base=0.0):
        """Turned round `axis` through `at`. profile: (along, radius) from one end to the other; every step keeps its own hard edge."""
        ax = {"x": 0, "y": 1, "z": 2}[axis]; e = np.eye(3); A = e[ax]; U, V = e[(ax + 1) % 3], e[(ax + 2) % 3]; w, h = MATERIALS.get(mat, (1, 1))
        at = np.asarray(at, float)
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
            s.raw(pos, nrm, uv, idx, mat, near)

    # --- Walls of panels ---
    def panel(s, axis, at, side, u0, u1, y0, y1, edges, c=.03, **kw):
        """A flat piece of a wall that runs along `axis` ("x" or "z"), looking to +side across it. edges: which of
        left, right, bottom, top (low u, high u, low y, high y) fall back 45 degrees into a gap."""
        d = [c if e else 0 for e in edges]
        put = (lambda u, y, k: (u, y, at - side * k)) if axis == "x" else (lambda u, y, k: (at - side * k, y, u))
        n = np.array(put(0, 0, -1)) - np.array(put(0, 0, 0))
        out = [(u0, y0), (u1, y0), (u1, y1), (u0, y1)]
        inn = [(u0 + d[0], y0 + d[2]), (u1 - d[1], y0 + d[2]), (u1 - d[1], y1 - d[3]), (u0 + d[0], y1 - d[3])]
        s.face([put(*p, 0) for p in inn], n, **kw)
        for i, e in ((0, 2), (1, 1), (2, 3), (3, 0)):
            if d[e]: s.face([put(*out[i], c), put(*out[(i + 1) % 4], c), put(*inn[(i + 1) % 4], 0), put(*inn[i], 0)], n, **kw)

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
        """Tufts of narrow wet strands along the foot of something from a to b (x, z), fallen over toward `out` (x, z)."""
        a, b, out = np.asarray(a, float), np.asarray(b, float), unit((*out, 0))[:2]; L = np.linalg.norm(b - a); n = int(L * density * .32 + s.rng.uniform(0, 1))
        if n < 1: return
        pos, nrm, uv, idx = [], [], [], []
        t = unit((*(b - a), 0))[:2]
        for i in range(n):
            f = (i + s.rng.uniform(.1, .9)) / n; root = a + (b - a) * f; size = high * s.rng.uniform(.45, 1.0)
            for k in range(s.rng.integers(3, 7)):
                l = size * s.rng.uniform(.55, 1.1); w = s.rng.uniform(.016, .036); side = s.rng.normal(0, .55)
                way = unit((*(out + t * side), 0))[:2]; across = np.array([-way[1], way[0]]) * w / 2; up = l * s.rng.uniform(.12, .42)
                p = root + t * s.rng.normal(0, .05) + out * s.rng.uniform(-.02, .02); q = p + way * l * .38 + t * s.rng.normal(0, .03); r = p + way * l * .85 + t * s.rng.normal(0, .10) * l
                foot = s.rng.uniform(0, .45) * size; u = s.rng.uniform(0, 1); o = len(pos)
                pos += [(p[0] - across[0], base + foot, p[1] - across[1]), (p[0] + across[0], base + foot, p[1] + across[1]), (q[0] + across[0], base + max(up, foot * .8), q[1] + across[1]),
                        (q[0] - across[0], base + max(up, foot * .8) - .004, q[1] - across[1]), (r[0], base + .008, r[1])]
                nrm += [unit((out[0], .7, out[1]))] * 2 + [unit((way[0] * .4, 1, way[1] * .4))] * 3; uv += [(u, 0), (u + w, 0), (u + w, l * .5), (u, l * .5), (u + w / 2, l)]
                for tri in ((0, 1, 2), (0, 2, 3), (3, 2, 4)):
                    e = np.cross(np.subtract(pos[o + tri[1]], pos[o + tri[0]]), np.subtract(pos[o + tri[2]], pos[o + tri[0]]))
                    idx += [o + j for j in (tri if e @ (out[0], 1.0, out[1]) > 0 else tri[::-1])]
        if pos: s.raw(pos, nrm, uv, idx, "weed", near)

    def heap(s, x, z, rx, rz, h, y=0.0, mat="silt", yaw=0.0, sides=16, rings=4, near=False):
        """A low drift with an uneven edge. Its rim lies a little under the ground."""
        ph = s.rng.uniform(0, 6.28, 3); pos, uv, idx = [], [], []
        w, k = MATERIALS[mat]; ca, sa = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        for i in range(rings + 1):
            f = i / rings
            for j in range(sides):
                a = j * math.tau / sides; e = 1 + .16 * math.sin(2 * a + ph[0]) + .11 * math.sin(3 * a + ph[1]) + .09 * f * math.sin(5 * a + ph[2])
                px, pz = rx * f * e * math.cos(a), rz * f * e * math.sin(a); X, Z = x + px * ca - pz * sa, z + px * sa + pz * ca
                pos.append((X, y + h * (1 - f * f) ** 1.7 * (1 + .30 * f * math.sin(3 * a + ph[1]) + .22 * f * math.sin(7 * f + 2 * a + ph[2])) - .015 * (i == rings), Z)); uv.append((X / w, -Z / k))
        P = np.array(pos); N = np.zeros_like(P)
        for i in range(rings):
            for j in range(sides):
                a, b = i * sides + j, i * sides + (j + 1) % sides
                for t in ((a, b, b + sides), (a, b + sides, a + sides)):
                    n = np.cross(P[t[1]] - P[t[0]], P[t[2]] - P[t[0]])
                    if n[1] < 0: t, n = t[::-1], -n
                    if np.linalg.norm(n) > 1e-9: idx += t
                    for q in t: N[q] += n
        N += (0, 1e-6, 0); N /= np.linalg.norm(N, axis=1, keepdims=True); N[:sides] = unit(N[:sides].mean(0))
        s.raw(P, N, uv, idx, mat, near)

    def rebar(s, x, y, z, n, along, out, length=.6, r=.011):
        """Bent bars out of a broken edge: `n` of them along `along` (metres on x or z) toward `out` (x, y, z)."""
        o = np.asarray(out, float); ax = np.array([1, 0, 0]) if along[0] == "x" else np.array([0, 0, 1])
        for i in range(n):
            p = np.array([x, y, z]) + ax * along[1] * (i + s.rng.uniform(.2, .8)) / n; l = length * s.rng.uniform(.5, 1.2); d = unit(o + s.rng.uniform(-.25, .25, 3)); drop = np.array([0, -1, 0]) * s.rng.uniform(.1, .7)
            s.tube([p - d * .05, p + d * l * .5, p + d * l * .8 + drop * l * .3, p + d * l * .95 + drop * l * .7], r, 4, "steel", True)

    def rubble(s, x, z, r, n, y=0.0, size=(.08, .3), near=True):
        """Loose lumps, low enough to walk over."""
        for _ in range(n):
            a, d = s.rng.uniform(0, 6.28), r * math.sqrt(s.rng.uniform(0, 1)); w = s.rng.uniform(*size, 2); h = min(.22, s.rng.uniform(.4, .8) * w.min())
            s.push(x + d * math.cos(a), y, z + d * math.sin(a), s.rng.uniform(0, 360)); s.box((-w[0] / 2, -.02, -w[1] / 2), (w[0] / 2, h, w[1] / 2), .3 * h, style="clean", near=near); s.pop()

    # --- Out ---
    def triangles(s, near=None): return sum(sum(len(i) for i in v[3]) // 3 for k, v in s.parts.items() if near is None or k[3] == near)

    def look(s, m, tex):
        """The glTF material called `m`; tex("name.jpg") adds a picture."""
        if m in PLAIN:
            q = PLAIN[m]; d = dict(name=m, pbrMetallicRoughness=dict(baseColorFactor=[*q["color"], 1], metallicFactor=0, roughnessFactor=q["rough"]))
            if "glow" in q: d["emissiveFactor"] = list(q["glow"]); d["extensions"] = dict(KHR_materials_emissive_strength=dict(emissiveStrength=q["strength"]))
            return d
        return dict(name=m, pbrMetallicRoughness=dict(baseColorTexture=tex(m + ".jpg"), metallicRoughnessTexture=tex(m + "_mr.jpg"), metallicFactor=1 if m in METAL else 0, roughnessFactor=1), normalTexture=tex(m + "_n.jpg"))

    def write(s, path):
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
