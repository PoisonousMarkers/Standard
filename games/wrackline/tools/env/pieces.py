"""Cover with a history, for the places that are more than halls: broken, stacked and sunken walls, shelters that differ, chains,
and `stand`, which lets a ready-made model into the silt with a drift on its lee side. The solids are the plain blocks' own, so
whoever hides behind one finds the same height and the same thickness.
"""
import math
import numpy as np
import dress as D
import castings
from kit import unit
from props import boxes, put


def spin(m, x, y, z, yaw=0.0, pitch=0.0, roll=0.0):
    """Like m.push, but it can lean too: roll about the piece's own z, then pitch about its x, then yaw."""
    a, b, c = (math.radians(k) for k in (yaw, pitch, roll))
    ry = np.array([[math.cos(a), 0, math.sin(a)], [0, 1, 0], [-math.sin(a), 0, math.cos(a)]]); rx = np.array([[1, 0, 0], [0, math.cos(b), -math.sin(b)], [0, math.sin(b), math.cos(b)]]); rz = np.array([[math.cos(c), -math.sin(c), 0], [math.sin(c), math.cos(c), 0], [0, 0, 1]])
    R, t = m.stack[-1]; m.stack.append((R @ ry @ rx @ rz, R @ np.array([x, y, z], float) + t))


def lying(m, path, size=.42, r=.045, y=0.0):
    """A heavy chain on a hard floor along (x, z) points. No link can stand on its edge there: they lean on each other, left and right in turn."""
    P = np.asarray(path, float); T = np.linspace(0, 1, 60)[:, None]; k = (len(P) - 1) * T[:, 0]; i = np.minimum(k.astype(int), len(P) - 2); f = (k - i)[:, None]; Q = np.vstack([2 * P[0] - P[1], P, 2 * P[-1] - P[-2]])
    a, b, c, d = Q[i], Q[i + 1], Q[i + 2], Q[i + 3]; P = .5 * (2 * b + (c - a) * f + (2 * a - 5 * b + 4 * c - d) * f * f + (3 * b - a - 3 * c + d) * f ** 3)
    far = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]; n = int(far[-1] / (size * .74)); at = lambda u: np.array([np.interp(u, far, P[:, 0]), np.interp(u, far, P[:, 1])])
    for j in range(n):
        u = (j + .5) * far[-1] / n; q = at(u); t = at(u + .1) - at(u - .1); t = t / np.linalg.norm(t); lean = math.radians(38 + m.rng.uniform(-9, 9)) * (1 if j % 2 else -1)
        L = np.array([t[0], 0, t[1]]); W = np.array([-t[1] * math.cos(lean), math.sin(lean), t[0] * math.cos(lean)]); w = size * .31; o = np.array([q[0], y + r + w * abs(math.sin(lean)), q[1]])
        m.tube([o + L * size / 2 * g + W * w * v for g, v in ((-1, -.45), (-1, .45), (-.62, 1), (.62, 1), (1, .45), (1, -.45), (.62, -1), (-.62, -1))], r, 5, "steel", True, closed=True)


def links(m, path, size=.62, r=.065, near=False):
    """A chain along a line, in the air or on the ground: every other link stands on its edge."""
    P = np.asarray(path, float); d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]; n = int(d[-1] / (size * .72)); at = lambda u: np.array([np.interp(u, d, P[:, k]) for k in range(3)])
    for i in range(n):
        c = at((i + .5) * d[-1] / n); t = unit(at((i + .5) * d[-1] / n + .1) - at((i + .5) * d[-1] / n - .1)); a = unit(np.cross(t, (0, 1, 0) if abs(t[1]) < .95 else (1, 0, 0))); b = np.cross(t, a); w = a if i % 2 else b
        m.tube([c + t * size / 2 * u + w * size * .3 * v for u, v in ((-1, -.45), (-1, .45), (-.62, 1), (.62, 1), (1, .45), (1, -.45), (.62, -1), (-.62, -1))], r, 4, "steel", near, closed=True)


# --- In the layout --------------------------------------------------------------------------------------------------------
def wall(s, look, x, z, along="x", n=4, high=True, y=0.0, seed=0):
    """A length of cover like `Site.high` and `Site.low`. look: broken, sunk, course (cast blocks laid on each other), rib (a cast wall with ribs)."""
    t, h = (.8, 2.5) if high else (.6, 1.2); s.at(look, "concrete", x, z, n if along == "x" else t, t if along == "x" else n, h, y, seed=seed or int(abs(x * 31 + z * 17)) + 1)


