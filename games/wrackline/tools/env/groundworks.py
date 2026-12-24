"""What the works left on the open flats: mooring blocks, caissons that were floated out and sunk, sheet pile, culverts, the road's edges.
Few pieces with a use, low enough to leave the horizon alone. The looks draw round their own foot, with the ground at y = 0."""
import math
import numpy as np
import dress as D
import hulks as K
from kit import unit
from pieces import spin


def hang(m, x0, x1, z0, z1, h, thick=4.0, near=True, seed=0):
    """Weed on the four sides of a block: from about two thirds of its height down, ragged along its upper rim."""
    r = m.rng; spots = []
    for (ax, az), (bx, bz), n in (((x0, z0), (x1, z0), (0, 0, -1)), ((x1, z0), (x1, z1), (1, 0, 0)), ((x1, z1), (x0, z1), (0, 0, 1)), ((x0, z1), (x0, z0), (-1, 0, 0))):
        L = math.hypot(bx - ax, bz - az); ph = r.uniform(0, 6.28); k = int(L * thick * .18)
        for i in range(k): f = r.uniform(0, 1); rim = h * (.56 + .16 * math.sin(f * L * 1.9 + ph) + .08 * math.sin(f * L * 4.7 + ph)); y = rim * r.uniform(.45, 1.0); spots.append(((ax + (bx - ax) * f, y, az + (bz - az) * f), n, .35 + .4 * (1 - y / h)))
    K.skirt(m, spots, (.45, 1.05), near=near)


def eye(m, x, y, z, r=.19, yaw=0):
    """A mooring eye: a bar bent over, on a plate with four bolts."""
    m.push(x, y, z, yaw); m.box((-.30, -.02, -.17), (.30, .035, .17), .0, "steel", near=True, skip="bns"); m.tube([(-r, .02, 0), (-r * .9, r * 1.2, 0), (0, r * 1.75, 0), (r * .9, r * 1.2, 0), (r, .02, 0)], .058, 3, "steel", True); m.pop()


def bars(m, x, y, z, n, wide):
    """Bent bars that stand out of a broken wall."""
    for i in range(n): p = np.array([x + wide * ((i + m.rng.uniform(.2, .8)) / n - .5), y, z]); l = m.rng.uniform(.4, .95); d = unit(np.array([0, 1, 0]) + m.rng.uniform(-.3, .3, 3)); m.tube([p, p + d * l * .6, p + d * l * .9 + (m.rng.uniform(-.2, .2), -.1, m.rng.uniform(-.2, .2))], .016, 3, "steel", True)


def chain(m, path, size=.42, r=.045):
    """Links on the ground, seen from near: six corners each, every other one on its edge."""
    P = np.asarray(path, float); d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]; n = int(d[-1] / (size * .74)); at = lambda u: np.array([np.interp(u, d, P[:, k]) for k in range(3)])
    for i in range(n):
        u = (i + .5) * d[-1] / n; c = at(u); t = unit(at(u + .1) - at(u - .1)); a = unit(np.cross(t, (0, 1, 0) if abs(t[1]) < .95 else (1, 0, 0))); w = a if i % 2 else np.cross(t, a)
        m.tube([c + t * size / 2 * j + w * size * .32 * v for j, v in ((-1, 0), (-.6, 1), (.6, 1), (1, 0), (.6, -1), (-.6, -1))], r, 3, "steel", True, closed=True)


