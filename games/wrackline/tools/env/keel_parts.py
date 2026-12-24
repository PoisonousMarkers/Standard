"""The dry dock's own pieces, for keelyard.py: the barge's skin in one smooth shell, the altar steps with worn noses, the
runway along the dock wall with its hook, keel blocks with timber caps, and what each room is used for."""
import math
import numpy as np
import kit
import dress as D
import halls_kit as W
from kit import unit
from pieces import spin
from keel_textures import RUNS

kit.MATERIALS.setdefault("barge", (16, 9)); kit.MATERIALS.setdefault("riser", (8, 1)); kit.METAL.add("riser"); kit.PLAIN.setdefault("salt", dict(color=(.17, .17, .155), rough=.9)); kit.PLAIN.setdefault("canvas", dict(color=(.155, .150, .125), rough=.95)); kit.PLAIN.setdefault("sheet", dict(color=(.115, .125, .130), rough=.9))
FOOT, TOP = -.6, 7.0
Z0, Z1, X, RS, RB = -16.0, 24.0, 6.0, 1.0, 1.7             # stern, bow, half its width, how round its corners are there
BILGE = .75                                                 # radius of the turn of the bilge
SHIFT = 5.27                                                # moves the picture so that its runs of rust fall under the ports
rim = lambda z: TOP + .5 + .9 * ((z - 4) / 22) ** 2         # the bulwark's edge
rake = lambda y: .9 * max(0.0, (y - .15) / 7) ** 1.6        # the bow leans out a little


# --- The barge's skin -------------------------------------------------------------------------------------------------------
def outline():
    """The way round the hull seen from above, from the stern on the west side by the bow: total length, and s -> (x, z, nx, nz)."""
    q = math.pi / 2; parts = [("l", (-X, Z0 + RS), (0, 1), Z1 - Z0 - RS - RB), ("c", (-X + RB, Z1 - RB), RB, 180), ("l", (-X + RB, Z1), (1, 0), 2 * X - 2 * RB), ("c", (X - RB, Z1 - RB), RB, 90), ("l", (X, Z1 - RB), (0, -1), Z1 - Z0 - RS - RB),
                              ("c", (X - RS, Z0 + RS), RS, 0), ("l", (X - RS, Z0), (-1, 0), 2 * X - 2 * RS), ("c", (-X + RS, Z0 + RS), RS, -90)]
    ends = np.r_[0, np.cumsum([p[3] if p[0] == "l" else p[2] * q for p in parts])]
    def at(s):
        i = min(int(np.searchsorted(ends, s, "right")) - 1, len(parts) - 1); p, d = parts[i], s - ends[i]
        if p[0] == "l": (x, z), (tx, tz) = p[1], p[2]; return x + tx * d, z + tz * d, -tz, tx
        a = math.radians(p[3]) - d / p[2]; return p[1][0] + p[2] * math.cos(a), p[1][1] + p[2] * math.sin(a), math.cos(a), math.sin(a)
    return ends, at


ENDS, AT = outline()
def west(z): return z - (Z0 + RS)                           # s of a place on the west side, and on the east side
def east(z): return ENDS[4] + (Z1 - RB) - z
def bow(x): return ENDS[2] + x + X - RB
def stern(x): return ENDS[6] + (X - RS) - x


def skin_at(s, y, out=0.0):
    """A point of the hull's skin and the way it looks there."""
    x, z, nx, nz = AT(s % ENDS[-1]); k = 0.0; ny = 0.0
    if y < FOOT + BILGE: t = min(1, (FOOT + BILGE - y) / BILGE); k = BILGE * (1 - math.sqrt(max(0, 1 - t * t))); ny = -t
    w = max(0, min(1, (z - 17) / 7)); w = w * w * (3 - 2 * w); n = np.array([nx * math.sqrt(1 - ny * ny), ny - w * max(0, nz) * .18 * (y > .3), nz * math.sqrt(1 - ny * ny)]); n = unit(n)
    return np.array([x - nx * k, y, z - nz * k + rake(y) * w]) + n * out, n


def patch(m, ss, ys, holes=(), mat="barge", out=0.0, back=False, near=False):
    """The skin between the places ss along it and the heights ys, without its openings (s0, s1, y0, y1)."""
    ss, ys = sorted(ss), sorted(ys); g = [[skin_at(s, y, out) for y in ys] for s in ss]; k = 0
    while k < len(ss) - 1:                                   # short pieces, so that they fall into their own chunks
        e = k + 1
        while e < len(ss) - 1 and ss[e + 1] - ss[k] < 9: e += 1
        pos, nrm, uv, idx = [], [], [], []; h = len(ys)
        for i in range(k, e + 1):
            for j, y in enumerate(ys): p, n = g[i][j]; pos.append(p); nrm.append(-n if back else n); uv.append(((ss[i] - 15.0 - SHIFT) / 16 if mat == "barge" else ss[i] / 4, (y - FOOT) / 9))
        for i in range(k, e):
            for j in range(h - 1):
                c, d = (ss[i] + ss[i + 1]) / 2, (ys[j] + ys[j + 1]) / 2
                if any(a < c < b and lo < d < hi for a, b, lo, hi in holes): continue
                q = (i - k) * h + j; t = [q, q + h, q + h + 1, q, q + h + 1, q + 1]; idx += t[::-1] if back else t
        if idx:
            P = np.array(pos); a, b, c = idx[:3]
            if np.cross(P[b] - P[a], P[c] - P[a]) @ np.array(nrm[a]) < 0: idx = idx[::-1]
            m.raw(pos, nrm, uv, idx, mat, near)
        k = e


def lap(m, s0, s1, y, h, t=.03, bevel=.03):
    """A strake: a plate laid over the skin, its edges cut."""
    ss = [s0, *np.arange(math.ceil(s0 / 1.0) * 1.0, s1, 1.0), s1]; ss = [a for i, a in enumerate(ss) if not i or a - ss[i - 1] > 1e-3]
    rows = [(y, -.005), (y + bevel, t), (y + h - bevel, t), (y + h, -.005)]
    for a, b in zip(ss, ss[1:]):
        for (y0, o0), (y1, o1) in zip(rows, rows[1:]):
            A, B, C, E = skin_at(a, y0, o0), skin_at(b, y0, o0), skin_at(b, y1, o1), skin_at(a, y1, o1); n = unit(A[1] + (0, (y0 - y1 and (o0 - o1) / max(.01, y1 - y0)), 0)); u = lambda s, yy: ((s - 15.0 - SHIFT) / 16, (yy - FOOT) / 9)
            pos = [A[0], B[0], C[0], E[0]]; idx = [0, 1, 2, 0, 2, 3]
            if np.cross(pos[1] - pos[0], pos[2] - pos[0]) @ n < 0: idx = idx[::-1]
            m.raw(pos, [n] * 4, [u(a, y0), u(b, y0), u(b, y1), u(a, y1)], idx, "barge")


def port(m, s, y, w=.44, h=.27):
    """A freeing port: a thick rounded ring round a mouth that goes 0.28 m in, with a bar across it, and its lip worn."""
    p, n = skin_at(s, y); m.push(p[0], y, p[2], math.degrees(math.atan2(-n[0], -n[2]))); K = 24; f = lambda t, a, b, e=3.6: (math.copysign(abs(math.cos(t)) ** (2 / e), math.cos(t)) * a, math.copysign(abs(math.sin(t)) ** (2 / e), math.sin(t)) * b)
    T = [math.tau * (i + .5) / K for i in range(K)]; rings = [(w + .17, h + .17, .02), (w + .16, h + .16, -.05), (w + .11, h + .11, -.09), (w + .03, h + .03, -.09), (w, h, -.05), (w - .02, h - .02, .30)]
    for r, ((a0, b0, z0), (a1, b1, z1)) in enumerate(zip(rings, rings[1:])):
        pos, nrm, idx = [], [], []
        for t in T + T[:1]:
            (x0, y0), (x1, y1) = f(t, a0, b0), f(t, a1, b1); d = unit((x0 / a0 / a0, y0 / b0 / b0, 0)); fl = unit((b1 - b0, 0, 0))[0] if a1 != a0 else 0; sl = np.hypot(a1 - a0, z1 - z0); nn = d * (z0 - z1) / sl - np.array([0, 0, 1]) * (a0 - a1) / sl if z1 < z0 or r == 2 else -d
            pos += [(x0, y0, z0), (x1, y1, z1)]; nrm += [nn, nn]
        for i in range(K):
            q = 2 * i
            for tri in ((q, q + 1, q + 3), (q, q + 3, q + 2)): c = np.cross(np.subtract(pos[tri[1]], pos[tri[0]]), np.subtract(pos[tri[2]], pos[tri[0]])); idx += tri if c @ nrm[tri[0]] > 0 else tri[::-1]
        m.raw(pos, nrm, [(q[0] / 4, q[1] / 4) for q in pos], idx, "steel" if r < 5 else "seal")
    m.face([(*f(t, w, h), .28) for t in T], (0, 0, -1), "seal")
    m.box((-w, -.03, .06), (w, .03, .12), .02, "steel", skip="we", near=True); m.pop()