def shelter(s, look, x, z, w=6, d=5, along="x", y=0.0, seed=0):
    """`Site.canopy` with walls and a slab of another make. look: torn, vault, ribbed."""
    seed = seed or int(abs(x * 31 + z * 17)) + 1
    for sg in (-1, 1):
        if along == "x": s.at("shelter_" + look, "concrete", x, z + sg * (d / 2 - .4), w, .8, 3, y, side=sg, seed=seed + sg)
        else: s.at("shelter_" + look, "concrete", x + sg * (d / 2 - .4), z, .8, w, 3, y, side=sg, seed=seed + sg)
    a, b = (w, d) if along == "x" else (d, w); s.at("shelter_top", "roof", x, z, a + .8, b + .0, .5, y + 3, make=look, along=along, seed=seed)


def stand(s, name, x, z, yaw=0.0, y=0.0, sink=.05, solid=True, drift=.24):
    """put(), a little sunk, with the silt that gathers against it: `drift` is its height, 0 for none (indoors)."""
    put(s, name, x, z, yaw, y - sink, solid)
    if drift and boxes(name): s.drifts = getattr(s, "drifts", []) + [(name, x, z, yaw, y, drift)]


def drifts(s, m):
    """In a site's extras: what the tide left round everything that `stand` set down."""
    g = np.random.default_rng(7)
    for name, x, z, yaw, y, h in getattr(s, "drifts", []):
        b = boxes(name); w, d = max(abs(c[0]) + k[0] / 2 for c, k, _ in b), max(abs(c[2]) + k[2] / 2 for c, k, _ in b); a = math.radians(yaw); c, n = math.cos(a), math.sin(a)
        for sg in (-1, 1):                                          # high on the lee, thin on the other side
            if sg * c < 0 and g.uniform() < .4: continue
            u = g.uniform(-.3, .3) * w; v = sg * (d + .15); k = 1 if sg * c >= 0 else .45
            m.heap(x + u * c + v * n, z - u * n + v * c, w * g.uniform(.6, 1.0) + .2, g.uniform(.5, .9), h * k * g.uniform(.8, 1.15), y, "silt", -yaw + g.uniform(-9, 9), 12, 3)
        for sg in (-1, 1):
            e = g.uniform(.7, 1.6) * w; u = g.uniform(-w, max(-w + .01, w - e)); f = lambda q: (x + q * c + sg * d * n, z - q * n + sg * d * c); m.weed(f(u), f(min(u + e, w)), (sg * n, sg * c), y, .3, 5)


# --- Looks ----------------------------------------------------------------------------------------------------------------
def frame(m, lo, hi):
    """Turns the mesh so that the piece runs along x round its own foot: half length, half depth, height."""
    turn = hi[2] - lo[2] > hi[0] - lo[0]; m.push((lo[0] + hi[0]) / 2, lo[1], (lo[2] + hi[2]) / 2, 90 if turn else 0); L, d = (hi[0] - lo[0]) / 2, (hi[2] - lo[2]) / 2
    return (d, L, hi[1] - lo[1]) if turn else (L, d, hi[1] - lo[1])


def ragged(m, x0, x1, z0, z1, y0, tops, style="block", base=0.0):
    """A wall whose top runs through `tops` (x from x0 to x1, evenly), rough where it broke."""
    n = len(tops) - 1; xs = np.linspace(x0, x1, n + 1)
    for z, d in ((z0, -1), (z1, 1)):
        for i in range(n): m.face([(xs[i], y0, z), (xs[i + 1], y0, z), (xs[i + 1], tops[i + 1], z), (xs[i], tops[i], z)], (0, 0, d), base=base, style=style)
    zm = (z0 + z1) / 2
    for i in range(n):                                               # the break itself is not flat
        a, b = (xs[i], tops[i]), (xs[i + 1], tops[i + 1]); up = m.rng.uniform(-.07, .05) if 0 < i < n - 1 else 0; c = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2 + up, zm + m.rng.uniform(-.1, .1) * (z1 - z0))
        for p, q, o in (((*a, z0), (*b, z0), (0, .5, -1)), ((*b, z1), (*a, z1), (0, .5, 1)), ((*b, z0), (*b, z1), (0, 1, 0)), ((*a, z1), (*a, z0), (0, 1, 0))): m.face([p, q, c], (o[0], 1, o[2] * .2), base=base, style="clean")
    for x, y, d in ((x0, tops[0], -1), (x1, tops[-1], 1)): m.face([(x, y0, z0), (x, y0, z1), (x, y, z1), (x, y, z0)], (d, 0, 0), base=base, style=style)