@D.look("clump")
def clump(m, lo, hi, q):
    """A mooring block as it was lowered: battered sides, a cut rim, an eye on top. A high one is two of them, set down askew."""
    g = np.random.default_rng(q["seed"]); H = hi[1]; n = 2 if H > 1.8 else 1; h = H / n; a, b = hi[0], hi[2]; y = 0.0
    for i in range(n):
        spin(m, 0 if not i else g.uniform(-.16, .16), y, 0 if not i else g.uniform(-.12, .12), g.uniform(-5, 5) if i else 0, g.uniform(-1.6, 1.6) * (1 - .5 * i), g.uniform(-1.8, 1.8)); k = .14; bot = -.45 if not i else 0.02; a2, b2 = a - (.0 if not i else .12), b - (.0 if not i else .10)
        rings = [(1.0, bot), (.955, h - k), (.955 - k / a, h)]; P = [[(sx * a2 * f - math.copysign(.10, sx) * cx, yy, sz * b2 * f - math.copysign(.10, sz) * cz) for sx, sz, cx, cz in ((-1, -1, 1, 0), (1, -1, 1, 0), (1, -1, 0, 1), (1, 1, 0, 1), (1, 1, 1, 0), (-1, 1, 1, 0), (-1, 1, 0, 1), (-1, -1, 0, 1))] for f, yy in rings]
        for A, B in zip(P, P[1:]):
            for j in range(8):
                e = (j + 1) % 8; c = np.add(A[j], A[e]) / 2; m.face([A[j], A[e], B[e], B[j]], (c[0] / a, .35, c[2] / b), base=-y, style="block")
        m.face(P[-1], (0, 1, 0), "cast"); m.face(P[0], (0, -1, 0), style="clean") if i else None
        if i == n - 1 and (H > 1.8 or q["seed"] % 2): eye(m, g.uniform(-.1, .1), h, 0, .19, g.uniform(0, 180))
        m.pop(); y += h
    hang(m, -a, a, -b, b, min(H, 1.35), 4.2)
    if q.get("chain"):
        t = g.uniform(0, 6.28); c, s_ = math.cos(t), math.sin(t); e = min(a / max(abs(c), .01), b / max(abs(s_), .01)); f = q["chain"]
        chain(m, [(0, H + .3, 0), (c * e * .7, H + .09, s_ * e * .7), (c * (e + .12), H - .12, s_ * (e + .12)), (c * (e + .22), .45, s_ * (e + .22)), (c * (e + .5), .09, s_ * (e + .5)), (c * (e + 1.6) - s_ * .5, .06, s_ * (e + 1.6) + c * .5), (c * (e + f), .02, s_ * (e + f))], .42, .045)


@D.look("caisson")
def caisson(m, lo, hi, q):
    """A caisson, floated out and sunk where the works wanted it: a long low box in bays, a rim that stands out, a sealed hatch. One bay is broken."""
    g = np.random.default_rng(q["seed"]); L, W, H = hi[0], hi[2], hi[1]; n = max(2, round(2 * L / 2.5)); us = np.linspace(-L, L, n + 1); bad = q["seed"] % (3 * n); spin(m, 0, 0, 0, 0, g.uniform(-.8, .8), g.uniform(-.8, .8)); top = H - .02
    o = [(-W + .10, -.4), (-W + .10, .18), (-W + .16, H - .34), (W - .16, H - .34), (W - .10, .18), (W - .10, -.4)]
    for a, b in ((0, bad), (bad + 1, n)) if bad < n else ((0, n),):                                # the whole length before and behind the broken bay
        if b <= a: continue
        m.prism(o, "x", us[a] + .012, us[b] - .012, base=0, style="block"); m.prism([(-W, H - .36), (-W, top - .07), (-W + .07, top), (W - .07, top), (W, top - .07), (W, H - .36)], "x", us[a] + .012, us[b] - .012, base=0, style="block")
        for i in range(a, b):
            u = us[i] + .5
            for sg in (-1, 1): m.box((u - .15, .2, sg * (W - .09) - .05), (u + .15, H - .36, sg * (W - .09) + .05), 0, base=0, style="block", skip="bts" if sg < 0 else "btn")
            if i > a: x = us[i]; m.face([(x - .014, top + .005, -W), (x + .014, top + .005, -W), (x + .014, top + .005, W), (x - .014, top + .005, W)], (0, 1, 0), "seal", near=True); [m.face([(x - .014, H - .38, sg * (W + .005)), (x + .014, H - .38, sg * (W + .005)), (x + .014, top, sg * (W + .005)), (x - .014, top, sg * (W + .005))], (0, 0, sg), "seal", near=True) for sg in (-1, 1)]
            u = (us[i] + us[i + 1]) / 2
            if i % 2 == g.integers(2): m.box((u - .42, top - .01, -.42), (u + .42, top + .06, .42), .0, "steel")
            elif i == 0: eye(m, u, top, g.choice((-1, 1)) * W * .5, .14, 90)
    if bad < n:                                                      # broken in: a stump of its walls, bars over it
        e = .012; u0, u1 = us[bad], us[bad + 1]; t = H - .34 - g.uniform(.05, .3, 6)
        for sg in (-1, 1): D_ = [(u0 + e, -.4, sg * (W - .12)), (u1 - e, -.4, sg * (W - .12)), (u1 - e, t[1], sg * (W - .14)), ((u0 + u1) / 2, t[2] - .2, sg * (W - .14)), (u0 + e, t[0], sg * (W - .14))]; m.face(D_, (0, 0, sg), base=0, style="block"); m.face([(p[0], p[1], p[2] - sg * .3) for p in D_], (0, 0, -sg), base=0, style="block"); [m.face([a, b, (b[0], b[1], b[2] - sg * .3), (a[0], a[1], a[2] - sg * .3)], (0, 1, 0), style="clean") for a, b in ((D_[2], D_[3]), (D_[3], D_[4]))]; bars(m, (u0 + u1) / 2, t[2] - .25, sg * (W - .3), 5, (u1 - u0) * .9)
        m.face([(u0, .5, -W + .3), (u1, .42, -W + .3), (u1, .46, W - .3), (u0, .55, W - .3)], (0, 1, 0), "silt"); m.face([(u0 + e, .3, -W + .2), (u0 + e, .3, W - .2), (u0 + e, H - .35, W - .2), (u0 + e, H - .35, -W + .2)], (1, 0, 0), base=0, style="block"); m.face([(u1 - e, .3, -W + .2), (u1 - e, .3, W - .2), (u1 - e, H - .35, W - .2), (u1 - e, H - .35, -W + .2)], (-1, 0, 0), base=0, style="block")
    m.pop(); hang(m, -L, L, -W, W, H, 3.2)