def hull(m, s):
    """The outside. The inside, with its frames, is in keelyard.barge."""
    sides = {w["at"]: w for w in s.hull if w["name"] == "barge_side"}; L = ENDS[-1]; holes = []
    for at, w in sides.items(): f = west if at < 0 else east; holes += [(*sorted((f(h[0]), f(h[1]))), h[2], h[3]) for h in w["holes"]]
    ports = [(r + SHIFT + 15 + 16 * k, 5.55) for r in RUNS for k in range(-2, 8)]; ports = [(q, y) for q, y in ports if .4 < q < L - .4]; near_door = lambda q: any(a - .8 < q < b + .8 and c < 6.2 and d > 5 for a, b, c, d in holes)
    corner = lambda q: any(ENDS[i] - .7 < q < ENDS[i + 1] + .7 for i in (1, 3, 5, 7)) or q < .7; good = []
    for q, y in sorted(ports):
        if near_door(q) or corner(q) or (good and q - good[-1][0] < 3.6): continue
        good.append((q, y))
    if not any(abs(q - bow(4)) < 1 for q, _ in good): good = [g for g in good if not ENDS[2] - .5 < g[0] < ENDS[3] + .5] + [(4.0 + SHIFT + 31, 5.55), (12.0 + SHIFT + 31, 5.55)]
    cut = [(q - .5, q + .5, y - .33, y + .33) for q, y in good]
    ss = {0, L, *np.arange(0, L, 2.0), *[v for h in holes + cut for v in h[:2]]}
    for i in (1, 3, 5, 7): ss |= set(np.linspace(ENDS[i], ENDS[i + 1], 9))
    ss = sorted(ss); ss = [a for i, a in enumerate(ss) if not i or a - ss[i - 1] > 1e-4]
    ys = sorted({*(FOOT + BILGE * (1 - math.cos(t)) for t in np.linspace(0, math.pi / 2, 7)), 1.0, 2.2, 3.4, 4.6, TOP, *[v for h in holes + cut for v in h[2:]]}); ys = [a for i, a in enumerate(ys) if not i or a - ys[i - 1] > 1e-3]
    patch(m, ss, ys, holes + cut)
    for q, y in good: port(m, q, y)
    zs = sorted({Z0 + BILGE, *np.arange(-14, 24, 3.0), Z1 - BILGE - .3}); x = X - BILGE                              # the flat bottom
    for a, b in zip(zs, zs[1:]): m.face([(-x, FOOT, a), (x, FOOT, a), (x, FOOT, b), (-x, FOOT, b)], (0, -1, 0), "steel")
    m.face([(-x, FOOT, zs[-1]), (x, FOOT, zs[-1]), (x - .5, FOOT, Z1 - BILGE), (-x + .5, FOOT, Z1 - BILGE)], (0, -1, 0), "steel")
    for a, b in ((west(-9), west(16)), (east(16), east(-9))):    # bilge keels
        n = 9
        for q0, q1 in D.segments(a, b, 3.0):
            pos = []
            for q in (q0 + .01, q1 - .01):
                p, nn = skin_at(q, FOOT + BILGE * .29); e = np.array([nn[0], -1.0, nn[2]]) / math.sqrt(2); pos += [p, p + e * .27]
            g = unit(np.cross(pos[1] - pos[0], pos[2] - pos[0]))
            for sg in (-1, 1): m.face([pos[0] + g * sg * .012, pos[2] + g * sg * .012, pos[3] + g * sg * .012, pos[1] + g * sg * .012], g * sg, "steel")
            m.tube([pos[1], pos[3]], .03, 6, "steel")
    def runs_of(a, b, y0, y1):                               # a strake is broken where there is an opening
        hs = sorted((h[0] - .27, h[1] + .27) for h in holes + cut if h[2] - .1 < y1 and h[3] + .3 > y0 and h[1] > a and h[0] < b)
        for u, v in hs: yield a, min(u, b); a = max(a, v)
        yield a, b
    for y, h, t in ((4.42, .16, .10), (6.66, .22, .09)):
        for a, b in runs_of(0, L, y, y + h):
            for u, v in (D.segments(a, b, 6.0) if b - a > .3 else ()): lap(m, u + .006, v - .006, y, h, t, .05)
    r = m.rng                                                # doubling plates where somebody mended it
    for q, y, w, h in ((west(18.2), 2.3, 1.5, 1.1), (west(8.1), 1.3, 1.2, 1.5), (west(-4.2), 2.0, 1.7, .9), (bow(-1.4), 1.9, 1.5, 1.2), (bow(2.6), 3.3, 1.1, .9), (east(13.0), 3.0, 1.4, 1.0), (east(-1.6), 1.6, 1.6, 1.2), (east(-10.6), 2.4, 1.3, 1.3), (stern(1.5), 1.8, 1.7, 1.0)): lap(m, q - w / 2, q + w / 2, y, h, .016, .012)
    for q in (*[west(z) for z in (-13, -4.4, 4.4, 18.6)], *[east(z) for z in (12.9, .2, -9)], bow(-2.2), bow(2.2)):       # lugs the yard welded on
        p, n = skin_at(q, 3.75, .0); m.push(*p, math.degrees(math.atan2(-n[0], -n[2]))); m.box((-.13, -.12, -.03), (.13, .12, .01), .01, "steel", skip="s", near=True); m.tube([(-.07, .02, -.02), (-.07, .02, -.11), (.07, .02, -.11), (.07, .02, -.02)], .02, 5, "iron", True); m.pop()
    # the belt: shells in clumps, thick under the turn of the bilge, thinning out into the red; pale runs from every mouth in her side
    S = []; shut = lambda q, y: any(a - .12 < q < b + .12 and c - .1 < y < d + .1 for a, b, c, d in holes)
    for a, b, n in ((west(-14.6), west(-1), 14), (west(-1), west(11), 15), (west(11), west(22.6), 32), (ENDS[1], ENDS[3], 38), (east(22.2), east(10), 16), (east(10), east(-3), 14), (east(-3), east(-14.8), 34), (stern(4.8), stern(-4.8), 8)):
        a, b = sorted((a, b))
        for _ in range(n):
            q = r.uniform(a, b); y = -.22 + 2.3 * r.uniform(0, 1) ** 1.9; w = r.uniform(.12, .46) * (1.25 - .3 * max(y, 0)); S.append(((lambda u, v, q=q, y=y: None if y + v < FOOT + .12 or shut(q + u, y + v) else skin_at(q + u, y + v, .002)), w, w * r.uniform(.45, .9), int(20 * (w / .4) ** 1.3 * r.uniform(.7, 1.4)) + 4))
    W.crust(m, S, (.011, .036))
    for q, y in good:
        for k in range(6):
            u = q + float(np.clip(r.normal(0, .17), -.36, .36)); w0 = r.uniform(.007, .015) * (1.4 if k < 2 else 1); y0 = y - .40 - r.uniform(0, .05); y1 = max(y0 - r.choice((.5, 1.1, 1.9, 2.9)) * r.uniform(.7, 1.3), 1.4); ph = r.uniform(0, 6)
            hs = sorted({y0, y1, *[v for v in (4.61, 4.59, 4.41, 4.39) if y1 < v < y0], *np.linspace(y0, y1, 5)}, reverse=True); out = lambda v: .106 if 4.40 < v < 4.60 else .004; side_ = lambda v: u + .012 * math.sin(v * 2.2 + ph)
            wd = lambda v: w0 * (.55 + .45 * math.sin(v * 5 + ph) ** 2) * (1 - .8 * ((y0 - v) / (y0 - y1)) ** 2)
            for v0, v1 in zip(hs, hs[1:]):
                (A, n0), (B, _), (C, _), (E, _) = skin_at(side_(v0) - wd(v0), v0, out(v0)), skin_at(side_(v0) + wd(v0), v0, out(v0)), skin_at(side_(v1) + wd(v1), v1, out(v1)), skin_at(side_(v1) - wd(v1), v1, out(v1)); m.face([A, B, C, E], n0, "salt")
    for i, (a, b) in enumerate(((west(13.6), west(22.3)), (bow(-4.3), bow(4.3)), (east(22.3), east(14)), (west(-6), west(10)), (east(-7), east(-15)), (stern(4.8), stern(-4.8)))):
        (p, n), (q, _) = skin_at(a, FOOT + .18), skin_at(b, FOOT + .18); W.hanging(m, (p[0], p[2]), (q[0], q[2]), (n[0], n[2]), FOOT + .2, .34, 5)
    bulwarks(m)


def bulwarks(m):
    """The plate above the deck: whole at bow and stern, torn off where the deck is gone."""
    L = ENDS[-1]; ss = sorted({*np.linspace(0, L, 60), *ENDS, *[q for i in (1, 3, 5, 7) for q in np.linspace(ENDS[i], ENDS[i + 1], 7)]}); r = np.random.default_rng(4); top = []
    for q in ss:
        x, z, *_ = AT(q % L); gone = 6.2 < z < 18.6; top.append(TOP + r.uniform(.02, .42) if gone else rim(z))
    for (a, ta), (b, tb) in zip(zip(ss, top), zip(ss[1:], top[1:])):
        if b - a < 1e-3: continue
        for out, sg, mat in ((0, 1, "barge"), (-.05, -1, "steel")):
            A, B, C, E = [skin_at(q, y, out) for q, y in ((a, TOP), (b, TOP), (b, tb), (a, ta))]; pos = [A[0], B[0], C[0], E[0]]; n = [v[1] * sg for v in (A, B, C, E)]; idx = [0, 1, 2, 0, 2, 3]
            if np.cross(pos[1] - pos[0], pos[2] - pos[0]) @ n[0] < 0: idx = idx[::-1]
            u = lambda q, y: ((q - 15.0 - SHIFT) / 16, (y - FOOT) / 9) if mat == "barge" else (q / 4, y / 4); m.raw(pos, n, [u(a, TOP), u(b, TOP), u(b, tb), u(a, ta)], idx, mat)
        z = AT(a % L)[1]
        if ta > TOP + .45 and tb > TOP + .45:
            m.tube([skin_at(a, ta, -.02)[0], skin_at(b, tb, -.02)[0]], .065, 7, "steel"); p, n = skin_at(a, TOP); h = ta - TOP
            t = np.cross(n, (0, 1, 0)) * .015; q = [p - n * .05, p - n * .42, p - n * .05 + (0, h - .05, 0)]
            for sg in (-1, 1): m.face([v + t * sg for v in q], t * sg, "steel")
        elif r.uniform() < .55:
            p = skin_at(a, ta - .1, -.02)[0]; n = skin_at(a, TOP)[1]; m.tube([p, p + (0, .35, 0) - n * .08, p + (0, r.uniform(.5, .8), r.uniform(-.3, .3)) - n * r.uniform(-.2, .6)], .03, 5, "steel")
    for x, z in ((-3.6, 23.0), (3.6, 23.0), (-3.4, -14.6), (3.4, -14.6)):         # bitts that look over the rim
        y = TOP; m.box((x - .75, y, z - .3), (x + .75, y + .12, z + .3), .03, "steel")
        for e in (-.42, .42): m.lathe((x + e, y, z), "y", [(0, .17), (1.55 if z > 0 else 1.35, .17), (1.58 if z > 0 else 1.38, .25), (1.72 if z > 0 else 1.5, .25), (1.76 if z > 0 else 1.54, .18), (1.76 if z > 0 else 1.54, 0)], 12, "steel")
        m.tube([(x - .85, y + (1.2 if z > 0 else 1.0), z), (x + .85, y + (1.2 if z > 0 else 1.0), z)], .07, 8, "steel")