def bars(m, x, y, z, n, length, along=.5):
    for i in range(n): p = np.array([x + m.rng.uniform(-along, along), y, z + m.rng.uniform(-.2, .2)]); d = unit((m.rng.uniform(-.5, .5), 1, m.rng.uniform(-.3, .3))); l = length * m.rng.uniform(.5, 1.2); m.tube([p - d * .1, p + d * l * .5, p + d * l + (m.rng.uniform(-.2, .2), -.1 * l, m.rng.uniform(-.1, .1))], .013, 4, "steel", True)


@D.look("broken")
def broken(m, lo, hi, q):
    """A cast wall that something tore: one end full height, the other down to two thirds, bars out of the break."""
    g = np.random.default_rng(q["seed"]); L, d, h = frame(m, lo, hi); n = max(4, round(L * 3)); k = np.linspace(0, 1, n + 1); drop = .34 * h * np.clip((k - g.uniform(.3, .5)) * 2.4, 0, 1) + g.uniform(0, .09, n + 1) * h * (k > .3); tops = h - np.round(drop, 2)
    if g.uniform() < .5: tops = tops[::-1]
    m.box((-L, 0, -d), (L, .3, d), .06, base=0); ragged(m, -L, L, -d + .08, d - .08, .28, tops); i = int(np.argmin(tops)); x = np.clip(-L + 2 * L * i / n, -L + .5, L - .5); bars(m, x, tops[i], 0, 6 if h > 2 else 4, .55 if h > 2 else .4)
    for u in (-L * .5, L * .5): m.box((u - .012, .3, -d + .07), (u + .012, tops.min() - .15, d - .07), .0, "seal", skip="b")
    m.pop(); D.fringe(m, lo, hi)


@D.look("sunk")
def sunk(m, lo, hi, q):
    """A block of the old kind that has settled: it leans along its length and to one side, silt over its low end."""
    g = np.random.default_rng(q["seed"]); L, d, h = frame(m, lo, hi); sg = g.choice((-1, 1)); n = max(1, round(L)); w = 2 * L / n
    for i in range(n):
        x = -L + (i + .5) * w; spin(m, x, -.05 - .10 * g.uniform(), 0, g.uniform(-2, 2), sg * g.uniform(1.5, 3.5) * (1 if h > 2 else 1.6), g.uniform(-3.5, 3.5)); D.block(m, np.array([-w / 2 + .02, -.25, -d + .05]), np.array([w / 2 - .02, h + .08, d - .05]), q, False); m.pop()
    m.heap(sg * L * .5, d + .1, L * .7, .7, .3, 0, "silt", 0, 12, 3); m.pop(); D.fringe(m, lo, hi)


@D.look("course")
def course(m, lo, hi, q):
    """Cast blocks laid on each other in a hurry, no two quite in line: a wall that people made."""
    g = np.random.default_rng(q["seed"]); L, d, h = frame(m, lo, hi); rows = 4 if h > 2 else 2; y = -.03; H = h / rows
    for r in range(rows):
        cut = [-L, *([-L + 2 * L * (i + (.5 if r % 2 else 0) + g.uniform(-.08, .08)) / max(1, round(L * 1.05)) for i in range(0 if r % 2 else 1, max(1, round(L * 1.05)))]), L]
        for a, b in zip(cut, cut[1:]):
            if b - a < .25: continue
            c = (a + b) / 2; m.push(c, y, g.uniform(-.045, .045), g.uniform(-2.2, 2.2)); m.box((-(b - a) / 2 + .015, 0, -d + .05), ((b - a) / 2 - .015, H - .012, d - .05), .055, base=-y, skip="")
            castings.ties(m, b-a-.03, H-.012, d-.05)
            if r == rows - 1: m.tube([(-.13, H - .03, 0), (-.08, H + .08, 0), (.08, H + .08, 0), (.13, H - .03, 0)], .02, 4, "steel", True)
            m.pop()
        y += H
    m.pop(); D.fringe(m, lo, hi)