@D.look("sheetpile")
def sheetpile(m, lo, hi, q):
    """A length of old groyne: two rows of folded steel pile with stone between, a walings' bar outside, the top rusted ragged."""
    g = np.random.default_rng(q["seed"]); L, W, H = hi[0], hi[2], hi[1]; p = 1.05; n = max(2, round(2 * L / p)); us = np.linspace(-L, L, n + 1); low = H < 1; tops = H - np.abs(g.normal(0, .10 if H > 1 else .03, n)); tops[int(g.integers(n))] = H
    if H > 2: tops -= .5 * np.clip((np.arange(n) / n - g.uniform(.5, .9)) * 3, 0, 1) * g.uniform(.2, 1, n)
    lean = g.uniform(-2.2, 2.2); spin(m, 0, 0, 0, 0, lean, 0); a, inn = K.Pile(), K.Pile()
    for sg in (-1, 1):
        pts = []
        for i in range(n): d = W - (.0 if i % 2 else .13); w = us[i + 1] - us[i]; pts.append((us[i] + w * .16, us[i + 1] - w * .16, d, tops[i]))
        for i, (u0, u1, d, t) in enumerate(pts):
            if H > 1 and i % 2 == 0: v1 = pts[i + 2][0] if i + 2 < n else us[-1]; fl = max(.2, H - .6); inn.add([(u0, fl, sg * (W - .17)), (v1, fl, sg * (W - .17)), (v1, t - .02, sg * (W - .17)), (u0, t, sg * (W - .17))], (0, 0, -sg), [(u0 / 4, fl / 4), (v1 / 4, fl / 4), (v1 / 4, t / 4), (u0 / 4, t / 4)])      # the inside, above the stones
            quad = lambda ua, da, ta, ub, db, tb, n_: (a.add([(ua, -.4, sg * da), (ub, -.4, sg * db), (ub, tb, sg * db), (ua, ta, sg * da)], n_, [(ua / 4, -.1), (ub / 4, -.1), (ub / 4, tb / 4), (ua / 4, ta / 4)]), None)
            quad(u0, d, t, u1, d, t - g.uniform(0, .05), (0, 0, sg)); a.add([(u0, t, sg * d), (u1, t, sg * d), (u1, t - .03, sg * (d - .05)), (u0, t - .03, sg * (d - .05))], (0, 1, 0), [(0, 0), (.1, 0), (.1, .02), (0, .02)])
            if i + 1 < n: v0, _, e, t2 = pts[i + 1]; quad(u1, d, t, v0, e, t2, unit((sg * 0 + (1 if e < d else -1) * .8, 0, sg)))
    a.put(m, "steel"); inn.put(m, "steel", True); fill = max(.2, H - (.55 if H > 1 else .12))
    m.face([(-L, fill, -W + .1), (L, fill - .06, -W + .1), (L, fill - .1, W - .1), (-L, fill, W - .1)], (0, 1, 0), "silt")
    for u, d in ((-L, -1), (L, 1)): m.face([(u - d * .06, -.4, -W + .08), (u - d * .06, -.4, W - .08), (u - d * .06, fill, W - .08), (u - d * .06, fill, -W + .08)], (d, 0, 0), "concrete", base=0, style="block")
    if H > 1:
        for sg in (-1, 1): m.box((-L + .05, H * .56, sg * W - .06), (L - .05, H * .56 + .2, sg * W + .06), 0, "steel", base=0, skip="n" if sg > 0 else "s")
        for u in np.arange(-L + .7, L, 2.6): [m.box((u - .05, H * .56 + .05, sg * W - .1), (u + .05, H * .56 + .15, sg * W + .1), 0, "steel", skip="bn" if sg > 0 else "bs", near=True) for sg in (-1, 1)]
    m.pop(); hang(m, -L, L, -W, W, min(H, 1.5), 2.6 if H > 1 else 1.2)