# --- The dock --------------------------------------------------------------------------------------------------------------
def altar(m, STEPS):
    """The steps as one run: along one side, over the cut corner, along the head and back. Noses worn round by a hundred years of
    boots and chains, chipped here and there; joints every four metres; wrack down the risers, shells at their foot."""
    def line(a, zf, k): return [(-a, 33.0), (-a, zf + k), (-a + k, zf), (a - k, zf), (a, zf + k), (a, 33.0)]
    outs = ((1, 0), (1, 1), (0, 1), (-1, 1), (-1, 0)); r = np.random.default_rng(12); far = r.uniform(0, 1, 20)
    for i, top in enumerate(STEPS):
        a, zf = 12 - .8 * (i + 1), -20 + .8 * (i + 1); f, back, y0 = line(a, zf, 1.6), line(a + .8, zf - .8, 1.6 if i else .001), top - 1.0
        for j, n in enumerate(outs):
            p, q, pb, qb = [np.array(v, float) for v in (f[j], f[j + 1], back[j], back[j + 1])]; L = np.linalg.norm(q - p); d = (q - p) / L; o = unit((*n, 0))[:2]; V = lambda u, y: (u[0], y, u[1])
            for s0, s1 in D.segments(0, L, 4.0):
                k = max(1, round((s1 - s0) / (1.0 if L > 5 else .6))); ss = np.linspace(s0 + (.014 if s0 > .1 else 0), s1 - (.014 if s1 < L - .1 else 0), k + 1); add = []
                for z in np.arange(s0 + .4, s1 - .3, .9):        # a chip as wide as a hand or two, round at its bottom
                    if r.uniform() < .22: l, dp, z = r.uniform(.05, .15), r.uniform(.03, .085), z + r.uniform(-.2, .2); add += [(z - l, 0), (z - l * .55, dp * .7), (z + l * r.uniform(-.1, .2), dp), (z + l * .6, dp * .6), (z + l, 0)]
                ss = np.array(sorted([*[q for q in ss if not any(abs(q - a[0]) < .10 for a in add)], *[a[0] for a in add]])); k = len(ss) - 1; wear = .080 + .022 * np.sin(ss * .9 + i * 2 + j) + .010 * np.sin(ss * 2.7 + i); wear = wear + [dict(add).get(q, 0) for q in ss]
                wear = np.maximum(wear, .05); back_ = [pb + (qb - pb) * (s / L) for s in ss]; at = [p + d * s for s in ss]
                prof = lambda e, c: [(at[e], y0 - .02), (at[e], top - c), (at[e] - o * c * .16, top - c * .45), (at[e] - o * c * .52, top - c * .13), (at[e] - o * c * 1.1, top), (back_[e], top)]
                for e in range(k):
                    A, B = prof(e, wear[e]), prof(e + 1, wear[e + 1]); u0, u1 = (((-ss[g]) / 8 + far[i * 5 + j]) for g in (e, e + 1)); hs = lambda q: (q[1] - y0) * .97 + .015
                    qd = [V(*A[0]), V(*B[0]), V(*B[1]), V(*A[1])]; N = unit((n[0], 0, n[1])); ix = [0, 1, 2, 0, 2, 3]; ix = ix if np.cross(np.subtract(qd[1], qd[0]), np.subtract(qd[2], qd[0])) @ N > 0 else ix[::-1]; m.raw(qd, [N] * 4, [(u0, hs(A[0])), (u1, hs(B[0])), (u1, hs(B[1])), (u0, hs(A[1]))], ix, "riser")
                    for h, (yy, st, mat) in enumerate(((.35, "clean", "concrete"), (.9, "clean", "concrete"), (2.2, "clean", "concrete"), (9, "clean", "floor"))): m.face([V(*A[h + 1]), V(*B[h + 1]), V(*B[h + 2]), V(*A[h + 2])], (n[0], yy, n[1]), mat, base=-2, style=st)
                if s1 < L - .1: g = p + d * s1; e = d * .22; m.face([V(g - e - o * .05, y0), V(g + e - o * .05, y0), V(g + e - o * .05, top - .02), V(g - e - o * .05, top - .02)], (n[0], 0, n[1]), "frond"); m.face([V(g - e - o * .05, top - .02), V(g + e - o * .05, top - .02), V(g + e - o * .8, top - .02), V(g - e - o * .8, top - .02)], (0, 1, 0), "frond")
            if L < 5: W.hanging(m, p, q, n, y0 + .6, .45, 8); continue
            for s0, s1 in D.segments(0, L, 8.0):
                a_, b_ = p + d * s0, p + d * s1
                if i == 3 and j in (1, 2, 3): W.barnacles(m, V(a_, y0 + .02), V(b_, y0 + .6), (n[0], 0, n[1]), 9, (.013, .032), .10)
        for sg in (-1, 1): m.face([(sg * a, -2, 33), (sg * (a + .8), -2, 33), (sg * (a + .8), top, 33), (sg * (a + .12), top, 33), (sg * a, top - .12, 33)], (0, 0, 1), base=-2)
    for sg, f in ((-1, "E"), (1, "W")):                      # irons in the risers, rings, and by the gate a ladder whose foot is gone
        for i in range(4):
            with W.On(m, sg * (12 - .8 * (i + 1)), f) as o:
                for z in (-6.6, 26.4) if i % 2 else (9.4, 26.4) if i else (-6.6, 9.4, 26.4): W.rungs(m, o.u(z), STEPS[i] - 1.0, STEPS[i] - .12, .46, .13)
        with W.On(m, sg * 11.94, f) as o:
            for z in (-15, 4.6, 13, 21, 29): W.ring_plate(m, o.u(z), 2.55)
        with W.On(m, sg * 12, f) as o:
            u = o.u(34.4); low = .55
            for e in (-.23, .23): m.tube([(u + e, 3.35, .35), (u + e, 3.42, .05), (u + e, 3.2, -.13), (u + e, low + .9, -.13), (u + e * 1.1, low + (.1 if e < 0 else -.25), -.2)], .03, 6, "iron")
            for y in np.arange(low + .35, 3.1, .3): m.tube([(u - .23, y, -.13), (u + .23, y, -.13)], .016, 5, "iron", True)
            for y in (1.4, 2.7):
                for e in (-.23, .23): m.box((u + e - .04, y - .04, -.13), (u + e + .04, y + .04, .02), .005, "iron", skip="s", near=True)
            W.hanging(m, (u - .3, -.14), (u + .3, -.14), (0, -1), low + .6, .5, 14)


def brink(m, x, sg, z0, z1):
    """The rim of the dock wall: worn cope stones, and a crane rail let in behind them. sg: the way the water lies."""
    r = np.random.default_rng(int(abs(x)) + (sg > 0))
    for a, b in D.segments(z0, z1, 2.0):
        e = r.uniform(-.012, .02); t = r.uniform(.055, .085); p, q = sorted((x + sg * (.05 + e), x - sg * .62)); m.box((p, 2.62, a + .008), (q, 3 + t, b - .008), .055, "floor", skip="b")
    for a, b in D.segments(z0, z1, 6.0):
        if r.uniform() < .12: continue
        c = x - sg * 1.0; m.box((c - .035, 3.05, a + .01), (c + .035, 3.11, b - .01), .012, "steel"); m.box((c - .02, 3.0, a + .01), (c + .02, 3.06, b - .01), 0, "steel", skip="b"); m.box((c - .075, 3.0, a + .01), (c + .075, 3.018, b - .01), 0, "steel", skip="b")
        for z in np.arange(a + .75, b, 1.5):
            for d in (-.1, .1): m.box((c + d - .03, 3.0, z - .05), (c + d + .03, 3.04, z + .05), 0, "iron", near=True)
    for z in np.arange(z0 + 1.2, z1, 4.0): W.hanging(m, (x + sg * .05, z), (x + sg * .05, z + 2.4), (sg, 0), 2.72, .3, 5)


PIERS = (-26.5, -19.5, -3.6, 4.0, 12.6, 19.6, 25.6, 31.6); RUNWAY = 8.62; ARM = 9.2      # z of the runway's piers, its underside, z of the arm


@D.look("runway_pier")
def runway_pier(m, lo, hi, q):
    """A cast pier on the dock wall: a wide foot, cut edges, and a head that grows out to carry the beam."""
    c = (lo + hi) / 2; x, z = c[0], c[2]; y0, y1 = lo[1], hi[1]
    def ring(w, d, k): return [(-w + k, -d), (w - k, -d), (w, -d + k), (w, d - k), (w - k, d), (-w + k, d), (-w, d - k), (-w, -d + k)]
    rows = [(y0, .52, .52, .08), (y0 + .5, .52, .52, .08), (y0 + .62, .4, .4, .09), (y1 - 1.5, .36, .36, .09), (y1 - .75, .42, .86, .09), (y1, .42, .86, .09)]
    for (ya, *a), (yb, *b) in zip(rows, rows[1:]):
        A, B = ring(*a), ring(*b)
        for i in range(8): j = (i + 1) % 8; m.face([(x + A[i][0], ya, z + A[i][1]), (x + A[j][0], ya, z + A[j][1]), (x + B[j][0], yb, z + B[j][1]), (x + B[i][0], yb, z + B[i][1])], (A[i][0] + A[j][0], .3 * (a[0] - b[0]), A[i][1] + A[j][1]), base=y0 - 3)
    m.face([(x + p[0], y1, z + p[1]) for p in ring(.42, .86, .09)], (0, 1, 0), style="clean")
    for d in (-.55, .55): m.box((x - .3, y1, z + d - .18), (x + .3, y1 + .10, z + d + .18), .02, "rubber")
    with W.On(m, x - .40, "W") as o: W.bundle(m, o.u(z) + .12, y0 + .3, y1 - 1.2, 2, .028, .09)
    D.fringe(m, lo, hi, .3, 2)