@D.look("rib")
def rib(m, lo, hi, q):
    """A retaining wall unit: a thin web between thick posts on a wide foot, its back in ribs."""
    L, d, h = frame(m, lo, hi); n = max(1, round(L)); m.box((-L, 0, -d), (L, .28, d), .06); m.box((-L + .05, .25, -.12), (L - .05, h - .16, .12), .02, base=0); m.box((-L, h - .26, -d + .1), (L, h, d - .1), .07, base=0, skip="")
    for i in range(n + 1): x = -L + .14 + (2 * L - .28) * i / n; m.prism([(-d + .02, .25), (d - .02, .25), (d - .14, h - .2), (-d + .14, h - .2)], "x", x - .13, x + .13, base=0, style="block")
    for x in (-L+.14, L-.14):
        for side in (-1, 1):
            m.push(x, 0, side*(d-.02), 0 if side > 0 else 180)
            castings.plate(m, 0, .45, .19, .49, -.11, .03)
            castings.tie(m, 0, .53, .03)
            m.pop()
    m.pop(); D.fringe(m, lo, hi)


def serve(m, L, d, h, q):
    from works import services                                 # (works draws on this file too)
    services(m, L, d, h, q["side"], np.random.default_rng(q["seed"] + 5))


@D.look("shelter_torn")
def shelter_torn(m, lo, hi, q):
    """The wall of a shelter that took a hit: its upper corner is gone, but the slab still lies on the rest."""
    g = np.random.default_rng(q["seed"]); L, d, h = frame(m, lo, hi); n = max(5, round(L * 2.4)); k = np.linspace(0, 1, n + 1); tops = h - .9 * np.clip((k - .72) * 3.4, 0, 1) * g.uniform(.6, 1) - (k > .72) * g.uniform(0, .12, n + 1); tops[tops > h - .02] = h
    if q["side"] > 0: tops = tops[::-1]
    ragged(m, -L, L, -d, d, 0, tops); i = int(np.argmin(tops)); x = np.clip(-L + 2 * L * i / n, -L + .4, L - .4); bars(m, x, tops[i], 0, 7, .5); m.box((-.012, .2, -d - .004), (.012, h - .1, d + .004), 0, "seal", skip="b"); serve(m, L, d, h, q); m.pop(); D.fringe(m, lo, hi, .5, 2.6)


@D.look("shelter_ribbed")
def shelter_ribbed(m, lo, hi, q):
    """Cast in one piece with its posts showing."""
    L, d, h = frame(m, lo, hi); m.box((-L, 0, -d + .12), (L, h, d - .12), .03, base=0, skip="bt"); n = max(2, round(L * .8))
    for i in range(n + 1): x = -L + .2 + (2 * L - .4) * i / n; m.box((x - .2, 0, -d), (x + .2, h, d), .08, base=0, skip="bt")
    m.box((-L, .0, -d), (L, .35, d), .07); serve(m, L, d, h, q); m.pop(); D.fringe(m, lo, hi, .5, 2.6)


@D.look("shelter_vault")
def shelter_vault(m, lo, hi, q):
    """A piece of box culvert, set down in the open: the inner corners under its roof are cut."""
    L, d, h = frame(m, lo, hi); turn = hi[2] - lo[2] > hi[0] - lo[0]; sg = q["side"]; n = max(1, round(2 * L / 2.4))
    for a, b in D.segments(-L, L, 2 * L / n):
        o = [(-d, 0), (d, 0), (d, h), (-d, h)]; m.prism([(p[0], p[1]) for p in o], "x", a + .02, b - .02, base=0, style="block"); i = -sg if not turn else -sg     # the haunch looks inward
        m.prism([(i * (d - .02), h - .8), (i * (d + .7), h - .02), (i * (d - .02), h - .02)], "x", a + .02, b - .02, base=-4, style="clean")
    for a, _ in D.segments(-L, L, 2 * L / n)[1:]: m.box((a - .05, 0, -d - .05), (a + .05, h, d + .05), .02, "steel", skip="b")
    serve(m, L, d, h, q); m.pop(); D.fringe(m, lo, hi, .5, 2.6)