@D.look("headwall")
def headwall(m, lo, hi, q):
    """The end of a culvert: a low cast wall beside the road with the pipe's mouth in it, looking to its -Z."""
    L, W, H = hi[0], hi[2], hi[1]; m.box((-L, -.6, -W), (L, H - .18, W), .05, base=0); m.box((-L - .08, H - .2, -W - .08), (L + .08, H, W + .08), .06, base=0, skip="")
    for sg in (-1, 1): m.prism([(-W - 1.7, -.5), (-W + .02, -.5), (-W + .02, H - .22), (-W - 1.7, .28)], "x", sg * L - .16, sg * L + .16, base=0, style="block")
    y = .28; m.lathe((0, y, -W), "z", [(-.18, .36), (-.18, .5), (.02, .56), (.03, .6)], 16, "cast"); m.lathe((0, y, -W), "z", [(-.17, .37), (.02, .37)], 16, "seal"); m.lathe((0, y, -W + .0), "z", [(-.015, 0), (-.015, .40)], 16, "seal")
    hang(m, -L, L, -W, W, H, 3)


# --- The road ------------------------------------------------------------------------------------------------------------------
def ribbon(m, line, prof, G, mat, lift=.0, gaps=None, keep=lambda i: True, near=False):
    """A strip along a line of points (local x, z): prof gives (across, up) from one side to the other, on the ground that lies there."""
    n = len(line); T = np.gradient(line, axis=0); T /= np.linalg.norm(T, axis=1, keepdims=True); S = np.stack([-T[:, 1], T[:, 0]], 1); k = len(prof(0)); P = np.zeros((n, k, 3))
    for i in range(n):
        for j, (d, h) in enumerate(prof(i)): x, z = line[i] + S[i] * d; P[i, j] = x, G(x, z) + h + lift, z
    N = K.norm(np.cross(np.gradient(P, axis=0), np.gradient(P, axis=1))); N *= np.where(N[..., 1:2] < 0, -1, 1); a = K.Pile()
    for i in range(n - 1):
        if keep(i):
            for j in range(k - 1): c = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]; a.add([P[e] for e in c], np.stack([N[e] for e in c]), [(P[e][0] / 8, P[e][2] / 8) for e in c])
    K.split(m, a, mat, 48) if not near else a.put(m, mat, True)


def track(m, line, G, seed, half=.86):
    """What two wheels leave in wet sand: a pressed strip with a soft lip on both sides. It swells, fades and comes back."""
    n = len(line); w = lambda i, k: math.sin(i * .23 + k + seed) * .5 + math.sin(i * .71 + 2 * k + seed) * .35; end = lambda i: min(1, i / 4, (n - 1 - i) / 4)
    for sg in (-1, 1):
        f = lambda i: max(0.0, min(1.0, w(i, sg * .4) + .75)) * end(i); at = lambda i: sg * half + .07 * w(i, 3); d = lambda i: -.05 + .058 * min(1, f(i) * 2.2); b = lambda i, k: .030 * f(i) * (.75 + .4 * w(i * 1.7, k))
        ribbon(m, line, lambda i: [(at(i) - .33 - .12 * w(i, 7), -.03), (at(i) - .06 - .10 * f(i), d(i) + b(i, 1))], G, "silt", keep=lambda i: f(i) + f(i + 1) > .15, near=True)
        ribbon(m, line, lambda i: [(at(i) - .07 - .10 * f(i), d(i)), (at(i) + .07 + .10 * f(i), d(i))], G, "silt", keep=lambda i: f(i) + f(i + 1) > .15, near=True)
        ribbon(m, line, lambda i: [(at(i) + .06 + .10 * f(i), d(i) + b(i, 5)), (at(i) + .33 + .12 * w(i, 9), -.03)], G, "silt", keep=lambda i: f(i) + f(i + 1) > .15, near=True)