def runway(m, x=-15.0):
    """A beam of plate and angle on the piers, open to the weather for a hundred years; on it the arm with its walk and its hook."""
    y0 = RUNWAY + .1; h = 1.0; y1 = y0 + h; r = m.rng; z0, z1 = PIERS[0] - 1.6, PIERS[-1] + 2.2; bays = [(a, b) for a, b in D.segments(z0, z1, 7.4)]
    for i, (a, b) in enumerate(bays):
        for sg in (-1, 1):
            for y in (y0, y1 - .14): m.box((x + sg * .34 - .14, y, a + .01), (x + sg * .34 + .14, y + .14, b - .01), .015, "steel", skip="")     # chords
            n = max(3, round((b - a) / 1.05)); zs = np.linspace(a + .06, b - .06, n + 1)
            for k, z in enumerate(zs):
                m.box((x + sg * .34 - .05, y0 + .12, z - .05), (x + sg * .34 + .05, y1 - .12, z + .05), 0, "steel", skip="bt")
                if k < n: u, v = (zs[k], zs[k + 1]) if k % 2 else (zs[k + 1], zs[k]); m.tube([(x + sg * .34, y0 + .1, u), (x + sg * .34, y1 - .1, v)], .04, 5, "steel")
        for z in np.linspace(a + .06, b - .06, max(3, round((b - a) / 2.1)) + 1): m.box((x - .4, y1 - .1, z - .05), (x + .4, y1 - .02, z + .05), 0, "steel", skip="")
        m.box((x + .28, y1, a + .02), (x + .40, y1 + .10, b - .02), .02, "steel"); m.box((x - .40, y1, a + .02), (x - .28, y1 + .10, b - .02), .02, "steel")
    m.tube([(x + .62, y0 + .3, z) for z in np.linspace(z0, z1 - 2, 24)], .05, 7, "cable"); m.tube([(x + .64, y0 + .16 + .05 * math.sin(z), z) for z in np.linspace(z0, z1 - 8, 24)], .04, 7, "cable")
    for z in (z0, z1):                                       # stops at both ends
        m.box((x - .45, y1 + .08, z - .1 if z > 0 else z), (x + .45, y1 + .5, z if z > 0 else z + .1), .03, "steel", skip="")
    # the arm: two box girders over the dock, a walk with a rail, the hoist at the end
    z, y, x0, x1 = ARM, y1 + .32, x - 1.6, -6.9
    for sg in (-1, 1):
        for e in (-.8, .8): m.lathe((x + sg * .34, y - .16, z + e), "x", [(-.07, 0), (-.07, .19), (.07, .19), (.07, 0)], 14, "steel")
    m.box((x - .6, y - .12, z - 1.15), (x + .6, y + .1, z + 1.15), .04, "steel", skip="")
    for sg in (-1, 1):
        prof = [(x0, y + .1), (x + 1.2, y + .02), (x1, y + .34), (x1, y + .78), (x0, y + .78)]
        for a, b in zip(prof, prof[1:] + prof[:1]): m.face([(a[0], a[1], z + sg * .55 - .09), (b[0], b[1], z + sg * .55 - .09), (b[0], b[1], z + sg * .55 + .09), (a[0], a[1], z + sg * .55 + .09)], (b[1] - a[1], a[0] - b[0], 0), "steel")
        for d in (-.09, .09): m.face([(a[0], a[1], z + sg * .55 + d) for a in prof], (0, 0, d), "steel")
        for u in np.arange(x0 + .6, x1, 1.15): m.box((u - .02, y + .1 + .0, z + sg * .55 - .13), (u + .02, y + .76, z + sg * .55 + .13), 0, "steel", skip="bt")
        m.box((x0, y + .76, z + sg * .55 - .15), (x1, y + .81, z + sg * .55 + .15), .01, "steel", skip="")
    for u in np.arange(x0 + .3, x1, 1.6): m.box((u - .04, y + .5, z - .5), (u + .04, y + .6, z + .5), 0, "steel", skip="ns")
    m.box((x0 - .5, y - .1, z - .75), (x0 + .7, y + .95, z + .75), .06, "steel", skip="")                                   # counterweight
    for sg in (-1, 1):                                       # the walk's rail
        w = z + sg * 1.05; m.box((x0 + .7, y + .78, min(z + sg * .5, w)), (x1 + .5, y + .82, max(z + sg * .5, w)), 0, "steel", skip="")
        us = np.arange(x0 + .8, x1 + .5, 1.35)
        for u in us: m.box((u - .025, y + .8, w - .025), (u + .025, y + 1.85, w + .025), 0, "steel", skip="")
        for h_ in (1.3, 1.83): m.tube([(us[0], y + h_, w), ((us[0] + us[-1]) / 2, y + h_ - (.05 if sg > 0 else 0), w), (us[-1], y + h_, w)], .025, 5, "steel")
    hoist(m, x1 + .55 - 1.5, y + .08, z, 2.35)


def hoist(m, x, y, z, drop, k=1.35):
    """A crab between the girders, four falls, a block with cheeks and a ramshorn-free single hook."""
    m.box((x - .55, y - .05, z - .42), (x + .55, y + .5, z + .42), .05, "steel", skip=""); m.lathe((x, y + .02, z), "z", [(-.4, 0), (-.4, .3), (-.34, .24), (.34, .24), (.4, .3), (.4, 0)], 14, "steel"); b = y - drop
    for e in (-.17, .17):
        for f in (-.09, .09): m.tube([(x + e * k, y, z + f), (x + e * k, b + .3 * k, z + f)], .014, 5, "iron")
    for sg in (-1, 1): m.prism([(x - .24 * k, b + .4 * k), (x + .24 * k, b + .4 * k), (x + .30 * k, b + .1 * k), (x + .12 * k, b - .24 * k), (x - .12 * k, b - .24 * k), (x - .30 * k, b + .1 * k)], "z", z + sg * .15 * k - .02, z + sg * .15 * k + .02, "steel")
    m.lathe((x, b + .1 * k, z), "z", [(-.13 * k, 0), (-.13 * k, .22 * k), (.13 * k, .22 * k), (.13 * k, 0)], 14, "steel"); m.lathe((x, b - .2 * k, z), "y", [(-.14 * k, 0), (-.14 * k, .09 * k), (.06 * k, .09 * k), (.06 * k, 0)], 10, "steel")
    r = .19 * k; c = b - .62 * k; pts = [(x, b - .3 * k, z), (x, c + r * 1.1, z)] + [(x + r * math.sin(t), c + r * math.cos(t), z) for t in np.linspace(.35, 4.5, 11)]; m.tube(pts, .055 * k, 8, "steel"); m.tube([pts[-1], np.add(pts[-1], (-.02, .10 * k, 0))], .035 * k, 6, "steel")


@D.look("keel_block")
def keel_block(m, lo, hi, q):
    """A cast block, two courses of baulks across each other on it, and a pair of wedges driven from both sides."""
    x0, y0, z0 = lo; x1, y1, z1 = hi; r = m.rng; j = r.uniform(-.03, .03, 4)
    m.box((x0, y0, z0), (x1, y0 + 1.0, z1), .07, base=y0); y = y0 + 1.0
    for a, b in D.segments(z0 + .02, z1 - .02, .4): e = r.uniform(-.05, .05); m.box((x0 - .06 + e, y, a + .008), (x1 + .06 + e, y + .22, b - .008), 0, "timber", skip="")
    y += .22; k = r.uniform(-.07, .07)
    for w0, w1, d in ((z0 + .12, z1 - .5, 1), (z0 + .5, z1 - .12, -1)):          # the wedges
        h0, h1 = (.05, .18) if d > 0 else (.18, .05); x = (x0 + x1) / 2 + d * .001
        m.prism([(w0 - (.14 + k if d > 0 else 0), y), (w1 + (.14 - k if d < 0 else 0), y), (w1 + (.14 - k if d < 0 else 0), y + h1), (w0 - (.14 + k if d > 0 else 0), y + h0)], "x", x0 + .12 if d > 0 else x + .04, x - .04 if d > 0 else x1 - .12, "timber")
    if r.uniform() < .5: sg = r.choice((-1, 1)); m.tube([((x0 + x1) / 2 + sg * .3, y0 + .98, z0 - .03), ((x0 + x1) / 2 + sg * .3, y0 + 1.0, z0 - .06), ((x0 + x1) / 2 + sg * .32, y0 + 1.3, z0 - .06)], .012, 4, "iron", True)
    D.fringe(m, lo, hi, .4, 3.5)
    if abs((x0 + x1) / 2) > 2: sg = 1 if x0 > 0 else -1; x = x1 if sg > 0 else x0; W.barnacles(m, (x, y0 + .02, z0), (x, y0 + .5, z1), (sg, 0, 0), 9, (.012, .032))