@D.look("shelter_top")
def shelter_top(m, lo, hi, q):
    g = np.random.default_rng(q["seed"]); make = q["make"]; w, d = hi[0] - lo[0], hi[2] - lo[2]
    if make == "torn":                                               # a corner broken off, bars hanging in the gap, the slab cracked across
        o = [(lo[0], lo[2]), (hi[0], lo[2]), (hi[0], hi[2]), (lo[0], hi[2])]; j = int(g.integers(4)); P = np.array(o); c, u, v = P[j], P[j - 1] - P[j], P[(j + 1) % 4] - P[j]; k = g.uniform(1.0, 1.5); a, b = c + u / np.linalg.norm(u) * k * 1.3, c + v / np.linalg.norm(v) * k; e = (a + b) / 2 + (a + b - 2 * c) * .08
        o[j:j + 1] = [tuple(a), tuple(e), tuple(b)]; mid = P.mean(0)
        for p, r in zip(o, o[1:] + o[:1]): n = np.array([(p[0] + r[0]) / 2 - mid[0], 0, (p[1] + r[1]) / 2 - mid[1]]); m.face([(p[0], lo[1], p[1]), (r[0], lo[1], r[1]), (r[0], hi[1], r[1]), (p[0], hi[1], p[1])], n, base=-4, style="clean")
        for y, s_ in ((hi[1], 1), (lo[1], -1)):
            for p, r in zip(o, o[1:] + o[:1]): m.face([(mid[0], y, mid[1]), (p[0], y, p[1]), (r[0], y, r[1])], (0, s_, 0), "floor" if s_ > 0 else "cast")
        for p in (a, e, b): d_ = unit((c[0] - p[0], -.25, c[1] - p[1])); m.tube([(p[0], lo[1] + .2, p[1]), np.array((p[0], lo[1] + .2, p[1])) + d_ * .5, np.array((p[0], lo[1] + .2, p[1])) + d_ * .75 - (0, .22, 0)], .014, 4, "steel", True)
        t = g.uniform(-.2, .2) * w; m.box((mid[0] + t - .015, lo[1] - .004, lo[2] - .004), (mid[0] + t + .015, hi[1] + .004, hi[2] + .004), 0, "seal", skip="")
    elif make == "ribbed":                                           # turned-up edges, a hatch
        D.canopy_slab(m, lo, np.array([hi[0], hi[1] - .12, hi[2]]), q)
        for a, b in (((lo[0], lo[2]), (hi[0], lo[2] + .35)), ((lo[0], hi[2] - .35), (hi[0], hi[2])), ((lo[0], lo[2] + .35), (lo[0] + .35, hi[2] - .35)), ((hi[0] - .35, lo[2] + .35), (hi[0], hi[2] - .35))): m.box((a[0], hi[1] - .14, a[1]), (b[0], hi[1] + .16, b[1]), .07, style="clean", skip="b")
    else: 
        along = q["along"]; a, b = (lo[0], hi[0]) if along == "x" else (lo[2], hi[2]); n = max(1, round((b - a) / 2.6))
        for u, v in D.segments(a, b, (b - a) / n):
            p, r = lo.copy(), hi.copy(); i = 0 if along == "x" else 2; p[i], r[i] = u + .02, v - .02; r[1] -= g.uniform(0, .05); m.box(p, r, .1, style="clean", skip="")
            c = (p + r) / 2; m.tube([(c[0] - .2, r[1] - .03, c[2]), (c[0] - .12, r[1] + .13, c[2]), (c[0] + .12, r[1] + .13, c[2]), (c[0] + .2, r[1] - .03, c[2])], .03, 4, "steel", True)
    m.heap((lo[0] + hi[0]) / 2 + g.uniform(-.6, .6), (lo[2] + hi[2]) / 2, w * .32, d * .3, .13, hi[1] - (.12 if make == "ribbed" else 0), "silt", g.uniform(0, 90), 12, 3)
    from works import roof_gear; roof_gear(m, lo, hi, np.random.default_rng(q["seed"] + 9))
    if make != "torn":                                               # weed that hangs over one edge
        z = hi[2] + .01
        for _ in range(7): x = g.uniform(lo[0] + .3, hi[0] - .6); e, l = g.uniform(.25, .5), g.uniform(.2, .55); m.raw([(x, hi[1] - .1, z), (x + e, hi[1] - .1, z), (x + e * .8, hi[1] - .1 - l * .8, z + .03), (x + e * .4, hi[1] - .1 - l, z + .02)], [(0, 0, 1)] * 4, [(0, 0), (e, 0), (e * .8, l * .8), (e * .4, l)], [0, 2, 1, 0, 3, 2, 0, 1, 2, 0, 2, 3], "weed", True)