def road(m, line, G, seed, free, half=2.35):
    """The edges of a causeway that carts still use: mud thrown up along both sides, two ruts pressed into it that come and go, and what is
    left of its kerb: stones of all lengths that dive under the sand, lean, and are missing for long stretches."""
    g = np.random.default_rng(seed); n = len(line); w = lambda i, k: math.sin(i * .31 + k) * .5 + math.sin(i * .83 + 2 * k) * .3; ok = [free(*p) for p in line]; rag = lambda i, k: .6 * w(i, k) + .5 * math.sin(i * 2.1 + 3 * k) + .3 * math.sin(i * 3.7 + k)
    d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))]; T = np.gradient(line, axis=0); T /= np.linalg.norm(T, axis=1, keepdims=True); at = lambda u: (np.array([np.interp(u, d, line[:, c]) for c in (0, 1)]), np.array([np.interp(u, d, T[:, c]) for c in (0, 1)]))
    fade = lambda i, k: max(0.0, min(1.0, 1.5 * w(i, k) + .5)) * min(1, i / 3, (n - 1 - i) / 3)      # 0 where there is none; it swells and sinks and never just ends
    for sg in (-1, 1):
        f = g.uniform(0, 9); prof = lambda i: [(sg * d, h) for d, h in ((half - .25 + .3 * rag(i, f), -.04), (half + .8 + .4 * rag(i, f + 3), .10 + .06 * rag(i, f + 1)), (half + 2.3 + 1.0 * rag(i, f + 4), -.05))]
        ribbon(m, line, prof, G, "silt", 0, keep=lambda i: ok[i] and w(i, f + 5) > -.52)
        for c, out in ((.80, -1), (1.16, 1)):                         # what the wheel pressed out on both sides of its track, soft and wide
            k = g.uniform(0, 9); wide = lambda i: .34 + .22 * abs(rag(i, k + 2)); prof = lambda i: [(sg * (c + out * q + .05 * w(i, k)), h) for q, h in ((-.03, -.03), (.11 + .05 * rag(i, k), .046 * fade(i, k) - .03 * (fade(i, k) == 0)), (wide(i), -.03))]
            ribbon(m, line, prof, G, "silt", .0, keep=lambda i: ok[i] and fade(i, k) + fade(i + 1, k) > .12, near=True)
        u = .5; kerb = lambda u: math.sin(u * .061 + 3 * seed + sg) + .55 * math.sin(u * .17 + sg * 2) + .3 * math.sin(u * .47 + seed)
        while u < d[-1] - 2:
            L = float(g.choice((.34, .55, .62, .9, .9, 1.2))) * g.uniform(.86, 1.0); c = u + L / 2; u += L + g.uniform(.015, .05) + (g.uniform(.2, 1.4) if g.uniform() < .12 else 0); q = kerb(c)
            if q < .50 or g.uniform() < .14: continue
            p, t = at(c); t = t / np.linalg.norm(t); s_ = np.array([-t[1], t[0]]); off = g.uniform() < .16; x, z = p + s_ * sg * (half + .08 + g.normal(0, .018) + (g.uniform(.15, .75) if off else 0))
            if not free(x, z): continue
            top = min(.15, -.015 + .19 * (q - .50) ** .7) + g.uniform(-.02, .02); sink = .03 if off else 0
            if top < .02: continue
            spin(m, x, G(x, z) + top - sink, z, math.degrees(math.atan2(-t[1], t[0])) + (g.uniform(-50, 50) if off else g.normal(0, 1.6)), g.normal(0, 4) * (1 + 3 * off), g.normal(0, 1.4) * (1 + 2 * off)); a, h, ch = L / 2, -top - .10, g.uniform(.02, .05); e = lambda x_: [(x_, h, -.12), (x_, -ch, -.12), (x_, 0, -.12 + ch), (x_, 0, .115), (x_, h, .125)]; A, B = e(-a), e(a)
            for j, nn in enumerate(((0, 0, -1), (0, 1, -1), (0, 1, 0), (0, 0, 1))): m.face([A[j], A[j + 1], B[j + 1], B[j]], nn, base=-top - .2, style="block" if j != 1 else "clean", near=True)
            for P, nn in ((A, (-1, 0, 0)), (B, (1, 0, 0))): m.face(P, nn, "cast", near=True)
            m.pop()