# --- Rooms ------------------------------------------------------------------------------------------------------------------
@D.look("plate_rolls")
def plate_rolls(m, lo, hi, q):
    """Bending rolls: two rollers below, one above between two cast heads, gears at one end, a plate still in them half bent."""
    c = (lo + hi) / 2; ax = 0 if hi[0] - lo[0] > hi[2] - lo[2] else 2; m.push(c[0], lo[1], c[2], 0 if ax == 0 else 90); L, H = (hi[ax] - lo[ax]) / 2, hi[1] - lo[1]; w = (hi[2 - ax] - lo[2 - ax]) / 2
    m.box((-L, 0, -w), (L, .22, w), .04, "steel")
    for sg in (-1, 1):
        x = sg * (L - .28); o = [(-w + .04, .2), (w - .04, .2), (w - .1, .55), (.24, H - .02), (-.24, H - .02), (-w + .1, .55)]; m.prism(o, "x", x - .14, x + .14, "steel"); m.prism([(p[0] * .7, .3 + (p[1] - .3) * .75) for p in o], "x", x + sg * .13, x + sg * .17, "iron")
    for z, y, r in ((-.27, .46, .15), (.27, .46, .15), (0, .84, .17)): m.lathe((0, y, z), "x", [(-L + .3, 0), (-L + .3, r), (L - .3, r), (L - .3, 0)], 18, "steel"); m.lathe((L - .12, y, z), "x", [(-.05, 0), (-.05, r + .06), (.08, r + .06), (.08, .05), (.12, .05), (.12, 0)], 20, "iron")
    P = [(-1.35, 1.12), (-.7, .80), (-.27, .64), (0, .645), (.3, .70), (.62, .98), (.78, 1.35), (.72, 1.7)]; a, b = -L + .7, L - 1.1
    for p, q_ in zip(P, P[1:]):
        for sg in (-1, 1): n = np.array([0, q_[0] - p[0], p[1] - q_[1]]) * sg; o = unit(n) * .008; m.face([np.add((a, p[1], p[0]), o), np.add((b, p[1], p[0]), o), np.add((b, q_[1], q_[0]), o), np.add((a, q_[1], q_[0]), o)], n, "steel")
    m.lathe((-L - .02, .84, 0), "x", [(-.05, .0), (-.05, .05), (0, .05)], 8, "steel"); m.tube([(-L - .06, .84 + .3 * math.cos(t), .3 * math.sin(t)) for t in np.linspace(0, math.tau, 19)[:-1]], .022, 6, "iron", closed=True)
    for t in (0, math.tau / 3, 2 * math.tau / 3): m.tube([(-L - .06, .84, 0), (-L - .06, .84 + .3 * math.cos(t), .3 * math.sin(t))], .016, 5, "iron")
    m.pop(); D.fringe(m, lo, hi, .2, 2)


def bending_slab(m, x, z, w=5.0, d=4.0, y=1.0):
    """The iron slab the frames were bent on: a grid of square holes, dogs and pins in them, a frame half round."""
    m.box((x - w / 2 + .06, y - .02, z - d / 2 + .06), (x + w / 2 - .06, y + .05, z + d / 2 - .06), .02, "steel"); t = y + .053
    for i in range(int(w / .36)):
        for j in range(int(d / .36)): u, v = x - w / 2 + .4 + i * .36, z - d / 2 + .4 + j * .36; m.face([(u - .05, t, v - .05), (u + .05, t, v - .05), (u + .05, t, v + .05), (u - .05, t, v + .05)], (0, 1, 0), "seal", near=True) if u < x + w / 2 - .3 and v < z + d / 2 - .3 else None
    R = 3.4; arc = [(x - 2.0 + R * math.sin(a), z - 2.2 + R * (1 - math.cos(a)) + .55) for a in np.linspace(.05, 1.12, 13)]
    for (x0, z0), (x1, z1) in zip(arc, arc[1:]):
        e = np.array([-(z1 - z0), x1 - x0]); e = e / np.linalg.norm(e) * .10; o = (e[0], 0, e[1])
        for sg in (-1, 1): m.face([(x0 + sg * e[0] * .12, t, z0 + sg * e[1] * .12), (x1 + sg * e[0] * .12, t, z1 + sg * e[1] * .12), (x1 + sg * e[0] * .12, t + .18, z1 + sg * e[1] * .12), (x0 + sg * e[0] * .12, t + .18, z0 + sg * e[1] * .12)], np.multiply(o, sg), "steel")
        m.face([(x0 - e[0], t + .18, z0 - e[1]), (x1 - e[0], t + .18, z1 - e[1]), (x1 + e[0], t + .18, z1 + e[1]), (x0 + e[0], t + .18, z0 + e[1])], (0, 1, 0), "steel")
    for (a, b) in arc[1::3]:
        if abs(a - x) < .95 and abs(b - z) < 1.0: continue       # a stores box stands there
        m.lathe((a + .16, t, b - .10), "y", [(0, .045), (.24, .045), (.24, .06), (.28, .06), (.28, 0)], 8, "iron"); m.tube([(a - .30, t + .01, b + .34), (a - .28, t + .3, b + .32), (a - .02, t + .22, b + .08)], .03, 6, "iron")


def plates_up(m, u0, u1, out=.75, n=7, h=2.1):
    """Sheets leaning in a rack against a wall (drawn on it, x along it): only where a solid stands."""
    r = m.rng
    for i in range(n):
        z = -.12 - (out - .2) * i / n; w = r.uniform(.6, .95) * (u1 - u0); a = u0 + r.uniform(0, (u1 - u0) - w); hh = h * r.uniform(.62, 1)
        for sg in (-1, 1): m.face([(a, .04, z - .12 + sg * .006), (a + w, .04, z - .12 + sg * .006), (a + w, hh, z + sg * .006), (a, hh * r.uniform(.96, 1), z + sg * .006)], (0, 0, sg), "steel")
        m.face([(a, hh, z - .006), (a + w, hh, z - .006), (a + w, hh, z + .006), (a, hh, z + .006)], (0, 1, 0), "iron")


def valve(m, u, y, z, r=.26):
    """A hand wheel on its spindle, looking out of the wall."""
    m.tube([(u, y, z + .35), (u, y, z)], .03, 6, "steel"); m.tube([(u + r * math.cos(t), y + r * math.sin(t), z) for t in np.linspace(0, math.tau, 19)[:-1]], .022, 6, "iron", closed=True)
    for t in np.linspace(.3, .3 + math.tau, 6)[:-1]: m.tube([(u, y, z), (u + r * math.cos(t), y + r * math.sin(t), z)], .014, 5, "iron", True)


def pump_wall(m, at, z0, z1, risers):
    """The back wall of the pump bay: a great main over your head, its valves, and the two risers that stand free."""
    with W.On(m, at, "E") as o:
        a, b = o.u(z0), o.u(z1); y = 3.7; m.tube([(a, y, -.55), ((a + b) / 2, y, -.55), (b, y, -.55)], .32, 18, "steel")
        for u in np.linspace(a + .8, b - .8, 5): m.lathe((u, y, -.55), "x", [(-.09, 0), (-.09, .42), (-.01, .42), (-.01, .40), (.01, .40), (.01, .42), (.09, .42), (.09, 0)], 18, "steel"); m.prism([(0, y - .3), (-.9, y - .3), (-.9, y - .42), (0, y - 1.1)], "x", u + .3, u + .42, "steel")
        for q in risers:
            u = o.u(q); m.tube([(u, .1, -.6), (u, 1.7, -.6), (u, 3.42, -.6)], .19, 14, "steel"); m.box((u - .34, 0, -.94), (u + .34, .3, -.26), .05)
            for yy in (.42, 1.2, 2.3, 3.2): m.lathe((u, yy, -.6), "y", [(-.05, 0), (-.05, .28), (.05, .28), (.05, 0)], 14, "steel")
            m.lathe((u, 1.72, -.6), "y", [(-.42, .20), (-.2, .30), (.2, .30), (.42, .20)], 14, "steel"); m.lathe((u, 1.72, -.6), "z", [(-.36, 0), (-.36, .15), (0, .15)], 12, "steel"); valve(m, u, 1.72, -1.02 + .1, .25)
        for k in range(3): u = a + (b - a) * (.56 + .1 * k); W.pipe(m, [(u, 3.45, -.55), (u, 3.0, -.55), (u, 2.75, -.2), (u, 2.75, .02)], .07, 9)


def rigging(m, at, z0, z1, free=(0, 0)):
    """The loft's wall: coils of wire and rope on pegs, blocks, strops; over the floor two beams with chains and tackles."""
    r = m.rng
    with W.On(m, at, "E") as o:
        a, b = o.u(z0), o.u(z1); m.box((a, 2.62, -.10), (b, 2.86, 0), .02, "timber", skip="s"); us = np.arange(a + .5, b - .3, .82)
        for i, u in enumerate(us):
            if free[0] < (u if o.f in "EN" and o.u(1) > 0 else -u) < free[1]: continue
            m.tube([(u, 2.76, -.02), (u, 2.74, -.24), (u, 2.80, -.27)], .025, 6, "iron")
            if i % 5 == 4:                                   # a block on a strop
                m.tube([(u, 2.78, -.14), (u - .05, 2.5, -.12), (u, 2.35, -.12)], .02, 5, "cable"); m.lathe((u, 2.2, -.10), "z", [(-.07, 0), (-.07, .15), (.07, .15), (.07, 0)], 12, "timber"); m.tube([(u, 2.08, -.1), (u, 1.98, -.1), (u + .06, 1.92, -.1), (u + .02, 1.86, -.1)], .02, 5, "iron"); continue
            mat = "cable" if i % 3 else "canvas"; R = r.uniform(.2, .3); H = r.uniform(.42, .62)
            for k in range(3): e = r.uniform(-.05, .05); m.tube([(u + (R + e) * math.sin(t), 2.78 - H - .02 * k + (H + e) * math.cos(t), -.06 - .03 * k) for t in np.linspace(0, math.tau, 12)[:-1]], .028 if i % 3 else .034, 4, mat, k > 0, closed=True)


def drape(m, x, z0, z1, y, long, mat="canvas"):
    """A sail thrown over a beam that runs along z: both ends hang down in folds, not to the same height."""
    r = m.rng; n = max(8, int((z1 - z0) / .19)); zs = np.linspace(z0, z1, n + 1); rag = r.uniform(-.05, .05, (n + 1, 2)); rag[r.integers(2, n - 2, 2)] -= .35; ph = r.uniform(0, 6, 4); low = [long * (r.uniform(.75, 1.0) + .08 * math.sin(k * .5 + ph[0])) for k in range(2)]
    rows = [(-1, 1.0), (-1, .66), (-1, .33), (-1, .02), (0, 0), (1, .02), (1, .33), (1, .66), (1, 1.0)]; pos, idx = [], []
    for z, k in zip(zs, range(n + 1)):
        for sg, f in rows:
            L = low[sg > 0] * (1 + .10 * math.sin(k * .21 + ph[1 + (sg > 0)]) + rag[k, int(sg > 0)] * (f > .9)); fold = (.085 * math.sin(k * .9 + ph[2] + sg) + .05 * math.sin(k * 1.9 + ph[3] + 2 * f)) * min(1, .15 + f * 1.8); pos.append((x + sg * (.2 + fold + .05 * f), y + (.06 if not sg else 0) - L * f, z + .03 * math.sin(k * 1.7 + 3 * f)))
    P = np.array(pos); N = np.zeros_like(P); c = len(rows)
    for i in range(n):
        for j in range(c - 1): q = i * c + j; idx += [q, q + c, q + c + 1, q, q + c + 1, q + 1]
    for a, b, d in np.array(idx).reshape(-1, 3): v = np.cross(P[b] - P[a], P[d] - P[a]); N[a] += v; N[b] += v; N[d] += v
    if N[4][1] < 0: N = -N; idx = idx[::-1]
    N /= np.linalg.norm(N, axis=1, keepdims=True) + 1e-9; uv = P[:, [2, 1]]; m.raw(P, N, uv, idx, mat); m.raw(P - N * .012, -N, uv, idx[::-1], mat)


def chains_from(m, x, y, z, low, link=.19):
    """A chain that hangs from a beam to `low`, a hook at its end."""
    n = int((y - low) / (link * 1.5))
    for i in range(n):
        yy = y - i * link * 1.5; q = [(-.035, 0), (.035, 0), (.04, -link), (.0, -link * 1.6), (-.04, -link)]; m.tube([(x + (a if i % 2 else 0), yy + b, z + (0 if i % 2 else a)) for a, b in q], .010, 4, "iron", True, closed=True)
    m.tube([(x, y, z), (x, low, z)], .012, 4, "iron"); m.tube([(x + .10 * math.sin(t), low - .14 + .10 * math.cos(t), z) for t in np.linspace(0, 4.4, 9)], .018, 5, "iron")


def loft(m, x0, x1, z0, z1):
    """Two timber beams across the bay, high over your head: sails drying, chains, tackles that wait."""
    y = 5.4
    for z in (z0, z1): m.box((x0, y, z - .14), (x1, y + .3, z + .14), .03, "timber", skip="")
    for i, x in enumerate(np.linspace(x0 + 1.0, x1 - 1.2, 5)):
        m.lathe((x, y + .42, z0 - .3), "z", [(0, 0), (0, .06), (z1 - z0 + .6, .06), (z1 - z0 + .6, 0)], 8, "steel")
        if i in (0, 1, 3): drape(m, x, z0 + .4 + i * .3, z1 - .5 - (i % 2) * .8, y + .46, (2.0, 2.4, 1.7, 1.8, 1.9)[i])
        else:
            for k in range(3): chains_from(m, x + .05, y + .36, z0 + .7 + k * (z1 - z0 - 1.4) / 2, (3.1, 2.75, 3.5)[(k + i) % 3])


def moulds(m, z, x0, x1):
    """The end wall of the plate bay: the moulds of her frames, bent up of battens, hung one over the other on pins."""
    r = np.random.default_rng(11)
    with W.On(m, z, "S") as o:
        us = sorted((o.u(x0), o.u(x1))); m.box((us[0], 5.7, -.09), (us[1], 5.9, .01), .015, "timber", skip="s")
        for i, u in enumerate(np.arange(us[0] + .6, us[1] - 2.0, 1.55)):
            H, w = r.uniform(2.3, 3.0), r.uniform(1.2, 1.75); d = -.05 - .03 * (i % 3); P = [(u, 5.8), (u + .02, 5.8 - H * .62)] + [(u + w * (1 - math.cos(t)) * .72, 5.8 - H * .62 - H * .38 * math.sin(t)) for t in np.linspace(.2, 1.45, 6)] + [(u + w, 5.8 - H - .02)]
            for (a, b), (c, e) in zip(P, P[1:]):
                L = math.hypot(c - a, e - b); n = np.array([b - e, c - a]) / L * .055; q = [(a - n[0], b - n[1], d), (c - n[0], e - n[1], d), (c + n[0], e + n[1], d), (a + n[0], b + n[1], d)]; m.face(q, (0, 0, -1), "timber")
                for s_ in (-1, 1): m.face([(a + s_ * n[0], b + s_ * n[1], d), (c + s_ * n[0], e + s_ * n[1], d), (c + s_ * n[0], e + s_ * n[1], d + .025), (a + s_ * n[0], b + s_ * n[1], d + .025)], (s_ * n[0], s_ * n[1], 0), "timber")
            for k in (2, 5): a, b = P[k], P[-1] if k < 5 else P[0]; m.tube([(a[0], a[1], d + .01), (b[0], a[1] + .25 if k < 5 else b[1] - .5, d + .01)], .022, 4, "timber")
            m.tube([(u, 5.8, 0), (u, 5.82, -.2)], .016, 5, "iron", True)


def watch_wall(m):
    """The long back wall of the control cabin: the riser of the dock's own pipes, gauges in a row, a shelf of blind boxes."""
    r = np.random.default_rng(5)
    with W.On(m, -28.6, "S") as o:
        W.bundle(m, o.u(-1.05), 3.1, 5.95, 3, .03, .09); W.box(m, o.u(-1.05), 4.55, .6, .8, .13); W.bundle(m, o.u(2.4), 3.1, 5.95, 2, .035, .1)
    with W.On(m, -22.4, "N") as o:
        for i in range(4):
            u = o.u(.4 + .42 * i - 0.2); m.lathe((u, 4.75, 0), "z", [(-.10, 0), (-.10, .13), (-.12, .15), (-.02, .15), (0, .13)], 18, "steel"); m.lathe((u, 4.75, -.101), "z", [(-.004, 0), (-.004, .125)], 18, "seal"); m.tube([(u, 4.75, -.108), (u + .08 * math.cos(1 + 1.7 * i), 4.75 + .08 * math.sin(1 + 1.7 * i), -.108)], .005, 3, "steel", True); m.tube([(u, 4.6, -.05), (u, 4.1, -.05)], .014, 5, "steel", True)
        a, b = sorted((o.u(-.1), o.u(1.6))); m.tube([(a, 4.1, -.05), (b, 4.1, -.05)], .03, 6, "steel"); m.tube([(b, 4.1, -.05), (b, 3.05, -.05)], .03, 6, "steel")
    with W.On(m, -4.8, "E") as o: W.bundle(m, o.u(-23.6), 3.1, 5.25, 4, .028, .085)


def fallen_deck(m, z0, z1, y):
    """What hangs from the hold's bent beams: torn deck plates, still held at one edge, and their stiffeners."""
    r = m.rng
    for x, z, w, l, yaw, dip in ((-5.5, 10.6, 2.2, 2.6, 90, 62), (5.5, 11.4, 2.0, 2.2, -90, 50), (-5.5, 15.2, 2.4, 1.9, 90, 38), (5.5, 19.6, 1.8, 2.8, -90, 66), (.8, 22.35, 3.0, 1.7, 180, 58)):      # each hangs from the ship's side, the last from the strip of deck at her bow
        m.push(x, y + .26, z, yaw); a = math.radians(dip); n = 7; us = np.linspace(-w / 2, w / 2, n + 1); e = l * (1 + r.uniform(-.28, .12, n + 1)); rows = np.linspace(0, 1, 5); bend = r.uniform(.1, .35)
        P = lambda i, f: np.array((us[i] + .05 * math.sin(f * 5 + i), -math.sin(a * (.55 + .45 * f)) * e[i] * f + .06 * math.sin(i * 1.1 + 3 * f) * f, math.cos(a * (.55 + .45 * f)) * e[i] * f + bend * f * f * math.sin(i * .9)))
        for i in range(n):
            for f, g in zip(rows, rows[1:]):
                q = [P(i, f), P(i + 1, f), P(i + 1, g), P(i, g)]; nn = unit(np.cross(q[1] - q[0], q[3] - q[0]))
                for sg in (-1, 1):
                    for tri in ((0, 1, 2), (0, 2, 3)): m.face([q[k] + nn * sg * .012 for k in tri], nn * sg, "steel")
        for i in (1, 4, 6):                                  # stiffeners under it
            for f, g in zip(rows, rows[1:]): A, B = P(i, f), P(i, g); m.face([A, B, B + (0, -.10, -.06), A + (0, -.10, -.06)], (1, 0, 0), "steel"); m.face([A, B, B + (0, -.10, -.06), A + (0, -.10, -.06)], (-1, 0, 0), "steel")
        m.pop()


@D.look("bunk")
def bunk(m, lo, hi, q):
    """Two berths of angle iron, one with its mattress rolled up, the other slept in."""
    c = (lo + hi) / 2; m.push(c[0], lo[1], c[2]); w, d, h = (hi[0] - lo[0]) / 2, (hi[2] - lo[2]) / 2, hi[1] - lo[1]; r = m.rng
    for a in (-1, 1):
        for b in (-1, 1): m.box((a * w - a * .05, 0, b * d - b * .05), (a * w, h, b * d), 0, "steel", skip="b")
    for i, y in enumerate((.42, 1.38)):
        for a in (-1, 1): m.box((a * w - a * .05, y, -d), (a * w, y + .09, d), .01, "steel", skip="")
        m.box((-w, y + .02, -d + .02), (w, y + .05, d - .02), 0, "steel", skip="")
        for b in (-1, 1): m.box((-w, y + .28, b * d - b * .04), (w, y + .32, b * d), 0, "steel", skip="")
        if i == (int(abs(c[2])) % 2): m.lathe((0, y + .24, d - .32), "x", [(-w + .06, 0), (-w + .06, .17), (-.1, .19), (.1, .19), (w - .06, .17), (w - .06, 0)], 12, "canvas"); continue
        blanket(m, (-w + .05, -d + .05), (w - .05, d - .06), y + .06, .13); m.box((-w + .1, y + .16, d - .5), (w - .1, y + .30, d - .1), .06, "canvas", skip="b")
    m.pop()


def blanket(m, a, b, y, h):
    """A mattress with a blanket thrown over it, its folds and the end that hangs."""
    nx, nz = 6, 12; r = m.rng; ph = r.uniform(0, 6, 4); xs, zs = np.linspace(a[0], b[0], nx + 1), np.linspace(a[1], b[1], nz + 1)
    H = np.array([[y + h * min(1, 1.6 * min(i, nx - i) / nx * 2 + .35) + .025 * math.sin(3.1 * k * .7 + i * 1.3 + ph[0]) + .02 * math.sin(i * 2.2 + ph[1] - k * .5) for i in range(nx + 1)] for k in range(nz + 1)])
    for i in (0, nx): H[2:7, i] = y - .16 + .05 * np.sin(np.arange(5) + ph[2])
    pos, nrm, uv, idx = [], [], [], []
    gz, gx = np.gradient(H, zs, xs)
    for k in range(nz + 1):
        for i in range(nx + 1): pos.append((xs[i] + (.03 * (1 if i else -1) if i in (0, nx) and 2 <= k < 7 else 0), H[k, i], zs[k])); nrm.append(unit((-gx[k, i], 1, -gz[k, i]))); uv.append((xs[i], zs[k]))
    for k in range(nz):
        for i in range(nx): q = k * (nx + 1) + i; idx += [q, q + nx + 1, q + nx + 2, q, q + nx + 2, q + 1]
    m.raw(pos, nrm, uv, idx, "sheet")


@D.look("mess_table")
def mess_table(m, lo, hi, q):
    c = (lo + hi) / 2; m.push(c[0], lo[1], c[2]); w, d, h = (hi[0] - lo[0]) / 2, (hi[2] - lo[2]) / 2, hi[1] - lo[1]
    for a, b in D.segments(-d, d, .27): m.box((-w, h - .05, a + .004), (w, h, b - .004), .008, "timber", skip="")
    for a in (-1, 1): m.box((a * (w - .3) - .03, h - .1, -d + .06), (a * (w - .3) + .03, h - .05, d - .06), 0, "timber", skip="t"); [m.tube([(a * (w - .3), h - .08, e * (d - .12)), (a * (w - .22), .02, e * (d - .02))], .028, 6, "steel") for e in (-1, 1)]
    for x, z in ((-.5, -.12), (.35, .16)): m.lathe((x, h, z), "y", [(0, .04), (.10, .045), (.10, .038), (.02, .034), (.02, 0)], 10, "steel", True)
    m.lathe((.1, h, -.1), "y", [(0, .10), (.015, .13), (.02, .13), (.008, .09), (.008, 0)], 14, "steel", True); m.pop()


@D.look("stove")
def stove(m, lo, hi, q):
    """A drum made into a stove, its pipe up through the deck."""
    c = (lo + hi) / 2; x, z, y = c[0], c[2], lo[1]; r = .3; m.lathe((x, y, z), "y", [(.16, 0), (.16, r), (.45, r), (.46, r + .012), (.48, r), (.76, r), (.77, r + .012), (.79, r), (1.05, r), (1.05, .1), (1.05, 0)], 18, "steel")
    for t in (.5, 2.6, 4.7): m.tube([(x + .2 * math.cos(t), y + .2, z + .2 * math.sin(t)), (x + .27 * math.cos(t), y, z + .27 * math.sin(t))], .02, 5, "iron")
    m.tube([(x - .1, y + 1.0, z - .1), (x - .1, y + 4.0, z - .1), (x - .1, 6.98, z - .1)], .07, 9, "iron"); m.box((x - .16, y + .32, z + r - .02), (x + .16, y + .58, z + r + .02), .015, "iron", skip="n"); m.lathe((x - .1, 6.86, z - .1), "y", [(0, 0), (0, .16), (.1, .16)], 12, "steel")
    m.lathe((x + .1, y + 1.05, z + .08), "y", [(0, .10), (.14, .11), (.16, .08), (.17, 0)], 12, "iron", True)


# --- Cover that a dock has lying about ----------------------------------------------------------------------------------
@D.look("high_crib", "low_crib")
def crib(m, lo, hi, q):
    """Baulks piled crosswise, as a dock keeps them to stand a ship on: the courses along it, the short ones across, all of them
    weathered, some with their ends split off, iron dogs that hold them."""
    from causeway import foot, lengthwise
    L, H, W = lengthwise(m, lo, hi); r = m.rng; n = max(3, round(H / .36)); h = H / n; m.box((-L / 2 + .24, 0, -W / 2 + .30), (L / 2 - .24, H - .1, W / 2 - .30), 0, "timber", skip="b")
    for i in range(n):
        y0, y1 = i * h + (.012 if i else -.12), (i + 1) * h - .006
        if i % 2 == 0:
            k = 2; w = .33
            for j in range(k):
                z = -W / 2 + w / 2 + (W - w) * j / (k - 1) + r.uniform(-.012, .012); a, b = -L / 2 + r.uniform(-.03, .16), L / 2 - r.uniform(-.03, .16); cut = r.uniform(-.25, .25) * L if L > 2.6 else None
                for u0, u1 in (((a, cut - .008), (cut + .008, b)) if cut is not None else ((a, b),)): m.box((u0, y0, z - w / 2), (u1, y1, z + w / 2), 0, "timber", skip="" if i else "b")
        else:
            for u in np.linspace(-L / 2 + .2, L / 2 - .2, max(2, round(L / 1.0) + 1)): u += r.uniform(-.06, .06); e = r.uniform(-.02, .07, 2); m.box((u - .165, y0, -W / 2 - e[0]), (u + .165, y1, W / 2 + e[1]), 0, "timber", skip="")
    for u in (-L * .28, L * .33):
        for z in (-W / 2 - .02, W / 2 + .02): y = h * r.integers(1, max(2, n - 1)); m.tube([(u - .16, y - .06, z * .97), (u - .16, y - .06, z), (u + .16, y + h * .8, z), (u + .16, y + h * .8, z * .97)], .014, 4, "iron", True)
    m.pop(); foot(m, lo, hi)


@D.look("high_section", "low_section", "high_section_turned")
def section(m, lo, hi, q):
    """A piece out of a ship's double bottom, stood up: skin behind, floors with their lightening holes, girders, burnt edges."""
    from causeway import foot, lengthwise
    L, H, W = lengthwise(m, lo, hi); r = m.rng; a, w = L / 2, W / 2; m.push(0, 0, 0, 180 if q["name"].endswith("turned") else 0); rows = 1 if H < 2 else 2; back = -w + min(.34, W * .42); t = .022
    m.box((-a + .03, -.1, back), (a - .03, H - .05, w), .05, "hull", base=0); us = np.linspace(-a + .05, a - .05, max(3, round(L / .72) + 1)); us[1:-1] += r.uniform(-.05, .05, len(us) - 2); ys = [.0, H] if rows == 1 else [.0, H * .5, H]
    for i, u in enumerate(us):                               # the floors: you look at their edges, and between them into the dark
        top = H - (0 if i % 3 else r.uniform(.0, .22)); m.box((u - t, -.05, -w + .03), (u + t, top, back + .02), 0, "steel", skip="s"); m.box((u - .075, -.05, -w), (u + .075, top - .02, -w + .035), 0, "steel", skip="")
    for y in ys: m.box((-a, y - .03 if y else .02, -w + .015), (a - (r.uniform(.0, .3) if y == H else 0), y + .012 if y else .10, back + .03), 0, "steel", skip="s")
    for i, (u0, u1) in enumerate(zip(us, us[1:])):
        for y0, y1 in zip(ys, ys[1:]):
            c, y = (u0 + u1) / 2, (y0 + y1) / 2 + .02; k = min(u1 - u0, y1 - y0) * .29; kind = r.uniform()
            if kind < .34:                                   # a tight floor: no hole, a stiffener down its middle, sometimes a doubling plate
                m.box((c - .02, y0 + .1, back - .09), (c + .02, y1 - .06, back + .01), 0, "steel", skip="s")
                if kind < .15: m.box((u0 + .08, y - .3, back - .03), (u1 - .08, y + .22, back + .01), .008, "hull", skip="s")
                continue
            if kind < .52: k *= .55; y += (.24 if kind < .43 else -.22)
            m.lathe((c, y, back - .012), "z", [(-.03, k * .94), (-.03, k * 1.14), (.02, k * 1.16)], 14, "steel"); m.lathe((c, y, back - .004), "z", [(-.004, 0), (-.004, k)], 14, "seal")
            if (i + rows) % 3 == 1: m.prism([(u0 + .02, y0 + .1), (u0 + .26, y0 + .1), (u0 + .02, y0 + .42)], "z", -w + .05, -w + .075, "steel")
    n = max(5, round(L / .4)); x = np.linspace(-a, a, n + 1); up = r.uniform(.0, .09, n + 1)      # what the burner left of the skin
    for i in range(n):
        for z, sg in ((w - .012, -1), (w, 1)): m.face([(x[i], H - .06, z), (x[i + 1], H - .06, z), (x[i + 1], H + up[i + 1], z), (x[i], H + up[i], z)], (0, 0, sg), "steel")
    if H > 2:                                                # the end where it was torn, not burnt: skin and one floor stand up over the rest
        X = np.linspace(a - 1.15, a - .03, 6); Y = H + np.array([0, .10, .34, .62, .55, .78]); Z = w + np.array([0, -.02, -.05, -.14, -.12, -.24])
        for i in range(5):
            for e, sg in ((0, 1), (-.02, -1)): m.face([(X[i], H - .1, w + e), (X[i + 1], H - .1, w + e), (X[i + 1], Y[i + 1], Z[i + 1] + e), (X[i], Y[i], Z[i] + e)], (0, 0, sg), "hull")
        u = us[-3]; m.prism([(-w + .1, H - .1), (back, H - .1), (back, H + .30), (-w + .22, H + .46), (-w + .16, H + .2)], "x", u - .02, u + .02, "steel")
        m.tube([(-a * .55, H * .5, w * .1), (-a * .55, H + .30, w * .1), (-a * .55 + .06, H + .52, w * .05)], .06, 8, "iron"); m.lathe((-a * .55, H + .12, w * .1), "y", [(0, .06), (0, .12), (.03, .12), (.03, .06)], 10, "iron")
    for u in (-a * .5, a * .45): m.tube([(u, H - .02, w * .4), (u, H + .13, w * .4), (u + .16, H + .13, w * .4), (u + .16, H - .02, w * .4)], .025, 5, "iron")
    for u in (-a * .8, a * .8): m.box((u - .16, -.04, -w - .12), (u + .16, .12, w + .1), .02, "timber", skip="b")
    m.pop(); m.pop(); foot(m, lo, hi)


@D.look("low_pigs")
def pigs(m, lo, hi, q):
    """Ballast: bars of cast iron, piled course on course."""
    from causeway import foot, lengthwise
    L, H, W = lengthwise(m, lo, hi); r = m.rng; n = round(H / .15); h = H / n; m.box((-L / 2 + .1, 0, -W / 2 + .1), (L / 2 - .1, H - .08, W / 2 - .1), 0, "seal", skip="b")
    for i in range(n):
        y = i * h
        if i % 2: k = round(W / .17); cells = [(-L / 2 + (L / 3) * a + .01, -L / 2 + (L / 3) * (a + 1) - .01, -W / 2 + W * b / k + .008, -W / 2 + W * (b + 1) / k - .008) for a in range(3) for b in ((0, k - 1) if i < n - 1 else range(k))]
        else: k = round(L / .17); cells = [(-L / 2 + L * a / k + .008, -L / 2 + L * (a + 1) / k - .008, -W / 2, W / 2) for a in range(k)]
        for x0, x1, z0, z1 in cells:
            if i == n - 1 and r.uniform() < .3: continue
            d = r.uniform(-.012, .012, 2); m.box((x0 + d[0], y + .004, z0 + d[1]), (x1 + d[0], y + h, z1 + d[1]), .0, "steel" if r.uniform() < .8 else "iron", skip="b")
    m.pop(); foot(m, lo, hi)
    for _ in range(5): c = (lo + hi) / 2; m.push(c[0] + r.uniform(-1, 1) * (hi[0] - lo[0] + .8) * .7, lo[1], c[2] + r.uniform(-1, 1) * (hi[2] - lo[2] + .8) * .7, r.uniform(0, 180)); m.box((-.3, -.02, -.07), (.3, .10, .07), .01, "steel"); m.pop()


@D.look("cargo_cases")
def cases(m, lo, hi, q):
    """Cargo as it was stowed: cases of planks on dunnage, two high, lashed down over their tops; one was forced and is empty."""
    r = m.rng; ax = 0 if hi[0] - lo[0] >= hi[2] - lo[2] else 2; c = (lo + hi) / 2; m.push(c[0], lo[1], c[2], 0 if ax == 0 else 90); L, H, W = hi[ax] - lo[ax], hi[1] - lo[1], hi[2 - ax] - lo[2 - ax]; n = max(1, round(L / 1.35)); rows = 2 if H > 1.7 else 1; h = (H - .1) / rows
    for u in np.linspace(-L / 2 + .25, L / 2 - .25, n + 1): m.box((u - .06, -.02, -W / 2), (u + .06, .1, W / 2), 0, "timber", skip="b")
    for i in range(n):
        for k in range(rows):
            x0, x1 = -L / 2 + L * i / n + r.uniform(.01, .05), -L / 2 + L * (i + 1) / n - r.uniform(.01, .05); y0, y1 = .1 + k * h, .1 + (k + 1) * h - .01; z0, z1 = -W / 2 + r.uniform(.03, .09), W / 2 - r.uniform(.03, .09); m.box((x0 + .02, y0, z0 + .02), (x1 - .02, y1, z1 - .02), 0, "seal")
            open_ = i == n - 1 and k == rows - 1 and n > 1; b = 5
            for j in range(b):
                a_, b_ = y0 + (y1 - y0) * j / b + .005, y0 + (y1 - y0) * (j + 1) / b - .005
                if open_ and j in (2, 3): continue
                for z, d in ((z0, 1), (z1, -1)): m.box((x0, a_, min(z, z + d * .02)), (x1, b_, max(z, z + d * .02)), 0, "timber", skip="n" if d < 0 else "s")
                for x, d in ((x0, 1), (x1, -1)): m.box((min(x, x + d * .02), a_, z0), (max(x, x + d * .02), b_, z1), 0, "timber", skip="e" if d > 0 else "w")
            for x in (x0 + .07, x1 - .07):
                for z in (z0 - .022, z1): m.box((x - .055, y0, z), (x + .055, y1, z + .022), 0, "timber", skip="tb")
            for z in (z0 - .022, z1): m.box((x0 + .12, y1 - .11, z), (x1 - .12, y1, z + .022), 0, "timber", skip="")
            for j in range(4): zz = z0 + (z1 - z0) * j / 4; m.box((x0, y1 - .015, zz + .006), (x1, y1 + .008, zz + (z1 - z0) / 4 - .006), 0, "timber", skip="b")
    for u in np.linspace(-L / 2 + .4, L / 2 - .4, max(2, n)): m.tube([(u, .0, -W / 2 - .02), (u + .02, H + .01, -W / 2 + .02), (u - .02, H + .01, W / 2 - .02), (u, .0, W / 2 + .02)], .014, 5, "cable")
    m.pop(); D.fringe(m, lo, hi, .25, 1.2)


@D.look("drum_flat")
def drum_flat(m, lo, hi, q):
    """A drum of cable that went over on its side: its upper rim, the turns under it, the end that ran out over the floor."""
    c = (lo + hi) / 2; r, h = (hi[0] - lo[0]) / 2, hi[1] - lo[1]; y = lo[1]; g = [(.0, 0), (.0, r), (.10, r), (.10, r * .84)]
    for i in range(6): a = .11 + (h - .22) * i / 6; d = (h - .22) / 6; g += [(a + d * .2, r * .87), (a + d * .8, r * .87), (a + d, r * .84)]
    m.lathe((c[0], y, c[2]), "y", g[4:], 26, "cable"); m.lathe((c[0], y, c[2]), "y", g[:4], 26, "steel"); m.lathe((c[0], y, c[2]), "y", [(h - .10, r * .8), (h - .10, r), (h, r), (h, r - .15), (h - .05, r - .15)], 26, "steel"); m.lathe((c[0], y, c[2]), "y", [(h - .05, r - .1), (h - .05, .1)], 22, "seal"); m.lathe((c[0], y, c[2]), "y", [(h - .06, .24), (h + .02, .24), (h + .02, .12), (h - .3, .11)], 14, "steel")
    for k in range(6): t = k * math.tau / 6 + .4; m.tube([(c[0] + .2 * math.cos(t), y + h - .035, c[2] + .2 * math.sin(t)), (c[0] + (r - .1) * math.cos(t), y + h - .035, c[2] + (r - .1) * math.sin(t))], .045, 4, "steel")
    D.fringe(m, lo + (.3, 0, .3), hi - (.3, 0, .3), .3, 1.6)


def sparring(m, holes, z0, z1, X=5.6, skip=()):
    """The battens that kept the cargo off a hold's frames: rows of boards along both sides, some gone, some hanging by one end."""
    r = m.rng
    for sg in (-1, 1):
        for y in (.62, 1.06, 1.50, 1.94, 2.38):
            z = z0
            while z < z1 - .5:
                e = min(z + 2.96, z1)
                if not any(h[0] - .3 < e and z < h[1] + .3 for h in holes[sg]) and r.uniform() > .22:
                    d = r.uniform(.25, .5) if r.uniform() < .10 else 0; a, b = sorted((sg * (X - .15), sg * (X - .125))); k = [(a, y - .085, z + .03), (b, y - .085, z + .03)]
                    P = [(x, yy + (-d if zz > z + 1 else 0), zz) for zz in (z + .03, e - .03) for x in (a, b) for yy in (y - .085, y + .085)]; f = ((0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (1, 5, 7, 3), (0, 2, 6, 4)); mid = np.mean(P, 0)
                    for q in f: m.face([P[i] for i in q], np.mean([P[i] for i in q], 0) - mid, "timber")
                z = e


def fan(m, x, z, y, R, h, spread=2.0, mat="sand"):
    """Sand that every tide carries in through an opening at (x, z) and drops in a fan toward -z."""
    from marigold import patch as sheet
    g = np.random.default_rng(3); ph = g.uniform(0, 6.28, 6); an = np.linspace(-math.pi / 2 - spread / 2 - .5, -math.pi / 2 + spread / 2 + .5, 61); rs = np.r_[np.linspace(0, .7, 8), .8, .88, .94, 1.0]
    def at(a, f):
        k = (a + math.pi / 2) / (spread / 2 + .5); e = R * (1 - .45 * k * k) * (1 + .10 * math.sin(5 * k + ph[0]) + .07 * math.sin(11 * k + ph[1]) + .035 * math.sin(27 * k + ph[2])) * f; u, v = math.cos(a) * e, math.sin(a) * e
        ch = .5 + .5 * math.sin(7 * k + ph[3] + 2 * f); return x + u, y + h * (1 - f) ** .8 * (1 - .55 * k ** 4) * (.72 + .28 * ch) * (1 - .0 * f) + .004 - .012 * (f == 1.0), z + v
    sheet(m, [[at(a, f) for a in an] for f in rs], mat); return lambda a, f: at(a, f)


def paddle(m, u, y0, y1, top, r=.42):
    """A sluice in a gate's face, drawn on it: the frame, its plate, the spindle up to the wheel."""
    m.box((u - r - .1, y0, -.09), (u + r + .1, y0 + 2 * r + .2, .02), .03, "steel", skip="s"); m.lathe((u, y0 + r + .1, -.09), "z", [(-.035, 0), (-.035, r * .55), (.0, r * .9), (.02, r)], 20, "steel")
    for d in (-.5, .5): m.box((u - r * .8, y0 + r + .1 + d * r - .025, -.135), (u + r * .8, y0 + r + .1 + d * r + .025, -.09), 0, "steel", skip="s")
    m.tube([(u, y0 + 2 * r, -.10), (u, top - .25, -.10)], .03, 8, "steel"); [m.box((u - .10, y - .05, -.145), (u + .10, y + .05, 0), .01, "steel", skip="s") for y in np.arange(y0 + 2 * r + .5, top - .4, .8)]; m.box((u - .16, top - .42, -.15), (u + .16, top - .14, 0), .04, "steel", skip="s")
