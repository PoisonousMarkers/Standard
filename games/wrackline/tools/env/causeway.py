"""Causeway: the way home. A sea wall with two gate towers and a tide gate hung between them, a toll house whose roof spans
the road, a refuge on legs for whom the sea caught, and the sleds that never got back. Ground +5 m.

The shapes at the top (loft, slabs, stairs, pipes) are also used by pumphouse.py and ponds.py."""
import math
import numpy as np
from place import Site
from kit import unit
import dress as D
import fittings as F
import hulks as K
import kit
from props import put

W, E, N, S = 90, -90, 0, 180                                # the way a piece looks


# --- Shapes shared by the three places ----------------------------------------------------------------------------------
def octagon(lo, hi, k, out=0.0):
    """The outline (x, z) of a box with its corners cut by k, grown by `out`."""
    a, b, c, d = lo[0] - out, hi[0] + out, lo[2] - out, hi[2] + out; k = k + out * .5858
    return [(a + k, c), (b - k, c), (b, c + k), (b, d - k), (b - k, d), (a + k, d), (a, d - k), (a, c + k)]


def loft(m, rings, base=0.0, style="wall", mat="concrete", top="floor", foot=False, near=False):
    """Faces between outlines at rising heights: rings are (outline, y)."""
    for (p, ya), (q, yb) in zip(rings, rings[1:]):
        c = np.mean(np.asarray(p), 0)
        for i in range(len(p)):
            j = (i + 1) % len(p); o = (p[i][0] + p[j][0]) / 2 - c[0], (p[i][1] + p[j][1]) / 2 - c[1]
            e = np.array([p[j][0] - p[i][0], p[j][1] - p[i][1]]); n = np.array([e[1], -e[0]]); n = n if n @ o > 0 else -n; n = unit((*n, 0))[:2]
            run = (np.subtract(q[i], p[i]) @ n)               # outward going up: an overhang looks down
            m.face([(p[i][0], ya, p[i][1]), (p[j][0], ya, p[j][1]), (q[j][0], yb, q[j][1]), (q[i][0], yb, q[i][1])], (n[0] * max(yb - ya, .001), -run, n[1] * max(yb - ya, .001)), mat, base, style if yb - ya > .3 else "clean", near)
    if top: m.face([(x, rings[-1][1], z) for x, z in rings[-1][0]], (0, 1, 0), top, near=near)
    if foot: m.face([(x, rings[0][1], z) for x, z in rings[0][0]], (0, -1, 0), mat, base, "clean", near)


def cast_tower(m, lo, hi, k=.6, rise=4.0, base=None, head=None, foot=False, style="wall", seams=True):
    """An eight-sided shaft with a groove every `rise`. head: (how far it stands out, how high it is, bevel)."""
    base = lo[1] if base is None else base
    o = lambda out: octagon(lo, hi, k, out); y, end = lo[1], hi[1] - (head[1] if head else 0); rings = [(o(0), y)]
    while y < end - .01:
        t = min(y + rise, end); t = end if end - t < 1 else t
        rings += [(o(0), t - .03), (o(-.035), t), (o(0), t + .03)] if t < end - .01 else [(o(0), t)]; y = t
    if head:
        a, h, b = head; rings += [(o(a), end + a), (o(a), hi[1] - b), (o(a - b), hi[1])]
    loft(m, rings, base, style, foot=foot)
    if seams:
        for ax, sd in ((0, -1), (0, 1), (2, -1), (2, 1)):
            u = 2 - ax; L = hi[u] - lo[u]; n = max(1, round(L / 2.6)); f = (hi[ax] if sd > 0 else lo[ax]) + sd * .006
            for i in range(1, n):
                c = lo[u] + L * i / n; P = (lambda a, yy: (f, yy, a)) if ax == 0 else (lambda a, yy: (a, yy, f)); nn = [0, 0, 0]; nn[ax] = sd
                m.face([P(c - .012, lo[1] + .02), P(c + .012, lo[1] + .02), P(c + .012, end - .04), P(c - .012, end - .04)], nn, "seal")


def stairs(s, x0, x1, z0, z1, ya, yb, axis, step=.4):
    """Cast steps of 0.4 m, solid to the floor at the lower end: from ya at the low end of `axis` to yb at its high end."""
    n = round(abs(yb - ya) / step) - 1; base = min(ya, yb); a0, a1 = (x0, x1) if axis == "x" else (z0, z1)
    for i in range(n):
        h = base + (i + 1) * step; j = i if yb > ya else n - 1 - i; a, b = a0 + (a1 - a0) * j / n, a0 + (a1 - a0) * (j + 1) / n
        s.box("stair", "concrete", *((a, b, z0, z1) if axis == "x" else (x0, x1, a, b)), base, h)


@D.look("stair")
def stair(m, lo, hi, q):
    m.box(lo, hi, .04, base=lo[1]); ax = 0 if hi[0] - lo[0] < hi[2] - lo[2] else 2
    p, r = np.array(lo, float), np.array(hi, float); p[1] = hi[1] - .004; r[1] = hi[1] + .008; p[2 - ax] += .1; r[2 - ax] -= .1; c = (lo[ax] + hi[ax]) / 2; p[ax], r[ax] = c - .04, c + .04; m.box(p, r, .004, "steel", near=True)


def bend(pts, R, n=5):
    """Points with every corner rounded to an arc that starts R before it."""
    P = [np.asarray(p, float) for p in pts]; out = [P[0]]
    for a, b, c in zip(P, P[1:], P[2:]):
        u, v = unit(a - b), unit(c - b)
        for i in range(n + 1): t = i / n; out.append(b + u * R * (1 - t) ** 2 + v * R * t ** 2)
    return out + [P[-1]]


def flange(m, at, axis, r, w=.16, out=1.14, bolts=True, mat="steel"):
    """A bolted ring round a pipe."""
    m.lathe(at, axis, [(-w / 2, r * .98), (-w / 2, r * out), (-.012, r * out), (-.012, r * out - .03), (.012, r * out - .03), (.012, r * out), (w / 2, r * out), (w / 2, r * .98)], 20, mat)
    if not bolts: return
    e = np.eye(3); i = "xyz".index(axis); A, U, V = e[i], e[(i + 1) % 3], e[(i + 2) % 3]; n = max(8, int(r * 14))
    for k in range(n):
        t = k * math.tau / n; p = np.asarray(at, float) + (U * math.cos(t) + V * math.sin(t)) * r * (out + 1.0) / 2; m.tube([p - A * (w / 2 + .05), p + A * (w / 2 + .05)], .028, 5, "steel", True)


def hollow(m, at, axis, a0, a1, r, t=.1, sides=20, mat="steel"):
    """A length of open pipe: you see its inside."""
    m.lathe(at, axis, [(a0, r - t), (a0, r), (a1, r), (a1, r - t), (a0, r - t)], sides, mat)


def rail(s, x0, x1, z0, z1, y=0, h=1.0): s.box("walk_rail", "thin", x0, x1, z0, z1, y, y + h)


def road(s, pts, across=2, w=3.7, l=4.3, seed=3, keep=.9, clear=()):
    """Cast slabs laid along a line, each a little out of true, some gone. Settled into the ground: their edges show, but don't stand up."""
    r = np.random.default_rng(seed)
    for a, b in zip(pts, pts[1:]):
        a, b = np.asarray(a, float), np.asarray(b, float); L = np.linalg.norm(b - a); t = (b - a) / L; n = max(1, int(L / (l + .12))); yaw = math.degrees(math.atan2(t[0], t[1]))
        for i in range(n):
            for j in range(across):
                p = a + t * (i + .5) * L / n + np.array([t[1], -t[0]]) * ((j - (across - 1) / 2) * (w + .1) + r.uniform(-.05, .05)); jit = r.uniform(-1.8, 1.8); up = r.uniform(.03, .055); go = r.uniform() < keep
                if go and not any(c[0] < p[0] < c[1] and c[2] < p[1] < c[3] for c in clear): s.turn("road_slab", "ground", p[0], p[1], w, l, .16, yaw + jit, up - .16)


@D.look("road_slab")
def road_slab(m, lo, hi, q):
    m.box(lo, hi, .05, "floor", style="clean")
    for x in (lo[0] + .5, hi[0] - .5):
        for z in (lo[2] + .6, hi[2] - .6): m.box((x - .09, hi[1] - .002, z - .05), (x + .09, hi[1] + .004, z + .05), .002, "seal", near=True)
    # the sand on its rims (seams.lay heaps the land over them) runs out over it in tongues
    a, b = hi[0] - lo[0], hi[2] - lo[2]; mid = (lo + hi) / 2
    for nx, nz in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        long, deep = (b, a / 2) if nx else (a, b / 2); n = 10; g = m.rng.uniform(0, 6.28, 2); way = m.rng.uniform(0, 1); P, U = [], []; y = hi[1] + (.012 if nx else .020)
        for i in range(n + 1):
            w = (i / n - .5) * long; wide = 1.15 + .28 * math.sin(3.1 * w + g[0]) + .16 * math.sin(7 * w + g[1])
            for d, u in ((0, .22), (wide * .4, .45), (wide, 1.0)): P.append((mid[0] + nx * (deep - d) + nz * w, y, mid[2] + nz * (deep - d) + nx * w)); U.append((u, way + w / 4))
        I = [v for i in range(n) for k in (0, 1) for e in (3 * i + k,) for v in (e, e + 1, e + 4, e, e + 4, e + 3)]; T = np.array(I).reshape(-1, 3); X = np.array(P)
        bad = np.cross(X[T[:, 1]] - X[T[:, 0]], X[T[:, 2]] - X[T[:, 0]])[:, 1] < 0; T[bad] = T[bad][:, ::-1]; m.raw(P, [(0, 1, 0)] * len(P), U, T.reshape(-1).tolist(), "rim", near=True)


@D.look("breaker")
def breaker(m, lo, hi, q):
    """A block of concrete against the waves, never quite level: a cube with cut corners, one with a waist cast for the next to grip, or one that lost a corner."""
    from groundworks import bars, spin
    x, _, z = q["at"]; g = np.random.default_rng(int(abs(x * 131 + z * 17) * 10)); kind = int(abs(x) * 7 + abs(z) * 3) % 3; a, H, b = hi[0], hi[1], hi[2]
    spin(m, 0, 0, 0, 0, g.uniform(-4, 4), g.uniform(-4, 4)); low = lo - (0, .3, 0)
    if kind == 1:                                            # the waist: a foot and a head, a thick stem between them
        m.box(low, (a, H * .36, b), .16); m.box((-a * .74, H * .30, -b * .74), (a * .74, H * .72, b * .74), .10); m.box((-a, H * .66, -b), (a, H, b), .16)
    elif kind == 2:                                          # broken: the top runs down to one side, the bars that held the corner stick out
        c = g.uniform(.05, .35) * a; d = H * g.uniform(.42, .6); m.prism([(-b, low[1]), (-b, H - .2), (-b + .2, H), (c, H), (c + .16, H - .14), (b - .12, d + .1), (b, d - .06), (b, low[1])], "x", -a, a)
        bars(m, 0, (H + d) / 2 - .04, (c + b) / 2, 4, a * 1.4)
        for _ in range(3): m.rubble(g.uniform(-a, a), b + g.uniform(.2, .7), .4, 3, 0, (.08, .28))
    else: m.box(low, hi, .38)
    if kind != 2: m.tube([(-.16, H - .02, 0), (-.12, H + .1, 0), (.12, H + .1, 0), (.16, H - .02, 0)], .025, 6, "steel", True)
    m.pop(); D.fringe(m, lo + (.3, 0, .3), hi - (.3, 0, .3), .35, 2)


def cowl(m, x, z, y, r=.9, h=1.6):
    """A sealed vent on a roof."""
    lo, hi = np.array([x - r, y, z - r]), np.array([x + r, y + h, z + r]); cast_tower(m, lo, hi, r * .58, style="clean", head=(.22, .62, .2), seams=False)
    for a in (-.4, 0, .4): m.box((x + a * r - .05, y + .3, z - r - .012), (x + a * r + .05, y + h - .8, z + r + .012), .004, "seal", near=True)


def litter(s, m, x0, x1, z0, z1, n, stones=.35):
    """Torn weed and stones that the tide left on open ground, where nothing stands."""
    solid = [(q["lo"], q["hi"]) for q in s.solids if q["lo"][1] < .3 and q["hi"][1] > -.2 and "ramp" not in q]
    for _ in range(n):
        x, z = m.rng.uniform(x0, x1), m.rng.uniform(z0, z1)
        if any(c[0] - .5 < x < c[1] + .5 and c[2] - .5 < z < c[3] + .5 for c in s.cuts) or any(a[0] - .4 < x < b[0] + .4 and a[2] - .4 < z < b[2] + .4 for a, b in solid): continue
        if m.rng.uniform() < stones: m.rubble(x, z, .7, 5, 0, (.06, .22)); continue
        m.heap(x, z, m.rng.uniform(.2, .6), m.rng.uniform(.15, .4), .05, 0, "weed", m.rng.uniform(0, 180), 9, 2, True)


# --- Cover that does not repeat itself: used at Causeway, Marigold and Keelyard -------------------------------------------
def lean(m, x, y, z, yaw=0.0, pitch=0.0, roll=0.0):
    """Like m.push, but also tipped: `pitch` about its x, `roll` about its z. End with m.pop()."""
    a, b, c = (math.radians(v) for v in (yaw, pitch, roll)); R, t = m.stack[-1]
    r = np.array([[math.cos(a), 0, math.sin(a)], [0, 1, 0], [-math.sin(a), 0, math.cos(a)]]) @ np.array([[1, 0, 0], [0, math.cos(b), -math.sin(b)], [0, math.sin(b), math.cos(b)]]) @ np.array([[math.cos(c), -math.sin(c), 0], [math.sin(c), math.cos(c), 0], [0, 0, 1]])
    m.stack.append((R @ r, R @ np.array([x, y, z], float) + t))


def lengthwise(m, lo, hi):
    """Draw from the middle of its foot, its length along x: (length, height, width). End with m.pop()."""
    c = (lo + hi) / 2; w, h, d = hi - lo; m.push(c[0], lo[1], c[2], 0 if w >= d else 90); return max(w, d), h, min(w, d)


def ragged(m, xs, tops, w, foot=-.15, mat="concrete", bars=0, rough=.09):
    """A wall along x with a torn upper edge: at each x of `xs` it is as high as `tops`. `bars`: steel left in the break."""
    n = len(xs); t = np.array([[h + m.rng.uniform(-rough, rough) for _ in (0, 1)] for h in tops]); k = w / 2
    for i in range(n - 1):
        a, b = xs[i], xs[i + 1]; e = .012 if i % 2 else 0
        for s_, j in ((-1, 0), (1, 1)): m.face([(a, foot, s_ * (k - e)), (b, foot, s_ * (k - e)), (b, t[i + 1, j], s_ * (k - e)), (a, t[i, j], s_ * (k - e))], (0, 0, s_), mat, 0, "block")
        m.face([(a, t[i, 0], -k), (b, t[i + 1, 0], -k), (b, t[i + 1, 1], k)], (0, 1, 0), mat, 0, "clean"); m.face([(a, t[i, 0], -k), (b, t[i + 1, 1], k), (a, t[i, 1], k)], (0, 1, 0), mat, 0, "clean")
    for i, d in ((0, -1), (n - 1, 1)): m.face([(xs[i], foot, -k), (xs[i], foot, k), (xs[i], t[i, 1], k), (xs[i], t[i, 0], -k)], (d, 0, 0), mat, 0, "block")
    for i in range(1, n - 1):
        if bars and abs(tops[i + 1] - tops[i - 1]) > .25: m.rebar(xs[i], tops[i] - .06, 0, bars, ("x", .3), ((1 if tops[i + 1] < tops[i - 1] else -1) * .8, .6, 0), .6, .014)


def lumps(m, x0, x1, z0, z1, top, n, size=(.3, .8)):
    """Broken concrete in a pile, highest in the middle."""
    for i in range(n):
        x, z = m.rng.uniform(x0, x1), m.rng.uniform(z0, z1); e = max(abs(2 * x - x0 - x1) / (x1 - x0), .8 * abs(2 * z - z0 - z1) / (z1 - z0)); w, d = m.rng.uniform(*size, 2); h = m.rng.uniform(.18, .42); y = max(-.1, (top - h) * (1 - e ** 2.2) * m.rng.uniform(.55, 1))
        lean(m, x, y, z, m.rng.uniform(0, 180), m.rng.uniform(-22, 22), m.rng.uniform(-22, 22)); m.box((-w / 2, 0, -d / 2), (w / 2, h, d / 2), m.rng.uniform(.03, .1) if i % 2 else 0, base=-.2, skip="" if y > .3 else "b"); m.pop()
        if i % 6 == 5: m.rebar(x, y + h * .6, z, 2, ("x", .3), (m.rng.uniform(-1, 1), .5, m.rng.uniform(-1, 1)), .5, .013)


DRIFT = ["silt"]                                            # what lies in drifts at this place; a layout() sets it


def foot(m, lo, hi, deep=.16):
    """What the tides leave at a piece: silt heaped on the weather side (+Z and -X), a little in the lee, weed."""
    c = (lo + hi) / 2; w, _, d = hi - lo; y = lo[1]
    m.heap(c[0] - .2, hi[2] + .02, w * .56 + .35, .62, deep * m.rng.uniform(.8, 1.5), y, DRIFT[0], m.rng.uniform(-6, 6), 12, 2); m.heap(lo[0], c[2] + .15, .6, d * .5 + .4, deep * m.rng.uniform(.7, 1.3), y, DRIFT[0], m.rng.uniform(-6, 6), 10, 2)
    D.fringe(m, lo, hi, .4, 1.4)


@D.look("low_sunk")
def low_sunk(m, lo, hi, q):
    """The old cast barrier, each piece settled its own way."""
    L, H, W = lengthwise(m, lo, hi)
    for a, b in D.segments(-L / 2, L / 2):
        lean(m, (a + b) / 2, m.rng.uniform(-.06, .02), m.rng.uniform(-.06, .06), m.rng.uniform(-3, 3), m.rng.uniform(-5, 5), m.rng.uniform(-3.5, 3.5)); h = (b - a) / 2 - .02; D.block(m, np.array([-h, -.16, -W / 2]), np.array([h, H + .02, W / 2]), q, False); m.pop()
    m.pop(); foot(m, lo, hi)


@D.look("low_torn", "high_torn")
def low_torn(m, lo, hi, q):
    """A piece of wall with its end bitten off."""
    L, H, W = lengthwise(m, lo, hi); n = max(5, int(L / .42)); xs = np.linspace(-L / 2, L / 2, n + 1); xs[1:-1] += m.rng.uniform(-.1, .1, n - 1); flip = m.rng.uniform() < .5; low = H * (.78 if H > 2 else .7)
    tops = [H + .06 - (H - low) * max(0, (f - .45) / .55) ** 1.5 for f in np.linspace(0, 1, n + 1)]; tops = tops[::-1] if flip else tops
    ragged(m, list(xs), tops, W - .06, bars=2); d = 1 if flip else -1
    if H > 2:                                                # the ribs that held it, and what is left of the coping
        for f in (.05, .42): x = d * L / 2 * (1 - 2 * f); m.box((x - .2, -.1, -W / 2 - .06), (x + .2, H * .93, W / 2 + .06), .07, base=0)
        x0, x1 = sorted((d * L / 2, d * L * .08)); m.box((x0, H - .18, -W / 2 - .05), (x1, H + .1, W / 2 + .05), .06, base=0, style="clean", skip="")
    m.pop(); foot(m, lo, hi, .2); e = (lo + hi) / 2; m.rubble(*((e[0] - d * L / 2, e[2]) if hi[0] - lo[0] > hi[2] - lo[2] else (e[0], e[2] + d * L / 2)), 1.3, 9, lo[1])


@D.look("low_stack", "high_stack")
def stack(m, lo, hi, q):
    """Cast planks laid on one another with battens between: somebody's store."""
    L, H, W = lengthwise(m, lo, hi); n = max(3, round(H / .33)); h = H / n
    for i in range(n):
        j = m.rng.uniform(-1, 1, 3) * (.05, .035, 1.3) * (1 if i else .4); top = i == n - 1; a = L / 2 - (.0 if not top else m.rng.uniform(.05, .3)); lean(m, j[0], i * h, j[1], j[2])
        k = 2 if W > .75 else 1
        for e in range(k): z0, z1 = -W / 2 + e * W / k + .01, -W / 2 + (e + 1) * W / k - .01; m.box((-a, .06 if i else -.1, z0), (a, h, z1), .035, base=-i * h, skip="b" if not i else "")
        if i: [m.box((x - .06, 0, -W / 2 + .04), (x + .06, .065, W / 2 - .04), .0, "steel", skip="tb") for x in (-L * .32, L * .32)]
        for sg in (-1, 1): m.tube([(sg * L * .36, h - .01, -.09), (sg * L * .36, h + .05, 0), (sg * L * .36, h - .01, .09)], .014, 4, "steel", True) if top else None
        m.pop()
    for x in (-L * .32, L * .32): m.tube([(x + .1, .02, -W / 2 - .03), (x + .1, H + .02, -W / 2 - .02), (x + .1, H + .02, W / 2 + .02), (x + .1, .02, W / 2 + .03)], .012, 4, "steel", True)
    m.pop(); foot(m, lo, hi)


@D.look("low_basket", "high_basket")
def basket(m, lo, hi, q):
    """Wire baskets full of stones, as the salvors fill them, two high at most."""
    L, H, W = lengthwise(m, lo, hi); rows = 1 if H < 2 else 2; h = H / rows; m.box((-L / 2 + .15, 0, -W / 2 + .15), (L / 2 - .15, H - .15, W / 2 - .15), 0, "seal")
    def stones(p, u, v, n):
        a, b = max(1, round(np.linalg.norm(u) / .42)), max(1, round(np.linalg.norm(v) / .36)); tu, tv = unit(u), unit(v); n = np.asarray(n, float)
        for i in range(a):
            for j in range(b):
                c = np.asarray(p) + np.asarray(u) * (i + .5 + .25 * (j % 2 - .5) + m.rng.uniform(-.1, .1)) / a + np.asarray(v) * (j + .5 + m.rng.uniform(-.1, .1)) / b; r = m.rng.uniform(.23, .29, 2); k = [c + tu * r[0] * math.cos(t) * (.9 + .25 * m.rng.uniform()) + tv * r[1] * math.sin(t) - n * .1 for t in np.arange(0, math.tau - .1, math.tau / 5)]; t = c + n * m.rng.uniform(.03, .08) + tu * m.rng.uniform(-.05, .05) + tv * m.rng.uniform(-.05, .05)
                N = [unit(n * .7 + unit(e - c)) for e in k] + [n]; idx = [v for i_ in range(5) for v in ((i_, (i_ + 1) % 5, 5) if np.cross(k[(i_ + 1) % 5] - k[i_], t - k[i_]) @ n > 0 else ((i_ + 1) % 5, i_, 5))]; o_ = m.rng.uniform(0, 1, 2)
                m.raw([*k, t], N, [(o_[0] + (e - c) @ tu / 2, o_[1] + (e - c) @ tv / 2) for e in [*k, t]], idx, "cast")
    for r in range(rows):
        y = r * h; s_ = .05 * r
        for z in (-1, 1): stones((-L / 2 + .05 + s_, y + .03, z * (W / 2 - .06)), (L - .1 - 2 * s_, 0, 0), (0, h - .06, 0), (0, 0, z))
        for x in (-1, 1): stones((x * (L / 2 - .06 - s_), y + .03, -W / 2 + .05), (0, 0, W - .1), (0, h - .06, 0), (x, 0, 0))
        if r == rows - 1: stones((-L / 2 + .05, H - .06, -W / 2 + .05), (L - .1, 0, 0), (0, 0, W - .1), (0, 1, 0))
        for yy in (y + .02, y + h * .5, y + h - .01): m.tube([(-L / 2, yy, -W / 2), (L / 2, yy, -W / 2), (L / 2, yy, W / 2), (-L / 2, yy, W / 2)], .014, 4, "steel", closed=True)
        for x in np.linspace(-L / 2, L / 2, max(2, round(L / .5)) + 1): m.tube([(x, y, -W / 2 - .005), (x, y + h, -W / 2 - .005), (x, y + h, W / 2 + .005), (x, y, W / 2 + .005)], .011, 4, "steel")
    m.pop(); foot(m, lo, hi)


@D.look("low_heap")
def low_heap(m, lo, hi, q):
    """What is left when a wall comes down."""
    L, H, W = lengthwise(m, lo, hi); m.heap(0, 0, L * .62, W * .8, H * .62, 0, "silt", 0, 18, 4); lumps(m, -L / 2 + .1, L / 2 - .1, -W / 2 + .12, W / 2 - .12, H, int(6 * L), (.4, .95)); m.pop(); m.rubble(*((lo + hi) / 2)[[0, 2]], L * .75, 16, lo[1])


@D.look("high_posts")
def high_posts(m, lo, hi, q):
    """Cast planks let down between steel posts; one has slipped."""
    L, H, W = lengthwise(m, lo, hi); seg = D.segments(-L / 2, L / 2, 2.0); w = min(W, .5) / 2; bad = m.rng.integers(len(seg))
    for i, (a, b) in enumerate(seg):
        for r in range(5):
            y0, y1 = H * r / 5, H * (r + 1) / 5; off = m.rng.uniform(-.03, .03); lean(m, (a + b) / 2, (y0 + y1) / 2, off, 0, m.rng.uniform(-1.5, 1.5), m.rng.uniform(4, 7) * (1 if m.rng.uniform() < .5 else -1) if i == bad and r == 4 else m.rng.uniform(-.5, .5)); g = (b - a) / 2 - .07; m.box((-g, -(y1 - y0) / 2 + .008 - (.12 if not r else 0), -w + .08), (g, (y1 - y0) / 2 - .008, w - .08), .045, base=-(y0 + y1) / 2, skip=""); m.pop()
    for u in [a for a, _ in seg] + [seg[-1][1]]:
        lean(m, max(-L / 2 + .1, min(L / 2 - .1, u)), -.1, 0, 0, m.rng.uniform(-1, 1), m.rng.uniform(-1.2, 1.2)); t = H + m.rng.uniform(.12, .32)
        for z in (-1, 1): m.box((-.11, 0, min(z * w, z * (w - .05)) + (.0)), (.11, t, max(z * w, z * (w - .05))), .008, "steel", base=0)
        m.box((-.02, 0, -w + .04), (.02, t - .01, w - .04), .0, "steel", base=0); m.pop()
    if W > .7:                                               # raking props behind
        for a, b in seg: u = (a + b) / 2; m.tube([(u, H * .62, w - .1), (u, .02, W / 2 + .1)], .05, 6, "steel")
    m.pop(); foot(m, lo, hi)


@D.look("high_stem")
def high_stem(m, lo, hi, q):
    """A piece of quay wall, set down on its foot: a thin stem with ribs behind it."""
    L, H, W = lengthwise(m, lo, hi); f = -W / 2
    for i, (a, b) in enumerate(D.segments(-L / 2, L / 2, 2.0)):
        lean(m, (a + b) / 2, m.rng.uniform(-.05, .02), m.rng.uniform(-.03, .03), m.rng.uniform(-1.2, 1.2), m.rng.uniform(-1.6, 1.6), m.rng.uniform(-1.2, 1.2)); g = (b - a) / 2 - .015
        m.prism([(f, -.15), (f + .34, -.15), (f + .24, H - .06), (f + .2, H), (f + .06, H), (f, H - .06)], "x", -g, g, base=0, style="block"); m.box((-g, -.15, f + .1), (g, .24, W / 2), .05, base=0)
        for x in (-g + .3, g - .3): m.prism([(f + .28, .1), (W / 2 - .06, .1), (W / 2 - .06, .5), (f + .3, H - .35)], "x", x - .11, x + .11, base=0, style="clean")
        for x in (-g * .5, g * .5): m.tube([(x - .08, H - .02, f + .13), (x - .06, H + .08, f + .13), (x + .06, H + .08, f + .13), (x + .08, H - .02, f + .13)], .016, 4, "steel", True)
        m.pop()
    m.pop(); foot(m, lo, hi)


def pipes(s, x, z, along="x", n=4, y=0):
    """Three cast pipes, two below and one on top: 2.5 m high, solid."""
    for w, a, b in ((2.68, 0, 1.3), (1.5, 1.3, 2.5)): s.at("pipe_pile", "concrete", x, z, n if along == "x" else w, w if along == "x" else n, b - a, y + a, draw=False)
    s.at("pipe_pile", "concrete", x, z, n if along == "x" else 2.68, 2.68 if along == "x" else n, 2.5, y); s.solids.pop(); s.piles = getattr(s, "piles", []) + [(x, y, z, 0 if along == "x" else 90, n)]


def pipe_piles(m, s):
    """Draws what pipes() laid down. Call it from extras()."""
    for x, y, z, yaw, L in getattr(s, "piles", []):
        r = .67; m.push(x, y, z, yaw)
        for c, h, d, tip in ((-.67, .64, 0, 0), (.67, .66, .22, 0), (.02, 1.8, -.3, 1.2)):
            lean(m, d, h, c, m.rng.uniform(-.6, .6) + tip); a = L / 2 - .12; m.lathe((0, 0, 0), "x", [(-a, .5), (-a, r), (-a + .35, r), (-a + .4, r - .05), (a - .1, r - .05), (a, r - .1), (a, .5)], 18, "cast"); m.lathe((0, 0, 0), "x", [(a, .5), (a - .9, .5), (a - .9, 0)], 14, "seal"); m.lathe((0, 0, 0), "x", [(-a + .9, 0), (-a + .9, .5), (-a, .5)], 14, "seal"); m.pop()
        for q in (-L * .3, L * .3):
            for sg in (-1, 1): m.prism([(sg * 1.34, -.05), (sg * .98, -.05), (sg * 1.26, .34)], "x", q - .12, q + .12, base=0, style="block")
        m.tube([(-L * .2, .02, -1.36), (-L * .2, .8, -1.36), (-L * .2, 2.2, -.62), (-L * .2, 2.5, 0), (-L * .2, 2.2, .62), (-L * .2, .8, 1.36), (-L * .2, .02, 1.36)], .02, 5, "steel"); m.heap(-.3, 1.4, L * .55, .7, .3, 0, "silt", 3, sides=12, rings=2); m.heap(-L / 2, 0, .7, 1.4, .24, 0, "silt", sides=12, rings=2); m.weed((-L / 2, -1.33), (L / 2, -1.33), (0, -1), 0, .4, 2.5); m.pop()


# Shelters: cover from above, open at both ends. style: culvert, boat, sheets, fallen
def shelter(s, style, x, z, w=6, d=5, along="x"):
    A = (lambda n, k, u, v, L, W, h, y=0, **q: s.at(n, k, x + (u if along == "x" else v), z + (v if along == "x" else u), L if along == "x" else W, W if along == "x" else L, h, y, **q)); s.shelters = getattr(s, "shelters", []) + [(style, x, z, w, d, along)]
    if style == "culvert":
        for sg in (-1, 1): A("shelter", "concrete", 0, sg * (d / 2 - .3), w, .6, 2.9, draw=False)
        A("shelter", "roof", 0, 0, w, d, .6, 2.9, draw=False)
    elif style == "boat":
        for sg in (-1, 1): A("shelter", "hull", 0, sg * (d / 2 - .2), w, .4, 2.6, draw=False)
        A("shelter", "roof", 0, 0, w, d - .8, .4, 2.75, draw=False)
    elif style == "sheets":
        A("shelter", "thin", 0, d / 2 - .1, w - .2, .2, 2.5, draw=False)
        for u in (-w / 2 + .2, w / 2 - .2): A("shelter", "thin", u, -d / 2 + .15, .2, .2, 2.9, draw=False)
        A("shelter", "roof", 0, 0, w, d + .4, .3, 2.7, draw=False)
    else:                                                    # fallen: one wall and half the slab stand, the rest came down
        A("shelter", "concrete", 0, d / 2 - .4, w, .8, 3, draw=False); A("shelter", "concrete", -w / 2 + 1.2, -d / 2 + .4, 2.4, .8, 3, draw=False); A("shelter", "roof", -w / 4 + .1, 0, w / 2 + .6, d, .5, 3, draw=False)
        A("shelter", "concrete", w / 2 - .5, -d / 2 + .9, 1.8, 1.8, 1.2, draw=False)


def shelters(m, s):
    """Draws what shelter() put down. Call it from extras()."""
    r = m.rng.uniform
    for style, x, z, w, d, along in getattr(s, "shelters", []):
        m.push(x, 0, z, 0 if along == "x" else 90); a, b = w / 2, d / 2
        if style == "culvert":                               # three lengths of a square drain, out of line
            for i, (u0, u1) in enumerate(D.segments(-a, a, 2.0)):
                lean(m, (u0 + u1) / 2, r(-.07, .03), r(-.05, .05), r(-1.2, 1.2), r(-.8, .8), r(-1.5, 1.5)); g = (u1 - u0) / 2 - .015; k = .45; o = [(-b, -.2), (-b, 3.5 - k), (-b + k, 3.5), (b - k, 3.5), (b, 3.5 - k), (b, -.2)]; q = [(-b + .55, -.2), (-b + .55, 2.5), (-b + 1.0, 2.92), (b - 1.0, 2.92), (b - .55, 2.5), (b - .55, -.2)]
                for j in range(5):
                    for ring, sg in ((o, 1), (q, -1)): p, e = ring[j], ring[j + 1]; c = ((p[0] + e[0]) / 2, (p[1] + e[1]) / 2 - 1.4); m.face([(-g, p[1], p[0]), (g, p[1], p[0]), (g, e[1], e[0]), (-g, e[1], e[0])], (0, sg * (e[0] - p[0]), sg * (p[1] - e[1])) if j not in (0, 4) else (0, 0, sg * (1 if p[0] > 0 else -1)), base=0, style="block" if j in (0, 4) else "clean")
                    for f in (-1, 1): m.face([(f * g, o[j][1], o[j][0]), (f * g, o[j + 1][1], o[j + 1][0]), (f * g, q[j + 1][1], q[j + 1][0]), (f * g, q[j][1], q[j][0])], (f, 0, 0), base=0, style="block" if j in (0, 4) else "clean")
                for sg in (-1, 1): m.lathe((0, 2.1, sg * (b - .02)), "z", [(-.03, 0), (-.03, .1), (.04, .1), (.04, 0)], 8, "seal", True)
                m.pop()
            m.heap(-a, .3, 1.4, b * .8, .3, 0, "silt", 0, sides=12, rings=2); m.heap(.4, .2, a * .8, b * .55, .1, 0, "silt", 5, sides=12, rings=2)
            for sg in (-1, 1): m.weed((-a, sg * b), (a, sg * b), (0, sg), 0, .5, 3); m.heap(sg * .6, sg * (b + .1), a * .9, .9, .32 if sg > 0 else .2, 0, "silt", r(-4, 4), sides=12, rings=2)
            m.heap(.3, 0, a * .7, b * .6, .1, 3.5, "silt", sides=12, rings=2)
        elif style == "boat":                                # a hull turned over, plated on ribs, its keel up
            prof = [(-b, -.2), (-b + .02, 1.1), (-b + .16, 1.95), (-b + .6, 2.62), (-b + 1.4, 3.02), (0, 3.2), (b - 1.4, 3.02), (b - .6, 2.62), (b - .16, 1.95), (b - .02, 1.1), (b, -.2)]; n = 8; us = np.linspace(-a, a, n + 1); shape = lambda u: 1 - .16 * max(0, (u + a) / w - .35) ** 2
            P = lambda u, p, k=0.0: (u, (p[1] - k * (.2 + p[1] / 3.2)) * (1 - .06 * ((u + a) / w) ** 2), p[0] * shape(u) * (1 - k / b))
            for i in range(n):
                for j in range(len(prof) - 1):
                    if (i, j) in ((5, 7), (2, 2), (6, 3)): continue          # plates that rusted away
                    o_ = ((prof[j][1] - prof[j + 1][1]) * -1, prof[j + 1][0] - prof[j][0]); nn = (0, max(o_[1], .001), (prof[j][0] + prof[j + 1][0]) / 2 * .8); e = .012 * ((i + j) % 2)
                    for k, sg in ((e, 1), (.06 + e, -1)): m.face([P(us[i], prof[j], k), P(us[i + 1], prof[j], k), P(us[i + 1], prof[j + 1], k), P(us[i], prof[j + 1], k)], np.multiply(nn, sg), "hull", 0)
            for u in us: m.tube([P(u, p, .12) for p in prof], .055, 4, "steel")
            for u in us[[0, -1]]: m.tube([P(u, p, .03) for p in prof], .045, 4, "steel")
            m.box((-a - .1, 3.12, -.09), (a * .96, 3.36, .09), .03, "steel", skip=""); m.box((a * .5, 3.2, -.05), (a * .92, 3.75, .05), .02, "steel", skip="")
            for sg in (-1, 1): m.heap(-.4, sg * b, a * .95, .8, .42 if sg > 0 else .24, 0, "silt", r(-3, 3), sides=12, rings=2); m.weed((-a, sg * b), (a, sg * b * .9), (0, sg), 0, .5, 2.5)
            m.heap(-a, .5, 1.2, b * .7, .25, 0, "silt", sides=12, rings=2); m.tube([(a * .3, .05, -b * .5), (a * .7, .06, -b * .62), (a + .8, .04, -b * .4), (a + 1.9, .02, -b * .7)], .035, 5, "cable")
        elif style == "sheets":                              # plates over scaffold pipe, closed to the weather
            H0, H1 = 2.72, 2.95; f = lambda v: H0 + (H1 - H0) * (b - v) / d
            for u in (-a + .2, 0, a - .2):
                m.tube([(u, -.1, -b + .15), (u + r(-.04, .04), H1 + .06, -b + .15)], .05, 5, "steel"); m.tube([(u, -.1, b - .1), (u, H0 + .05, b - .1)], .05, 5, "steel"); m.tube([(u, f(-b - .15) - .06, -b - .15), (u, f(b + .1) - .06, b + .1)], .04, 4, "steel")
            for v in (-b + .15, b - .1): m.tube([(-a, f(v) - .14, v), (a, f(v) - .14, v)], .04, 4, "steel")
            m.tube([(-a + .2, .1, -b + .15), (0, H1 - .2, -b + .15)], .03, 5, "steel"); m.box((-.45, H0 - .06, -.06), (.45, H0 + .03, .06), .02, "lamp", skip="t")
            for i, (u0, u1) in enumerate(D.segments(-a, a, 1.1)):
                e = .035 * (i % 2); o0, o1 = r(0, .3), r(0, .25); q = [(u0 - .03, f(-b - o0) + e, -b - o0), (u1 + .03, f(-b - o0) + e, -b - o0), (u1 + .03, f(b + o1) + e, b + o1), (u0 - .03, f(b + o1) + e, b + o1)]
                m.face(q, (0, 1, 0), "steel"); m.face(np.array(q) - (0, .03, 0), (0, -1, 0), "hull", 0); m.face([q[0], q[1], np.subtract(q[1], (0, .03, 0)), np.subtract(q[0], (0, .03, 0))], (0, 0, -1), "steel")
                lean(m, (u0 + u1) / 2, 0, b - .12 + e, 0, 0, r(-1.5, 1.5)); g = (u1 - u0) / 2 + .02; t = 2.5 + r(-.25, .08); m.box((-g, r(.0, .12), -.03), (g, t, .0), 0, "hull", base=0, skip=""); m.pop()
            for u, v in ((-a * .5, -.6), (a * .4, .7), (a * .8, -.2)): lean(m, u, f(v) + .04, v, r(0, 90)); m.box((-.22, 0, -.14), (.22, .2, .14), .05, style="clean"); m.pop()     # stones hold the roof down
            m.heap(0, b + .25, a, .8, .34, 0, "silt", sides=12, rings=2); m.weed((-a, b), (a, b), (0, 1), 0, .4, 2.5); m.heap(-a, 0, 1, b * .7, .16, 0, "silt", sides=12, rings=2)
        else:
            m.box((-a, -.1, b - .8), (a, 3, b), .05, base=0, skip="bt"); m.box((-a, -.1, -b), (-a + 2.4, 3, -b + .8), .05, base=0, skip="bt")
            n = 8; vs = np.linspace(-b, b, n + 1); e = a * .12 + r(-.35, .35, n + 1)
            for i in range(n):
                v0, v1, e0, e1 = vs[i], vs[i + 1], e[i], e[i + 1]
                for y, sg in ((3.5, 1), (3.0, -1)): o = 0 if sg > 0 else -.18; m.face([(-a - .4, y, v0), (e0 + o, y, v0), (e1 + o, y, v1), (-a - .4, y, v1)], (0, sg, 0), style="clean")
                m.face([(e0, 3.5, v0), (e1, 3.5, v1), (e1 - .18, 3.0, v1), (e0 - .18, 3.0, v0)], (1, 0, 0), style="clean")
                if i % 2: m.rebar((e0 + e1) / 2 - .1, 3.25, (v0 + v1) / 2, 2, ("z", .4), (1, -.2, 0), .8, .014)
            for v, sg in ((-b, -1), (b, 1)): m.face([(-a - .4, 3, v), (a * .1, 3, v), (a * .1, 3.5, v), (-a - .4, 3.5, v)], (0, 0, sg), style="clean")
            m.face([(-a - .4, 3, -b), (-a - .4, 3, b), (-a - .4, 3.5, b), (-a - .4, 3.5, -b)], (-1, 0, 0), style="clean")
            lean(m, a * .62, 1.18, -.3, 4, 0, -19); ragged_slab(m, a * .5, b * .78, .42); m.pop()        # the half that fell: one end on the ground, one on a lump
            lumps(m, a - 1.4, a + .4, -b, -b + 1.8, 1.2, 12); m.rubble(a * .6, -.4, 2.6, 11); m.heap(-a * .3, b + .1, a * .9, .9, .3, 0, "silt", sides=12, rings=2); m.weed((-a, b), (a, b), (0, 1), 0, .5, 3); m.heap(-a * .5, 0, a * .5, b * .5, .1, 0, "silt", sides=12, rings=2)
        m.pop()


def ragged_slab(m, a, b, t):
    """A broken plate, lying: about 2a by 2b, t thick."""
    n = 11; p = [(a * math.cos(k * math.tau / n) * (m.rng.uniform(.95, 1.25)), b * math.sin(k * math.tau / n) * m.rng.uniform(.95, 1.2)) for k in range(n)]
    for i in range(n):
        u, v = p[i], p[(i + 1) % n]; m.face([(u[0], 0, u[1]), (v[0], 0, v[1]), (v[0] * .97, t, v[1] * .97), (u[0] * .97, t, u[1] * .97)], (u[0] + v[0], 0, u[1] + v[1]), base=-1, style="block"); m.face([(u[0] * .97, t, u[1] * .97), (v[0] * .97, t, v[1] * .97), (0, t, 0)], (0, 1, 0), style="clean"); m.face([(u[0], 0, u[1]), (v[0], 0, v[1]), (0, 0, 0)], (0, -1, 0), style="clean")
        if i % 4 == 1: m.rebar(u[0] * .98, t / 2, u[1] * .98, 3, ("x", .4), (u[0], .3, u[1]), .5, .014)


def cover(s, looks, x, z, along="x", n=2, w=None, y=0):
    """A solid of s.low or s.high, but with a look of its own: "low_sunk", "high_posts" ..."""
    hi = looks.startswith("high"); w = w or (.8 if hi else .6); s.at(looks, "concrete", x, z, n if along == "x" else w, w if along == "x" else n, 2.5 if hi else 1.2, y)


def settle(m, s, mat="silt"):
    """Silt, weed and a scoured hollow round the ready-made models that stand on the ground, by their boxes."""
    from props import boxes
    for q in s.props:
        name = q["model"].split("/")[-1][:-4]; B = boxes(name); x, y, z = q["at"]
        if not B or name.startswith(("trace_", "hall_lamp")): m.heap(x, z, .5, .4, .05, y, mat, 0, 9, 2, near=True); continue
        lo = np.min([(c - np.array(d) / 2)[[0, 2]] for c, d, _ in B], 0); hi = np.max([(c + np.array(d) / 2)[[0, 2]] for c, d, _ in B], 0); L, W = hi - lo; c = (lo + hi) / 2; deep = min(.34, .12 + .05 * L); m.push(x, y, z, q["yaw"]); a = math.radians(q["yaw"])
        sz = 1 if math.cos(a) > 0 else -1; sx = 1 if math.sin(a) > 0 else -1                                      # which of its sides look to the weather
        m.heap(c[0], c[1] + sz * W * .46, L * .55 + .3, W * .3 + .45, deep * m.rng.uniform(.8, 1.3), 0, mat, m.rng.uniform(-8, 8), 13, 3); m.heap(c[0] + sx * L * .5, c[1], .75, W * .5 + .3, deep * m.rng.uniform(.6, 1.1), 0, mat, m.rng.uniform(-8, 8), 10, 2); m.heap(c[0] - sx * L * .3, c[1] - sz * W * .5, L * .3, .4, deep * .5, 0, mat, 0, 9, 2)
        for z0, d in ((lo[1], -1), (hi[1], 1)): m.weed((lo[0], z0), (hi[0], z0), (0, d), 0, .36, 1.3)
        m.pop()


def track(m, pts, gauge=1.6, w=.3, lip=.035, mat="silt"):
    """The two marks of what was driven or dragged along pts (x, z). gauge 0: one furrow."""
    from keelyard import rut
    for d in ((-gauge / 2, gauge / 2) if gauge else (0,)): rut(m, pts, w, d, lip=lip, lips=mat, bed="silt")


def chains(s, x, z, yaw, n=2, y=0.0):
    """Hooks n lengths of chain together, from (x, z) toward `yaw` (0 = +X, counterclockwise from above)."""
    from props import put
    a = math.radians(yaw)
    for i in range(n): d = (i + .5) * 4.235; put(s, "prop_chain_run", x + d * math.cos(a), z - d * math.sin(a), yaw, y, solid=False)


POLES = [(-3.5, 10.8), (-3.5, 18.2), (-3.4, 25.6)]           # they lead from the gate to the flats


# --- The layout ---------------------------------------------------------------------------------------------------------
def sled(s, x, z, along, loads=(), n=8, tip=(0, 0)):
    """A hauler's sled, its deck at 1.2 m: safe from wheels. loads: (where along it, length, what) of what it carries: a sealed
    "box", an "open" one or a "tank". tip: how far it has settled, in degrees along and across."""
    w, d = (3, n) if along == "z" else (n, 3); s.at("sled", "hull", x, z, w, d, 1.2, along=along, tip=tip)
    for a, l, *what in loads: s.at("cargo", "hull", x + (a if along == "x" else 0), z + (a if along == "z" else 0), 2.5 if along == "z" else l, l if along == "z" else 2.5, 2.7, 1.2, along=along, what=what[0] if what else "box", tip=tip, on=(x, z))


def layout():
    s = Site("causeway", "Causeway", 5, -62.5, 62.5, -30, 30); DRIFT[0] = "silt"
    # --- A drain along the wall, 1.6 m down, under the road through a duct, and a sump beside the toll house ---
    for x0, x1 in ((-8.4, -7), (7, 8.4)): s.cut(x0, x1, -10, -7, -1.9)      # a step down before the duct, so that one can stand in it
    s.cut(-60, -7, -10, -7, -1.6); s.cut(7, 60, -10, -7, -1.6); s.cut(-7, 7, -9.3, -7.7, -2.15, True)
    s.cut(21, 27.6, -7, -1, -2.0)
    s.ramp("ramp", -60, -53, -10, -7, 0, -1.6, "x", base=-2); s.ramp("ramp", 53, 60, -10, -7, -1.6, 0, "x", base=-2)
    for x, z in ((-11, -9.4), (11, -9.4), (-34, -7.6), (46, -7.6)): s.at("step", "concrete", x, z, 2, 1.2, .8, -1.6)
    s.at("step", "concrete", 21.6, -4, 1.2, 2, 1.0, -2.0)
    s.box("sump_roof", "roof", 20.6, 28, -5.4, -.6, 0, .3)
    for x0, x1 in ((-41, -36.5), (-24, -21), (31, 35.5), (47.8, 50.2)): s.box("slab", "concrete", x0, x1, -10.2, -6.8, -.3, .02)
    s.surface(-62.5, 62.5, -30, -10, "floor"); s.surface(-62.5, 62.5, -7, 30, "silt"); s.surface(-9, 21, -7, 12, "floor"); s.surface(-62.5, 62.5, -30, -22.4, "silt"); s.surface(-9, 9, -30, -10, "floor")

    # --- The sea wall and the gate ---
    s.box("sea_wall", "concrete", -60, -9.3, -22.4, -20, 0, 5.2); s.box("sea_wall", "concrete", 9.3, 40, -22.4, -20, 0, 5.2); s.box("sea_wall", "concrete", 47, 60, -22.4, -20, 0, 5.2)
    s.box("sea_wall_broken", "concrete", 40, 47, -22.4, -20, 0, 2.8)
    for x0, x1 in ((-60, -48), (-37, -9.3), (9.3, 27), (38, 40.6), (47, 60)): s.box("wall_foot", "concrete", x0, x1, -20, -19.2, 0, 1.2)
    for x in (-54, -30, -21, -13.6, 13.6, 20, 51, 57): s.box("buttress", "concrete", x - .7, x + .7, -20, -17.7, 0, 5.0)
    s.at("fallen_slab", "concrete", 43.4, -17.2, 6, 4, 1.0); s.at("fallen_slab", "concrete", 44.6, -18, 2.6, 3, 2.1)
    s.box("gate_tower", "concrete", -9.3, -2.9, -25, -17, 0, 14)
    s.wall("tower_wall", 2.9, 9.3, -17.4, -17.4, 3.4, [(6.1, 1.2, 2.2)], t=.8); s.wall("tower_wall", 2.9, 9.3, -24.6, -24.6, 3.4, [(6.1, 1.2, 2.2)], t=.8)
    s.wall("tower_wall", 3.3, 3.3, -24.2, -17.8, 3.4, t=.8); s.wall("tower_wall", 8.9, 8.9, -24.2, -17.8, 3.4, t=.8)
    s.box("gate_tower", "concrete", 2.9, 9.3, -25, -17, 3.4, 14)
    s.box("gate_lintel", "concrete", -2.9, 2.9, -23.4, -18.8, 10.6, 13.0); s.box("tide_gate", "hull", -2.85, 2.85, -21.5, -20.7, 5.5, 10.2)
    # two open stores against the wall
    for x in (-47.6, -37.4, 27.4, 37.6): s.box("canopy_wall", "concrete", x - .4, x + .4, -20, -13, 0, 3)
    for x0, x1 in ((-48.4, -36.6), (26.6, 38.4)): s.box("canopy_slab", "roof", x0, x1, -20, -12.6, 3, 3.5)

    # --- The toll house: two rooms, and one slab over them and the road ---
    s.wall("toll_wall", 8, 20, -2, -2, 4.5, [(17.4, 1.2, 2.2)], t=.6); s.wall("toll_wall", 8, 20, 8, 8, 4.5, [(11, 1.2, 2.2)], t=.6)
    s.wall("toll_wall", 8, 8, -1.7, 7.7, 4.5, [(2.6, 2, 2.4)], t=.6); s.wall("toll_wall", 20, 20, -1.7, 7.7, 4.5, [(5, 1.2, 2.2)], t=.6)
    s.wall("toll_wall", 14.4, 14.4, -1.7, 7.7, 4.5, [(1.2, 1.2, 2.2)], t=.5)
    s.box("toll_roof", "roof", -7.4, 21, -3, 9, 4.5, 5.2)
    for z in (-1.2, 7.2): s.at("hall_pier", "concrete", -6, z, 1.4, 1.4, 4.5)
    s.box("toll_screen", "concrete", -6.3, -5.7, -.5, 6.5, 0, 3.0); s.box("toll_screen", "concrete", -6.3, -5.7, -.5, 6.5, 3.5, 4.5, draw=False)      # logs let down between the piers against the weather: it is dark under the slab
    for a, b in ((-29.4, -23.6), (-23.6, -18), (-18, -13.75), (-13.05, -9.4), (-9.4, -4), (-4, 2), (2, 7.6), (7.6, 13), (13, 18.6), (18.6, 24.2), (24.2, 29.6)): s.box("plateway", "ground", -1.72, 1.72, a, b, -.2, .07)
    for x, z in POLES: s.at("tide_pole", "thin", x, z, .3, .3, 5.0)
    s.at("bench", "thin", -5.45, 4.2, .4, 2.2, .4, draw=False); s.at("handcart", "thin", 3.5, -11.9, 1.2, 1.9, 1.2, draw=False); s.at("bench", "thin", 9.5, 7.5, 1.9, .36, .4, draw=False)
    s.at("toll_desk", "concrete", 11.3, -.6, 3, .8, 1.2)
    s.at("boom_post", "thin", -8.5, -4.7, .6, .6, 1.25, draw=False)                       # the boom that closed the road
    s.at("lockers", "thin", 8.26, -21.9, .46, 1.7, 1.85, draw=False)      # the watchman's, in the open tower
    s.at("stove", "thin", 8.72, 4.5, .55, .55, .75, draw=False); s.at("lockers", "thin", 14.88, 4.8, .46, 1.7, 1.85, draw=False)

    # --- The refuge: a room on legs, 3.6 m up ---
    for x in (-32.6, -27.4):
        for z in (5.6, 11.4): s.at("walkway_post", "concrete", x, z, 1.1, 1.1, 3.1)
    s.box("refuge_deck", "roof", -33.6, -26.4, 4.6, 12.4, 3.1, 3.6)
    s.wall("refuge_wall", -33.2, -26.8, 5.2, 5.2, 2.8, [(-29, 1.2, 2.2)], t=.4, y=3.6, foot=-6); s.wall("refuge_wall", -33.2, -26.8, 11.8, 11.8, 2.8, [(-31, 1.2, 2.2)], t=.4, y=3.6, foot=-6)
    s.wall("refuge_wall", -33, -33, 5.4, 11.6, 2.8, t=.4, y=3.6, foot=-6); s.wall("refuge_wall", -27, -27, 5.4, 11.6, 2.8, t=.4, y=3.6, foot=-6)
    s.at("bunk", "thin", -32.42, 10.05, .76, 2.0, 1.95, 3.6, draw=False); s.at("stove", "thin", -27.5, 7.9, .55, .55, .75, 3.6, draw=False)
    s.box("refuge_roof", "roof", -33.8, -26.2, 4.4, 12.6, 6.4, 6.9)
    s.at("step", "concrete", -29, 3.6, 2, 2, 2.4); s.at("step", "concrete", -26.9, 3.6, 2.2, 2, 1.2); s.at("step", "concrete", -31, 13.4, 2, 2, 2.4); s.at("step", "concrete", -33.1, 13.4, 2.2, 2, 1.2)
    s.at("tide_staff", "concrete", -11.6, 11.6, 1.8, 1.8, 11)

    # --- What broke down on the road: the home road's sled with its tug, one that sank with a tank, an empty one, one that lost a box ---
    sled(s, 4.4, 17.5, "z", [(-2.3, 3), (1.6, 3.2)]); s.at("tug", "hull", 4.4, 24.6, 3, 4.6, 2.6, along="z")
    sled(s, -20.4, 19.4, "z", [(2.3, 3, "tank")], tip=(-1.6, 2.4)); sled(s, -46, 15.6, "x", [(-1.6, 4.4, "open")], tip=(1.2, -1.5)); sled(s, 33, 9.6, "x", [(2.2, 3, "tank")]); sled(s, 49, 15, "z", [(2.0, 3.6)], tip=(1.5, 3.2)); s.at("cargo", "hull", 45.4, 12.4, 3, 2.5, 2.4, -.0, along="x", what="open", tip=(0, 0)); s.at("tug", "hull", 41.6, 7.6, 4.6, 3, 2.6, along="x")
    # --- Cover: what the sea wall was mended with, and what the tide and the salvors left ---
    put(s, "site_causeway_barrier", -3.9, -12.7, 7); put(s, "site_causeway_barrier", 4.8, 11.5, -5); cover(s, "high_stack", 4.4, 4.4, "z", 4); cover(s, "high_stem", -12.5, -3.4, "x", 4, 1.2); put(s, "prop_pipe_broken", -22.4, 9.4, -36)
    cover(s, "high_basket", -22, -3, "z", 2, 1.1); cover(s, "low_basket", -38.6, 2, "x", 3, .9); pipes(s, -50.4, .6, "z", 4)
    cover(s, "high_torn", -8.4, 25.4, "x", 4); put(s, "prop_slab", -30, 23.4, 14); cover(s, "high_posts", -38, 24, "x", 4, 1.1); cover(s, "low_heap", -54, 21.6, "z", 2.6, 1.3); put(s, "prop_sinker_c", -25.4, -13.6, -9); cover(s, "high_stack", -52, -14, "z", 3, 1.0); cover(s, "low_stack", 20, -13.4, "x", 3, .9); cover(s, "high_torn", 51, -14.6, "x", 4)
    shelter(s, "culvert", 16.6, 20, 6, 5); put(s, "prop_pipe_bend", 12.2, 26.4, 24); cover(s, "high_stem", 27, 14.6, "z", 4, 1.2); cover(s, "low_torn", 25, 4, "z", 3); cover(s, "high_stack", 38, 1.2, "x", 4, 1.0); put(s, "prop_boiler", 47.2, 3, 16); cover(s, "high_posts", 56, 2.6, "z", 4, 1.1); cover(s, "low_basket", 30, 25.4, "x", 4, .9); cover(s, "low_sunk", 57.4, 14, "z", 2)
    # the lorry that never reached the gate
    put(s, "site_causeway_lorry", -9.6, 16.4, 38); put(s, "trace_plate_water", -5.7, 20.4, 158); put(s, "prop_barrel_b", -12.8, 13.6, 70)
    # a boat that broke on the western flats: her upper half is a roof now
    shelter(s, "boat", -53, 7.4, 6, 5); put(s, "prop_wreck_ribs", -45.6, 8.6, 7); put(s, "prop_wreck_bow", -57.0, 15.6, 118); put(s, "prop_rudder", -41.2, 6.2, -28); put(s, "prop_anchor", -39.6, 11.6, 200); chains(s, -40.4, 11.2, 172, 2)
    # the salvors' camp in the east
    shelter(s, "sheets", 43, 21.4, 6, 5); put(s, "trace_workbench", 41.4, 23.1, 180); put(s, "trace_tool_cart", 38.9, 18.2, 62); put(s, "trace_lamp_stand", 45.4, 22.9, 200); put(s, "trace_meal", 44.2, 22.6, 24, .03, solid=False); put(s, "trace_waders", 45.7, 20.9, 100, solid=False); put(s, "trace_stakes", 36.2, 22.6, 88, solid=False); put(s, "prop_barrel_a", 39.6, 23.4, 0)
    put(s, "prop_channel_buoy", 52.4, 21.2, 20); chains(s, 51.0, 21.8, 196, 1); put(s, "prop_net_heap", 48.7, 23.8, 40, solid=False)
    # at the wall and the towers: a winch and its chain, tools by the door; upstairs somebody waited out a tide
    put(s, "hall_winch", -17.4, -15.9, 188); put(s, "prop_bollard", -30.6, -12.1, 0); put(s, "prop_bollard", 12.6, -12.2, 0); put(s, "trace_tool_cart", 9.9, -15.7, 200); put(s, "trace_ladder", -13.6, -15.6, 12, solid=False); put(s, "prop_barrel_a", 8.3, -16.4, 30)
    put(s, "trace_plate_arrow", -4.5, 10.3, 200); put(s, "trace_plate_tally", -25.0, 2.7, -80); put(s, "trace_cairn", -24.4, 4.4, 0); put(s, "trace_meal", -29.5, 7.4, 20, 3.6, solid=False); put(s, "trace_waders", -27.7, 6.1, 130, 3.6, solid=False); put(s, "trace_lamp_stand", -29.2, 11.0, 20, 3.6)
    put(s, "hall_tide_board", 13.86, 4.6, 90); put(s, "hall_oilskins", 15.65, -1.35, 180); put(s, "trace_meal", 10.6, -.6, 8, 1.23, solid=False); put(s, "trace_workbench", 18.9, 6.9, 0); put(s, "prop_net_heap", 23.4, -9.4, 10, -1.6, solid=False); put(s, "prop_pots", 21.7, -5.9, 80, -2.0); put(s, "prop_grille", -18.8, -9.6, 0, -1.6)
    # the breakers that the wall was meant to have, in heaps along the seaward edge
    for x, z, a, h in ((-57.6, 27.2, 20, 1.8), (-52.6, 28.3, 5, 1.5), (-47.4, 28, 33, 1.8), (-36.4, 28.3, 55, 1.9), (-57.8, -12.6, 30, 1.8), (45.2, 28.2, 40, 1.8), (39.4, 28.4, 62, 1.5), (31.8, 28.5, 75, 1.8), (25.2, 28.3, 48, 1.7), (57.8, -14.6, 18, 1.8), (37.4, -23.9, 35, 1.8), (50.6, -24, 10, 1.8)):
        s.turn("breaker", "concrete", x, z, h, h, h, a)
    for x, z, a in ((-55, 28.4, 40), (-50.2, 26.8, 160), (-44.8, 27.2, 95), (-39.2, 27.6, 10), (-33.8, 28.4, 220), (-55, -12.2, 75), (42.4, 27.4, 130), (34.8, 27.8, 20), (28.4, 28.0, 260), (57.4, -12.0, 200), (53.6, -23.9, 60)): put(s, "prop_wave_breaker", x, z, a)
    keep = [(-60, 60, -10.4, -6.6), (20.4, 28.2, -7, 0), (2.8, 9.4, -25, -17), (-9.4, -2.8, -25, -17), (8, 20, -2, 8)]
    road(s, [(0, -29.6), (0, 11)], clear=[k for k in keep[1:]] + [(-60, -7.2, -10.4, -6.6), (7.2, 60, -10.4, -6.6)]); road(s, [(-1.5, 11.5), (-20, 30)], seed=4); road(s, [(3.4, 11.8), (16.8, 30)], seed=5, clear=[(13, 21, 17, 23)]); road(s, [(21.6, 9.6), (30, 17), (55, 29.8)], seed=6, across=1, keep=.95)

    # --- Loot, machines, the way out ---
    s.loot("tool_drawers", 3.96, -21, yaw=E, label="tools", supply=True); s.loot("wood_crate", -42.2, -19.35, yaw=174, label="any", supply=True)
    s.loot("steel_drum", 34.5, -18.8, yaw=165, label="any", supply=True); s.loot("cargo_box", 36.2, -17, yaw=94, label="copper cable")
    s.loot("crew_locker", 8.56, 6.4, yaw=E, label="ammunition"); s.loot("chart_drawers", 13.2, 7.315, yaw=N, label="any", supply=True)
    s.loot("tool_drawers", 16, 7.44, yaw=N, tier=2, label="tools"); s.loot("safe", 19.39, -.9, yaw=W, tier=2, label="ledger, tools", supply=True)
    s.loot("medicine_box", -32.69, 7.4, 3.6, yaw=E, tier=2, label="medicine", supply=True); s.loot("medicine_box", -28, 11.49, 3.6, yaw=N, label="medicine")
    s.loot("steel_drum", 26.8, -1.5, -2, yaw=12, tier=3, label="sump", supply=True); s.loot("wood_crate", 24.5, -1.55, -2, yaw=-5, tier=2, label="sump", supply=True)
    s.loot("steel_drum", -41.8, -7.5, -1.6, yaw=16, tier=2, label="washed in", supply=True); s.loot("cargo_box", -20.45, 18, 1.2, yaw=3, label="cargo", supply=True)
    s.loot("stores_box", 31.4, 9.7, 1.2, yaw=95, label="cargo", supply=True)
    s.thing("bodkin_round", 17, 3.4, count=24); s.thing("bandage", -30, 8, 3.6, 2); s.thing("halyard_round", 6.4, -19, count=30); s.thing("tinned_food", -43.2, 15.6, 1.2); s.thing("stim", 23.6, -3, -2.0)
    s.post("causeway picker 1", "Picker", -38, 19.6, yaw=E, route=[(-25, 25.4), (-24, 15), (-37, 16.2)])
    s.post("causeway picker 2", "Picker", 42.6, 20, yaw=W, route=[(24, 20), (23.6, 11.6), (30, 6), (43, 5.8)])
    s.post("causeway lark", "Lark", 34, 16, 11, yaw=S)
    s.exit("Gate", "Causeway gate", 0, -21, yaw=S, board=(0, 0, -19.2)); s.start = dict(at=[2.4, .15, -14.2], yaw=180)

    # --- Rooms and lamps ---
    s.room("Gate tower", 3.7, 8.5, -24.2, -17.8, 0, 3.4); s.room("Toll room", 8.3, 14.1, -1.7, 7.7, 0, 4.5); s.room("Strong room", 14.7, 19.7, -1.7, 7.7, 0, 4.5); s.room("Refuge", -32.8, -27.2, 5.4, 11.6, 3.6, 6.4); s.room("Duct", -7, 7, -9.3, -7.7, -2.15, -.3); s.room("Sump", 21, 27.6, -5.4, -1, -2, 0)
    s.lamp(6.1, 3.24, -21, 6, 9); s.lamp(11.2, 3.25, 2.2, 9, 11); s.lamp(17.2, 3.1, 7.55, 8, 11, down=False, mount="none"); s.lamp(-3, 4.34, 3, 6, 12); s.lamp(4.6, 4.34, 3, 6, 12); s.lamp(-30, 6.12, 8.5, 4, 8, down=False, mount="none"); s.lamp(-42.5, 2.8, -16.5, 4, 9); s.lamp(32.5, 2.8, -16.5, 4, 9); s.lamp(16.6, 2.8, 20, 3, 7)
    for x, y, z, w in ((-3.6, 3.1, -16.9, S), (6.1 + 1.4, 3.1, -16.9, S), (-16.6, 3.4, -19.94, S), (23.4, 3.4, -19.94, S), (20.4, 3, 6.6, E), (11 + 1.4, 3, 8.4, S), (27.5, -.5, -3.4, W), (-30, 2.7, 6.2, S)): s.lamp(x, y, z, 3, 8, down=False, mount="wall", yaw=w)

    # --- For check.py ---
    s.routes = [("open", "Quick and open", [(0, 29), (-1.5, 12), (-2, 3), (0, -9), (0, -19), (0, -29)]),
                ("covered", "Covered and slow", [(22, 29), (17, 20), (11, 10), (11, 3), (6, 2.6), (5, -6), (6.1, -16), (6.1, -21), (6.1, -28)]),
                ("low", "Low water only", [(-59, -8.5, -.2), (-30, -8.5, -1.6), (-9.4, -8.2, -1.6), (0, -8.5, -2.15), (9.4, -8.2, -1.6), (24, -8.5, -1.6), (24, -3, -2), (24, -8.5, -1.6), (12, -8, -1.6), (8, -14), (0, -19)])]
    s.zones = [("Forecourt", -36, 36, -17, -10.5), ("Road", -14, 24, -6, 29), ("West flats", -59, -14, -6, 29), ("East flats", 24, 59, 0, 29), ("Toll house", 8.4, 19.6, -1.6, 7.6)]
    s.upper = [("Refuge", -32.7, -27.3, 5.5, 11.5, 5.1)]
    s.shot("start", (3.0, 2.05, -17.4), (.6, 1.7, 0), 62, 5); s.shot("inside the refuge", (-28.0, 5.3, 10.4), (-32.6, 4.7, 7.2), 78, 9); s.shot("strong room", (19.2, 1.7, 7.0), (14.8, 1.4, 1.0), 78, 9); s.shot("home", (-1.5, 1.75, 29), (.3, 4.4, -20), 60, 18); s.shot("gate", (-6.5, 1.8, -5.4), (1.4, 5.6, -21), 72, 9); s.shot("wall", (-35.4, 1.8, -11.4), (-8, 3.8, -21), 66, 9); s.shot("refuge", (-18, 1.8, 3), (-34, 3.4, 11), 65, 9)
    s.shot("drain", (30, -.2, -8.6), (18, -.8, -6.6), 70, 9); s.shot("toll", (12.2, 1.7, 7), (6, 1.6, -1.6), 75, 9); s.shot("east", (57, 1.8, 24), (26, 2.6, -8), 62, 9); s.shot("over", (-46, 26, 44), (0, 1, -6), 55, 9)
    return s


# --- Looks ---------------------------------------------------------------------------------------------------------------
@D.look("sea_wall")
def sea_wall(m, lo, hi, q):
    """Cast pieces of 6 m, a lip that throws the waves back, a flat rim behind."""
    for a, b in D.segments(lo[0], hi[0], 6.0):
        m.box((a, lo[1], lo[2]), (b, hi[1] - .5, hi[2]), .05, style="wall", skip="bt"); m.box((a, hi[1] - .55, lo[2] - .1), (b, hi[1], hi[2] - .02), .1, style="clean", skip="")
        m.prism([(hi[2] - .05, hi[1] - 1.25), (hi[2] + .5, hi[1] - .7), (hi[2] + .5, hi[1] - .12), (hi[2] + .38, hi[1]), (hi[2] - .05, hi[1])], "x", a + .03, b - .03, style="clean")
        c = (a + b) / 2
        for y in (1.75, 3.0): m.box((c - .16, y - .16, hi[2] - .04), (c + .16, y + .16, hi[2] + .03), .03, "steel", skip="n", near=True); m.box((c - .07, y - .07, hi[2]), (c + .07, y + .07, hi[2] + .035), .01, "seal", near=True)
    m.weed((lo[0], lo[2]), (hi[0], lo[2]), (0, -1), 0, .6, 3)


@D.look("sea_wall_broken")
def sea_wall_broken(m, lo, hi, q):
    m.box(lo, hi - (0, .35, 0), .05, style="wall", skip="bwe"); n = 7; xs = np.linspace(lo[0], hi[0], n + 1); hs = m.rng.uniform(-.34, -.02, (n + 1, 2)); hs[0] = hs[-1] = -.02
    for i in range(n):
        a, b = xs[i], xs[i + 1]; t = lambda j, k: hi[1] + hs[j][k]
        m.face([(a, t(i, 0), lo[2]), (b, t(i + 1, 0), lo[2]), (b, t(i + 1, 1), hi[2])], (0, 1, 0), style="clean"); m.face([(a, t(i, 0), lo[2]), (b, t(i + 1, 1), hi[2]), (a, t(i, 1), hi[2])], (0, 1, 0), style="clean")
        for z, k, sd in ((lo[2], 0, -1), (hi[2], 1, 1)): m.face([(a, hi[1] - .35, z), (b, hi[1] - .35, z), (b, t(i + 1, k), z), (a, t(i, k), z)], (0, 0, sd), style="clean")
    for x, o in ((lo[0], .5), (hi[0], -.5)):
        for k in range(3): m.rebar(x, 3.2 + k * .55, -21.8, 3, ("z", 1.6), (o, .1, 0), .9)
    m.rebar(lo[0] + 1, hi[1] - .1, -21.2, 7, ("x", 5), (0, 1, .2), .8)


@D.look("wall_foot")
def wall_foot(m, lo, hi, q):
    for a, b in D.segments(lo[0], hi[0], 3.0): m.box((a, 0, lo[2] - .02), (b, hi[1], hi[2]), .12, skip="bn")
    m.weed((lo[0], hi[2]), (hi[0], hi[2]), (0, 1), 0, .5, 4)


@D.look("buttress")
def buttress(m, lo, hi, q):
    z0, z1, t = lo[2], hi[2], hi[1]
    m.prism([(z0, 0), (z1, 0), (z1, 2.7), (z0 + .35, t - .1), (z0, t)], "x", lo[0], hi[0], style="wall"); m.prism([(z1 - .02, 0), (z1 + .1, 0), (z1 + .1, 2.3), (z1 - .02, 2.42)], "x", lo[0] + .3, hi[0] - .3, style="wall"); D.fringe(m, lo, hi, .5)


@D.look("gate_tower")
def gate_tower(m, lo, hi, q):
    cast_tower(m, lo, hi, .7, 3.7, base=0, head=(.45, 2.6, .5), foot=lo[1] > .1); inner = 1 if hi[0] < 0 else -1; xi = hi[0] if inner > 0 else lo[0]; c = (lo[0] + hi[0]) / 2
    for z, sd in ((hi[2], 1), (lo[2], -1)):                    # fins up to the head, dark slots between
        for u in (-1.9, 1.9): m.box((c + u - .38, max(lo[1], .0), min(z, z + sd * .14)), (c + u + .38, hi[1] - 2.7, max(z, z + sd * .14)), .1, base=0, style="wall", skip="b" + ("n" if sd > 0 else "s"))
        y = 5.35; o = lambda d: z + sd * d; m.box((c - .42, y, z - .02), (c + .42, y + .92, z + .02), .004, "seal")      # one deep look-out, not two dashes
        for a, b, ya, yb in ((-.66, -.42, y - .24, y + 1.16), (.42, .66, y - .24, y + 1.16), (-.42, .42, y + .92, y + 1.16), (-.42, .42, y - .24, y)): m.box((c + a, ya, min(z, o(.12))), (c + b, yb, max(z, o(.12))), .04, style="clean", skip="b" if 0 else "")
        for a, b in ((c - .24, y + .1), (c + .24, y + .1)): m.tube([(a, y - .02, o(.05)), (a, y + .94, o(.05))], .016, 5, "steel")
    for z in (-21.75, -20.45): m.box((min(xi, xi + inner * .16), 5.1, z - .11), (max(xi, xi + inner * .16), 11.3, z + .11), .02, "steel", skip="")
    m.box((c - 1.5, hi[1] - .02, lo[2] + 1.6), (c + 1.5, hi[1] + 1.2, hi[2] - 1.6), .35, style="clean")


@D.look("gate_lintel")
def gate_lintel(m, lo, hi, q):
    m.prism([(lo[0], lo[1]), (hi[0], lo[1]), (hi[0], hi[1]), (lo[0], hi[1])], "z", lo[2], hi[2], style="clean")
    for x, d in ((lo[0], 1), (hi[0], -1)): m.prism([(x, lo[1]), (x + d * 1.0, lo[1]), (x, lo[1] - 1.0)], "z", lo[2], hi[2], style="clean")
    for x in (-1.5, 1.5):                                       # the wheels that hold the gate up
        m.lathe((x, hi[1] + .75, -21.1), "x", [(-.2, 0), (-.2, 1.0), (-.12, 1.0), (-.08, .86), (.08, .86), (.12, 1.0), (.2, 1.0), (.2, 0)], 20)
        for a in (-.34, .34): m.box((x + a - .06, hi[1] - .02, -21.6), (x + a + .06, hi[1] + .95, -20.6), .03, "steel")
        for z in (-21.96, -20.24): m.tube([(x, hi[1] + .75, z), (x, 10.1, z)], .05, 6, "steel")


@D.look("tide_gate")
def tide_gate(m, lo, hi, q):
    """The gate, up in its slots: a plate with ribs, dark and wet at the foot."""
    z = (lo[2] + hi[2]) / 2; m.box((lo[0], lo[1], z - .16), (hi[0], hi[1], z + .16), .04, "hull", base=lo[1] - 3, skip="")
    for y in np.linspace(lo[1] + .22, hi[1] - .22, 5): m.box((lo[0], y - .14, lo[2]), (hi[0], y + .14, hi[2]), .05, "hull", base=lo[1] - 3, skip="")
    for x in (lo[0] + .14, -1.4, 0, 1.4, hi[0] - .14): m.box((x - .1, lo[1] + .1, lo[2] + .08), (x + .1, hi[1] - .1, hi[2] - .08), .03, "hull", base=lo[1] - 3, skip="")
    for x in (-1.5, 1.5): m.box((x - .22, hi[1] - .1, lo[2] - .5), (x + .22, hi[1] + .25, hi[2] + .5), .06, "steel", skip="")


def big_roof(m, lo, hi, cut=.45):
    """A thick slab whose rim falls back 45 degrees underneath."""
    r = lambda d: [(lo[0] + d, lo[2] + d), (hi[0] - d, lo[2] + d), (hi[0] - d, hi[2] - d), (lo[0] + d, hi[2] - d)]
    loft(m, [(r(cut), lo[1]), (r(0), lo[1] + cut), (r(0), hi[1] - .06), (r(.06), hi[1])], 0, "clean", top="floor")
    for x0, x1 in D.segments(lo[0] + cut, hi[0] - cut, 4):
        for z0, z1 in D.segments(lo[2] + cut, hi[2] - cut, 4): m.face([(x0 + .012, lo[1], z0 + .012), (x1 - .012, lo[1], z0 + .012), (x1 - .012, lo[1], z1 - .012), (x0 + .012, lo[1], z1 - .012)], (0, -1, 0))
    m.face([(lo[0] + cut, lo[1] + .01, lo[2] + cut), (hi[0] - cut, lo[1] + .01, lo[2] + cut), (hi[0] - cut, lo[1] + .01, hi[2] - cut), (lo[0] + cut, lo[1] + .01, hi[2] - cut)], (0, -1, 0), "seal")


@D.look("toll_roof", "refuge_roof", "refuge_deck", "sump_roof")
def slab_roof(m, lo, hi, q): big_roof(m, lo, hi, min(.45, (hi[1] - lo[1]) * .7))


@D.look("plateway")
def plateway(m, lo, hi, q):
    """The way the sleds went: two iron plates as wide as a runner, bedded in setts that the runners' dogs have worn hollow."""
    z0, z1 = lo[2], hi[2]; L = z1 - z0; t = hi[1]; lean(m, 0, t, (z0 + z1) / 2, m.rng.uniform(-.25, .25), m.rng.uniform(-.12, .12), m.rng.uniform(-.25, .25)); e = L / 2 - .015
    m.box((-1.72, -.24, -e), (1.72, 0, e), .035, "road", skip="b", style="clean")
    for sg in (-1, 1):
        u = -e
        while u < e - .1:
            v = min(e, u + m.rng.uniform(2.2, 3.2)); v = e if e - v < .8 else v; c = sg * 1.33
            if m.rng.uniform() < .08: m.face([(c - .23, .004, u), (c + .23, .004, u), (c + .23, .004, v), (c - .23, .004, v)], (0, 1, 0), "drift"); u = v; continue
            lean(m, c, .0, (u + v) / 2, m.rng.uniform(-.3, .3), m.rng.uniform(-.25, .25), m.rng.uniform(-.8, .8)); g = (v - u) / 2 - .008; m.box((-.23, -.03, -g), (.23, .016, g), .006, "steel", skip="b"); [m.box((d * .23 - .02, .01, -g), (d * .23 + .02, .034, g), .006, "steel", skip="b") for d in (-1, 1)]
            for z in (-g + .14, g - .14): [m.lathe((x, .016, z), "y", [(0, .035), (.012, .03), (.016, 0)], 7, "seal", True) for x in (-.12, .12)]
            m.pop(); u = v
        w = sg * 1.03; m.face([(w - .09, .003, -e), (w + .05, .003, -e), (w + .05, .003, e), (w - .09, .003, e)], (0, 1, 0), "deep")      # where the water stands along the iron
    n = max(2, round(L / .3)); r = m.rng
    for i in range(n + 1):
        z = -e + 2 * e * i / n; k = .013; m.face([(-1.08, .005, z - k + r.uniform(-.01, .01)), (1.08, .005, z - k + r.uniform(-.01, .01)), (1.08, .005, z + k), (-1.08, .005, z + k)], (0, 1, 0), "seal", near=True)
        if i == n: break
        for j in range(5): x = -1.08 + 2.16 * (j + (.5 if i % 2 else .02)) / 5 + r.uniform(-.03, .03); m.face([(x - .011, .005, z), (x + .011, .005, z), (x + .011, .005, z + 2 * e / n), (x - .011, .005, z + 2 * e / n)], (0, 1, 0), "seal", near=True)
        if r.uniform() < .10: x = r.uniform(-.9, .9); m.litter(x, z, .16, 3, .004, "wrack", .8)
    m.pop()


@D.look("tide_pole")
def tide_pole(m, lo, hi, q):
    """A timber mast beside the road: weed as high as every tide comes, iron bands, a basket mark and a lamp at its head."""
    c = (lo + hi) / 2; r = m.rng; lean(m, c[0], lo[1], c[2], r.uniform(0, 90), r.uniform(-1.6, 1.6), r.uniform(-1.6, 1.6)); H = hi[1] - lo[1]
    from works import hang, log
    m.lathe((0, 0, 0), "y", [(-.3, .34), (.10, .34), (.22, .22), (.24, .13)], 10, "cast"); log(m, 0, -.1, 0, H + .1, .135, 0, 90, 0, 9, crook=.3)
    for y in (.9, 2.1, 3.3, 4.5): m.lathe((0, y, 0), "y", [(-.04, .13), (-.04, .165), (.04, .16), (.04, .12)], 9, "steel")
    for y, h in ((.55, .5), (1.2, .55), (1.75, .4)): m.lathe((0, y, 0), "y", [(-h, .14), (-h * .6, .172), (-.05, .165), (.03, .13)], 9, "weed")
    for k in range(14): a = k * .45; hang(m, .165 * math.cos(a), r.uniform(1.0, 2.2), .165 * math.sin(a), (math.cos(a), math.sin(a)), .09, r.uniform(.3, .8))
    for y in np.arange(2.5, H - .1, .38): m.box((-.02, y - .012, -.24), (.02, y + .012, .24), 0, "steel", skip="", near=True)
    for sg in (-1, 1): m.box((-.03, H - .75, min(0, sg * .55)), (.03, H - .67, max(0, sg * .55)), 0, "timber", skip="")
    m.tube([(0, H - .7, -.5), (0, H + .02, 0)], .010, 4, "steel"); m.tube([(0, H - .7, .5), (0, H + .02, 0)], .010, 4, "steel")
    m.lathe((0, H + .04, 0), "y", [(0, .09), (.03, .11), (.05, .08), (.05, 0)], 9, "steel"); m.lathe((0, H + .09, 0), "y", [(0, .065), (.16, .065)], 9, "lamp"); m.lathe((0, H + .25, 0), "y", [(0, .12), (.03, .11), (.08, .03), (.09, 0)], 9, "steel"); m.pop(); m.heap(c[0] + .2, c[2] + .3, .9, .7, .14, lo[1], "silt", 0, 10, 2)


@D.look("toll_screen")
def toll_screen(m, lo, hi, q):
    """Cast logs let down between the two piers, one upon the other; a gap is left under the slab, with bars."""
    n = 6; h = (hi[1] - lo[1]) / n; z0, z1 = lo[2] + .02, hi[2] - .02
    for i in range(n): e = m.rng.uniform(-.03, .03); m.box((lo[0] + .05 + e, lo[1] + i * h - (.1 if not i else -.012), z0), (hi[0] - .05 + e, lo[1] + (i + 1) * h - .012, z1), .035, base=lo[1], skip="", style="wall")
    m.box((lo[0] + .1, lo[1], z0), (hi[0] - .1, hi[1] - .1, z1), 0, "seal"); m.box((lo[0] + .06, hi[1] + .5, lo[2] - .1), (hi[0] - .06, 4.52, hi[2] + .1), .05, base=0, skip="t")
    for z in np.linspace(z0, z1, 4)[1:-1]:
        for x, d in ((lo[0] + .05, -1), (hi[0] - .05, 1)): m.box((min(x, x + d * .09), lo[1], z - .09), (max(x, x + d * .09), 4.5, z + .09), .01, "steel", skip="b")
    for z in np.linspace(z0 + .2, z1 - .2, 14): m.tube([((lo[0] + hi[0]) / 2, hi[1] - .02, z), ((lo[0] + hi[0]) / 2, hi[1] + .55, z)], .016, 5, "steel")
    m.weed((lo[0], lo[2]), (lo[0], hi[2]), (-1, 0), 0, .6, 3); m.weed((hi[0], lo[2]), (hi[0], hi[2]), (1, 0), 0, .4, 2)


def crack(m, x, z, yaw, L, y=.055, w=.018):
    """A crack through a slab, with a branch."""
    r = m.rng; m.push(x, y, z, yaw); n = max(4, int(L / .3)); u = np.linspace(0, L, n + 1); v = np.cumsum(r.normal(0, .09, n + 1)); k = w * np.sin(np.linspace(.25, 2.9, n + 1)) * r.uniform(.6, 1.4, n + 1)
    for i in range(n): m.face([(u[i], 0, v[i] - k[i]), (u[i + 1], 0, v[i + 1] - k[i + 1]), (u[i + 1], 0, v[i + 1] + k[i + 1]), (u[i], 0, v[i] + k[i])], (0, 1, 0), "seal")
    i = n // 2; d = r.choice((-1, 1)); q = [(u[i], v[i]), (u[i] + .35, v[i] + d * .4), (u[i] + .5, v[i] + d * .95)]
    for a, b in zip(q, q[1:]): m.face([(a[0] - .012, 0, a[1]), (a[0] + .012, 0, a[1]), (b[0] + .006, 0, b[1]), (b[0] - .006, 0, b[1])], (0, 1, 0), "seal")
    m.pop()


def left_behind(m):
    """The last morning at the gate: who had a pass went through, and what they could not carry stayed in the queue."""
    import works as X
    X.grating(m, (-7.2, -13.4), (7.2, -13.4), .5, .055, .05)
    for x, z, a, L in ((3.6, -15.8, 70, 2.6), (-5.2, -10.6, 20, 2.4), (5.9, -9.9, 155, 2.2), (-3.9, -2.4, 110, 2.8), (3.1, -5.2, 60, 2.0), (-2.4, 7.9, 95, 2.4)): crack(m, x, z, a, L)
    # the queue before the window, in the order they stood
    r = m.rng
    for x, z, a, k in ((9.0, -3.05, 6, 0), (9.65, -3.1, -14, 1), (10.4, -3.0, 4, 2), (11.35, -3.3, 24, 3), (12.6, -3.05, -8, 4), (13.5, -3.15, 10, 5), (14.7, -2.95, -4, 6), (15.6, -3.2, 17, 7)):
        if k in (2, 6): F.sack(m, x, .0, z, .25, .62, a, "sailcloth"); F.sack(m, x + .46, .0, z + .12, .19, .4, a, "sailcloth")
        elif k in (3, 7): F.suitcase(m, x, .0, z, a, .72, .48, .24, True, "timber"); F.suitcase(m, x + .04, .24, z + .02, a + 11, .58, .4, .2, True, "hull")
        else: F.suitcase(m, x, .0, z, a, r.uniform(.5, .74), r.uniform(.36, .5), .2, False, ("rubber", "timber", "sailcloth", "rubber")[(k * 3) % 4], True, r.uniform(-6, 6)); k % 2 and F.boots(m, x + .55, 0, z + .05, a + 60, k == 5)
    F.handcart(m, 3.5, -11.75, -14); F.suitcase(m, 4.55, .05, -12.7, 40, .62, .42, .2, True, "rubber"); F.bicycle(m, 18.7, -2.62, 0)
    # a bench under the slab where they waited, and who got up from it last
    m.push(-5.45, 0, 4.2, 90); [m.box((-1.1, .34, -.19 + k * .13), (1.1, .385, -.08 + k * .13), .004, "timber", skip="") for k in range(3)]; [m.box((u - .05, 0, -.17), (u + .05, .34, .17), .02, "cast", skip="b") for u in (-.85, .85)]; m.pop()
    F.suitcase(m, -5.5, .385, 3.5, 84, .5, .34, .17, False, "timber"); F.boots(m, -5.0, 0, 5.0, 80); F.sack(m, -5.35, 0, 5.75, .24, .55, 0, "sailcloth"); F.lantern(m, -5.5, .39, 4.7, lit=False)


@D.look("toll_desk")
def toll_desk(m, lo, hi, q): m.box(lo, hi, .08); m.box((lo[0] - .02, hi[1] - .1, lo[2] - .06), (hi[0] + .02, hi[1] + .03, hi[2] + .1), .03, "steel", skip="")


@D.look("tide_staff")
def tide_staff(m, lo, hi, q):
    """Every metre a notch: how high the sea has stood."""
    o = lambda d: octagon(lo, hi, .5, d); rings = [(o(0), 0), (o(0), 1.2), (o(-.3), 1.5)]; y = 2.0
    while y < hi[1] - .9: rings += [(o(-.3), y - .07), (o(-.4), y), (o(-.3), y + .07)]; y += 1.0
    rings += [(o(-.3), hi[1] - 1.1), (o(0), hi[1] - .8), (o(0), hi[1] - .2), (o(-.2), hi[1])]; loft(m, rings); c = (lo + hi) / 2
    for y in (3.5, 6.5, 9.5): loft(m, [(o(-.27), y - .16), (o(-.2), y - .1), (o(-.2), y + .1), (o(-.27), y + .16)], 0, "clean", "steel", top=None)
    D.fringe(m, lo, hi, .5, 4)


@D.look("sled")
def sled_look(m, lo, hi, q):
    """Two runners with raised noses, a hollow between closed by plates, a deck with cleats."""
    al = q["along"]; L, c = (hi[2] - lo[2] if al == "z" else hi[0] - lo[0]), (lo + hi) / 2; lean(m, c[0], lo[1] - .02 * sum(map(abs, q.get("tip", (0, 0)))), c[2], 0 if al == "z" else 90, *q.get("tip", (0, 0))); H = hi[1] - lo[1]; w, e = 1.5, L / 2
    for sg in (-1, 1):
        a, b = sorted((sg * w, sg * (w - .34))); m.prism([(-e + .02, .28), (-e + .3, 0), (e - .95, 0), (e - .02, .85), (e - .02, H - .22), (-e + .02, H - .22)], "x", a, b, "hull", base=0)
        for z in np.linspace(-e + 1.1, e - 1.5, 5): m.box((sg * w - .03, .1, z - .07), (sg * w + .03, H - .2, z + .07), .02, "steel")
    m.box((-w + .3, .02, -e + .25), (w - .3, H - .2, e - .9), .05, "hull", base=0)
    m.box((-w - .03, H - .24, -e), (w + .03, H, e), .05, "steel", skip="")
    for x0, x1 in D.segments(-w + .1, w - .1, .94): m.box((x0 + .02, H - .01, -e + .12), (x1 - .02, H + .012, e - .12), .01, "steel")
    for z in np.linspace(-e + .5, e - .5, 6):
        for sg in (-1, 1): m.tube([(sg * (w - .12), H - .01, z - .1), (sg * (w - .12), H + .07, z - .07), (sg * (w - .12), H + .07, z + .07), (sg * (w - .12), H - .01, z + .1)], .018, 5, "steel", True)
    for sg in (-1, 1): m.tube([(sg * 1.2, .5, e - .5), (sg * .9, .1, e + .3), (.1 * sg, .07, e + 1.7)], .05, 6, "steel")
    m.lathe((0, .06, e + 1.75), "y", [(-.05, .12), (-.05, .2), (.05, .2), (.05, .12)], 12, "steel")
    m.heap(.4, -e + .9, 1.7, 1.3, .22, 0, "silt"); m.pop(); foot(m, lo, hi, .3)


@D.look("cargo")
def cargo(m, lo, hi, q):
    """A sealed box as the haulers used them: a rounded shell, bands, a lid with bolts."""
    al = q["along"]; L, c = (hi[2] - lo[2] if al == "z" else hi[0] - lo[0]), (lo + hi) / 2; o = q.get("on", (c[0], c[2])); what = q.get("what", "box"); tip = q.get("tip", (0, 0))
    lean(m, o[0], lo[1] - 1.2 if lo[1] > 1 else lo[1], o[1], 0 if al == "z" else 90, *tip); m.push(0, 1.2 if lo[1] > 1 else 0, (c[2] - o[1]) if al == "z" else (c[0] - o[0]), 0)
    if what == "tank": tank_load(m, L, hi[1] - lo[1]); m.pop(); m.pop(); return
    H = hi[1] - lo[1]; w, e = 1.25, L / 2; k = .34
    o = [(-w + k, 0), (w - k, 0), (w, k), (w, H - k), (w - k, H), (-w + k, H), (-w, H - k), (-w, k)]; f = lambda d: [(x - math.copysign(d, x), y + (d if y < H / 2 else -d)) for x, y in o]
    m.prism(f(.06), "z", -e + .05, e - .05, "hull", base=-3)
    for z0, z1 in ((-e, -e + .28), (-.16, .16), (e - .28, e)): m.prism(f(0), "z", z0, z1, "hull", base=-3)
    for sg in (-1, 1):
        if what == "open" and sg == (1 if lo[1] > 1 else -1):                          # its door hangs open, and it is empty
            m.face([(-w + .4, .35, sg * (e + .004)), (w - .4, .35, sg * (e + .004)), (w - .4, H - .35, sg * (e + .004)), (-w + .4, H - .35, sg * (e + .004))], (0, 0, sg), "seal"); m.box((w - .42, .3, sg * (e + 1.45)), (w - .3, H - .3, sg * (e + .02)), .03, "hull", skip="", base=-3); m.tube([(-w + .3, .35, sg * (e + .03)), (-w + .3, H - .35, sg * (e + .03))], .035, 5, "steel"); m.heap(0, sg * (e + .1), .8, .3, .16, .32, "silt"); continue
        m.box((-w + .45, .42, sg * e - .05), (w - .45, H - .42, sg * e + .05), .08, "hull", skip="", base=-3); m.lathe((0, H / 2, sg * (e + .03)), "z", [(-.05, .0), (-.05, .3), (.05, .3), (.05, .22), (.02, .2), (.02, 0)] if sg > 0 else [(-.02, 0), (-.02, .2), (-.05, .22), (-.05, .3), (.05, .3), (.05, 0)], 14)
        for z in (-e * .5, e * .5):
            m.box((sg * w - .075, .5, z - .42), (sg * w + .0 if sg > 0 else sg * w + .075, H - .5, z + .42), .03, "steel", skip="") if e > 1.4 else None
    for z in (-e + .14, e - .14): m.tube([(-w - .02, 0, z), (-w - .02, H - k, z), (-w + k, H + .02, z), (w - k, H + .02, z), (w + .02, H - k, z), (w + .02, 0, z)], .03, 5, "steel")
    if tip != (0, 0) or lo[1] < 1:                           # lashings, one of them gone
        for z, end in ((-e * .55, 1.9), (e * .6, 1.2)): m.tube([(w + .06, -.1, z), (w + .05, H - .3, z), (w - .3, H + .05, z), (-w + .3, H + .05, z), (-w - .06, H - .4, z), (-w - (.1 if end < 1.5 else .5), .1 if end < 1.5 else -.9, z + .3)], .02, 5, "cable")
    m.pop(); m.pop()
    if lo[1] < 1: foot(m, lo, hi, .34)


def tank_load(m, L, H):
    """A pressure tank in two saddles."""
    r, e = 1.18, L / 2 - .05; y = H - r - .12
    m.lathe((0, y, 0), "z", [(-e, 0), (-e + .02, r * .45), (-e + .12, r * .78), (-e + .34, r), (e - .34, r), (e - .12, r * .78), (e - .02, r * .45), (e, 0)], 22, "steel")
    for z in np.linspace(-e + .45, e - .45, max(2, round(L / 1.1))): m.lathe((0, y, z), "z", [(-.05, r - .01), (-.05, r + .035), (.05, r + .035), (.05, r - .01)], 22, "steel")
    for z in (-e * .55, e * .55): m.prism([(-1.2, 0), (1.2, 0), (1.12, y - .1), (.86, y - .55), (0, y - r + .02), (-.86, y - .55), (-1.12, y - .1)], "z", z - .13, z + .13, "hull", base=-3)
    m.lathe((0, y + r - .03, e * .3), "y", [(0, .3), (.1, .3), (.1, .36), (.15, .36), (.15, 0)], 14, "steel"); m.tube([(r * .7, y + r * .7, -e + .5), (r * .86, y + .2, -e + .3), (r * .8, .3, -e + .2)], .05, 6, "steel")


def tug_track(m, side, end):
    """One endless belt. The shoes follow the same pitch around both drums and across the ground."""
    x, y, r = side * 1.18, .60, .53
    axle = end - .61
    arc = np.linspace(-math.pi / 2, math.pi / 2, 9)
    links = [(axle, t) for t in arc] + [(-axle, t + math.pi) for t in arc]

    def point(link, radius, dx):
        z, t = link
        return (x + dx, y + radius * math.sin(t), z + radius * math.cos(t))

    # A continuous cross-section survives when the individual cleats disappear.
    for a, b in zip(links, links[1:] + links[:1]):
        mid = (a[1] + b[1]) / 2 if a != links[-1] else -math.pi / 2
        for d in (-1, 1):
            rad = r if d > 0 else r - .09
            m.face([point(a, rad, -.27), point(b, rad, -.27), point(b, rad, .27), point(a, rad, .27)],
                   (0, d * math.sin(mid), d * math.cos(mid)), "seal")
            m.face([point(a, r, d * .27), point(b, r, d * .27), point(b, r - .09, d * .27), point(a, r - .09, d * .27)],
                   (d, 0, 0), "frame")
    for d in (-1, 1):
        for z in np.linspace(-axle, axle, 15)[:-1]:
            z = z + axle / 14
            m.box((x - .30, y + d * .52, z - .098), (x + .30, y + d * .57, z + .098), 0, "frame", skip="", near=True)
            m.box((x - .28, y + d * .57, z - .025), (x + .28, y + d * .60, z + .025), 0, "steel", skip="", near=True)
        for t in arc[:-1]:
            angle = t + (math.pi if d < 0 else 0)
            for inner, outer, half, mat in ((.515, .57, .17, "frame"), (.555, .60, .045, "steel")):
                profile = [(d * axle + radius * math.cos(angle + math.pi / 16 + a),
                            y + radius * math.sin(angle + math.pi / 16 + a))
                           for radius, a in ((inner, -half), (outer, -half), (outer, half), (inner, half))]
                m.prism(profile, "x", x - .30, x + .30, mat, near=True)

    # Recess the frame so a strip of daylight remains under the return run.
    m.box((x - .16, .46, -axle), (x + .16, .82, axle), .045, "hull", base=-1.5, skip="")
    for i, z in enumerate((-axle, -.96, -.32, .32, .96, axle)):
        drum = i in (0, 5)
        radius = .435 if drum else .315
        centre = (x, .60 if drum else .48, z)
        m.lathe(centre, "x", [(-.21, radius), (.21, radius)], 14, "seal")
        def hub(shape, mat, near=False):
            m.lathe(centre, "x", [(side * depth, radius * width) for depth, width in shape[::side]], 14, mat, near)
        hub([(.21, 1), (.21, .79), (.18, .70), (.18, .32), (.265, .29), (.265, .001)], "steel")
        hub([(-.21, .001), (-.21, 1)], "seal")
        hub([(.18, .62), (.195, .60), (.195, .40), (.18, .38)], "frame", True)
        if drum:
            for t in np.arange(8) * math.pi / 4:
                m.lathe((x + side * .2, .6 + .22 * math.cos(t), z + .22 * math.sin(t)), "x",
                        [(-.01, .027), (.015, .027), (.015, .001)][::side], 6, "steel", True)
    # Folded mudguard and bolted side lockers.
    m.box((x - .32, 1.23, -end + .25), (x + .32, 1.34, end - .25), .03, "steel", skip="")
    for a, b in ((-1.84, -.64), (-.61, .45), (.48, 1.43)):
        m.box((x - .265, 1.34, a), (x + .265, 1.86, b), .055, "hull", base=-1.3)
        m.box((x - .275, 1.84, a), (x + .275, 1.91, b), .02, "steel", skip="")
        for z in (a + .14, b - .14):
            m.box((x + side * .26, 1.72, z - .04), (x + side * .29, 1.875, z + .04), 0, "frame", near=True)


def tug_nose(m, end, height):
    """In the inclined face's own plane, +y goes up the plate and +z is out."""
    origin = np.array([0, 1.02, end - .21])
    rise = np.array([0, height - .10, .88]) - origin
    up = unit(rise)
    right = np.array([1., 0., 0.])
    R, p = m.stack[-1]
    m.stack.append((R @ np.column_stack((right, up, np.cross(right, up))), R @ origin + p))
    length = np.linalg.norm(rise)
    m.box((-.855, .07, -.012), (.855, length - .075, .035), .02, "steel", skip="")
    # Recessed radiator with a strip of bent louvres and a central keeper.
    m.box((-.66, .25, .03), (.66, .98, .065), .015, "seal", skip="")
    for i in range(7):
        y = .30 + i * .099
        m.prism([(.06, y), (.116, y - .028), (.116, y + .007), (.06, y + .045)], "x", -.64, .64, "frame" if i == 1 else "steel", near=True)
    m.box((-.034, .23, .063), (.034, 1, .13), 0, "steel", skip="", near=True)
    for s in (-1, 1):
        m.box((s * .79, .05, .025), (s * .86, length - .06, .097), .018, "frame", skip="")
        # Dark inspection windows under a shared rain hood. No live lights.
        m.box((s * .04, length - .68, .03), (s * .735, length - .20, .062), .015, "frame", skip="")
        m.box((s * .085, length - .625, .06), (s * .685, length - .255, .074), 0, "seal", skip="")
        for y in (.16, .60, 1.04, length - .15):
            m.lathe((s * .825, y, .092), "z", [(0, .028), (.024, .028), (.024, .001)], 6, "steel", True)
    m.box((-.89, length - .20, .02), (.89, length - .12, .18), .02, "steel", skip="")
    m.pop()


@D.look("tug")
def tug(m, lo, hi, q):
    """Abandoned tow tractor. The drawbar faces the sled and the radiator faces the road."""
    along = q["along"] == "z"
    c, H = (lo + hi) / 2, hi[1] - lo[1]
    end = (hi - lo)[2 if along else 0] / 2
    m.push(c[0], lo[1], c[2], 0 if along else 90)
    m.prism([(-end + .19, .45), (end - .56, .45), (end - .21, 1.02), (.88, H - .10),
             (-1.46, H - .10), (-end + .19, 1.86)], "x", -.92, .92, "hull", base=-1.6)
    tug_nose(m, end, H)
    m.box((-.66, H - .11, -1.14), (.66, H - .08, .12), .035, "steel", skip="")
    for z in (-.95, -.07):
        m.tube([(-.29, H - .09, z), (-.29, H - .025, z), (.29, H - .025, z), (.29, H - .09, z)], .023, 5, "frame", True)
    for s in (-1, 1):
        tug_track(m, s, end)
        # High side seams, handholds and the engine access grille.
        m.box((s * .915, 1.94, -1.38), (s * .95, 2.35, -.46), .012, "seal", skip="")
        for z in np.linspace(-1.32, -.52, 8):
            m.box((s * .95, 1.96, z), (s * .99, 2.33, z + .05), 0, "steel", skip="", near=True)
        m.box((s * .91, 1.93, -.36), (s * .96, 2.41, .85), .02, "steel", skip="")
        m.tube([(s * .96, 2.17, .12), (s * 1.05, 2.17, .12),
                (s * 1.05, 2.17, .56), (s * .96, 2.17, .56)], .025, 6, "frame", True)
    for d in (-1, 1):
        z = d * (end - .24)
        m.box((-.97, .61, z - .105), (.97, .91, z + .105), .045, "frame", skip="")
        for x in (-.61, .61):
            m.box((x - .14, .63, z), (x + .14, .89, z + d * .135), .028, "steel", skip="")
            m.tube([(x - .09, .75, z + d * .1), (x - .08, .64, z + d * .19), (x, .59, z + d * .205),
                    (x + .08, .64, z + d * .19), (x + .09, .75, z + d * .10)], .032, 6, "steel")
    m.box((-.39, .65, -end), (.39, 1.09, -end + .22), .045, "steel", skip="")
    m.lathe((0, 1.08, -end + .12), "y", [(-.23, .07), (.08, .07), (.08, .11), (.14, .11), (.14, .001)], 8, "frame")
    m.pop()
    D.fringe(m, lo, hi, .4, 2.5)
    m.heap(c[0], c[2], (hi[0] - lo[0]) * .72, (hi[2] - lo[2]) * .66, .2, 0, "silt")


def gatehouse(m):
    """What works the gate and who watched it: a guard room high in the west tower, a hoist on the bridge, weights that hang where the
    gate was let up, ladders, lamps over the road, the pipes that feed them."""
    top = 14.0
    for sg in (-1, 1):
        lo, hi = np.array([-9.3, 0, -25.0]) if sg < 0 else np.array([2.9, 0, -25.0]), np.array([-2.9, 14, -17.0]) if sg < 0 else np.array([9.3, 14, -17.0]); c = (lo[0] + hi[0]) / 2
        F.rail(m, [(x, top, z) for x, z in octagon(lo, hi, .7, .1)], closed=True, gap=1.5)
        for z, yaw in ((-17, S), (-25, N)):                        # the band of windows under the head, and pipes up beside the fins
            d = 1 if yaw == S else -1; F.window(m, c, 8.35, z + d * .02, yaw, 2.7, .95, .0 if sg > 0 else .32, sg < 0, 0); F.streaks(m, c, 5.08, z + d * .006, yaw, .7, 2.6, 12)
            F.ties(m, "z", z, d, lo[0] + .8, hi[0] - .8, .3, 11.2)
        F.ladder(m, sg * 9.3, 5.2, -21.9, top, W if sg < 0 else E)      # from the crest of the sea wall to the head: out of reach from the road
        xi = sg * 2.9; w = lambda u: xi + sg * u
        F.bundle(m, [[(w(.86 + k * .13), .1, -16.93), (w(.86 + k * .13), 10.0 - k * .13, -16.93), (w(.62 + k * .02), 10.35, -16.93), (w(-.1), 10.9 + k * .13, -18.68), (w(-1.6), 10.9 + k * .13, -18.68)] for k in range(3)], .042, [((w(.99), y, -16.94), (.25, .03, .05)) for y in np.arange(1.1, 10, 1.25)], "steel")
        F.pipe(m, [(w(5.1), 11.5, -16.79), (w(5.1), .35, -16.79), (w(5.1), .15, -16.72)], .06, 3.0); m.box((w(5.1) - .16, 11.2, -17.02), (w(5.1) + .16, 11.65, -16.66), .04, "steel", skip="")
        F.arm_lamp(m, w(.42), 5.05, -16.99, S, 1.15, .27); D.junction(m, w(1.75), 1.5, -17.0, S, .55, .8)
        F.pipe(m, [(w(1.75), 1.9, -16.95), (w(1.75), 3.3, -16.95), (w(1.12), 3.6, -16.95)], .03, 9)
        # the weight that holds the gate up: a cast block in its guides, low now, on two ropes from the wheel
        x = sg * 2.28; y = 5.6; m.box((x - .38, y, -18.72), (x + .38, y + 2.1, -18.12), .06, base=y - 4, skip=""); m.box((x - .42, y + .5, -18.76), (x + .42, y + .62, -18.08), .02, "steel", skip=""); m.box((x - .42, y + 1.5, -18.76), (x + .42, y + 1.62, -18.08), .02, "steel", skip="")
        for u in (-.16, .16): m.tube([(x + u, y + 2.05, -18.42), (x + u, 13.55, -18.42)], .018, 5, "cable")
        for z in (-18.80, -18.04): m.box((sg * 2.9 - (.1 if sg > 0 else -.0), 5.2, z - .05), (sg * 2.9 + (.0 if sg > 0 else .1), 13.0, z + .05), .01, "steel")
        m.lathe((x, 13.62, -18.42), "x", [(-.24, 0), (-.24, .42), (-.18, .42), (-.12, .34), (.12, .34), (.18, .42), (.24, .42), (.24, 0)], 18, "steel"); [m.box((x + e - .03, 12.98, -18.6), (x + e + .03, 13.7, -18.24), .02, "steel") for e in (-.31, .31)]
    F.hoist(m, 0, 13.0, -19.7, S, 1.3); m.box((-2.2, 13.0, -22.5), (2.2, 13.06, -22.3), .01, "steel")
    F.rail(m, [(-2.75, 13.0, -18.86), (-1.75, 13.0, -18.86)]); F.rail(m, [(1.75, 13.0, -18.86), (2.75, 13.0, -18.86)]); F.rail(m, [(-1.75, 13.0, -18.86), (1.75, 13.0, -18.86)], gap=1.75); F.rail(m, [(-2.8, 13.0, -23.32), (2.8, 13.0, -23.32)])
    F.tide_signal(m, -6.1, 15.2, -21, 6.2, 0, (.45, .85))
    z = -18.78; [m.lathe((x, 12.1, z), "z", [(0, .0), (0, .26), (.12, .26), (.14, .2), (.09, .19), (.08, 0)], 16, "steel") or m.lathe((x, 12.1, z), "z", [(.085, 0), (.085, .185)], 14, "lamp") for x in (-.55, .55)]
    # inside the open tower: what a watchman had at hand
    F.shelf(m, 3.7, 1.55, -22.6, E, 1.5, .14, 2, seed=4); F.hooks(m, 8.5, 1.7, -22.6, W, 1.1, 6); F.dial(m, 8.5, 2.35, -19.4, W, .24, 4.0); F.pipe(m, [(3.78, .1, -18.1), (3.78, 3.1, -18.1), (3.78, 3.1, -23.8)], .05, 2.2); F.leak(m, 3.71, 3.0, -19.6, E, 1.6)


def tower_room(m):
    """The open tower at the player's back: where the watch sat. Boards up to the shoulder, lockers, the ropes' box, a gangway through."""
    F.locker(m, 8.49, 0, -21.9, W, 4, .42, ajar=(1,)); F.boards(m, 5.5, 6.7, -24.1, -17.9, 0, "z"); F.lining(m, 8.5, 0, -19.5, W, 2.6, 1.25, gone=(.62,)); F.lining(m, 3.7, 0, -23.1, E, 1.9, 1.25); F.lining(m, 3.7, 0, -18.95, E, 2.1, 1.25, gone=(.2,))
    for z in (-23.2, -19.1): D.portal(m, "x", z, .4, 3.7, 8.5, 3.4, .22, .5, base=0)
    F.sheets(m, 3.7, 1.5, -18.9, E, 1.3, .8, 4, 11); F.pigeonholes(m, 8.5, 1.95, -20.1, W, 1.3, .8, .14, 5, 4); D.junction(m, 3.7, 1.7, -19.85, E, .4, .6)
    F.bundle(m, [[(8.42, .05, -23.5 + k * .12), (8.42, 3.38, -23.5 + k * .12)] for k in range(4)], .035, [((8.44, y, -23.32), (.05, .03, .26)) for y in (.6, 1.7, 2.8)], "steel")


def store_walls(m):
    """The two open stores: ribs on their side walls, a shelf, a line along each."""
    import works as X
    for x in (-47.6, -37.4, 27.4, 37.6):
        inn = 1 if x in (-47.6, 27.4) else -1
        for sg in (-1, 1):
            for z in (-18.2, -15.9, -13.6): X.rib(m, "z", z, x + sg * .4, sg, 0, 2.95, .5, .13, -.6, 0)
            D.conduit(m, [(x + sg * .46, 2.35, -19.9), (x + sg * .46, 2.35, -13.1)], .04); D.junction(m, x + sg * .4, 1.5, -14.75, E if sg > 0 else W, .5, .75)
        F.shelf(m, x + inn * .4, 1.55, -17.05, E if inn > 0 else W, 1.5, .14, 2, .36, int(abs(x)))


def duct(m):
    """Under the road: rings of the cast, a cable on hooks, silt in both corners."""
    y = -2.15
    for x in np.arange(-5.6, 5.7, 2.8):
        for z, d in ((-9.3, 1), (-7.7, -1)): m.box((x - .2, y, min(z, z + d * .07)), (x + .2, -.3, max(z, z + d * .07)), .03, base=y, skip="tb" + ("n" if d > 0 else "s"))
        m.box((x - .2, -.38, -9.3), (x + .2, -.29, -7.7), .03, style="clean", skip="tns")
    for z, d in ((-9.3, 1), (-7.7, -1)):
        us = np.linspace(-7, 7, 22); w = .16 + .12 * m.rng.uniform(0, 1, 22); h = .07 + .09 * m.rng.uniform(0, 1, 22)
        for a, b, w0, w1, h0, h1 in zip(us, us[1:], w, w[1:], h, h[1:]): m.face([(a, y + h0, z - d * .01), (b, y + h1, z - d * .01), (b, y - .01, z + d * w1), (a, y - .01, z + d * w0)], (0, 1, d * .5), "deep")
    for z, d in ((-9.3, 1), (-7.7, -1)): m.box((-7, -.33, min(z - d * .01, z + d * .03)), (7, -.296, max(z - d * .01, z + d * .03)), 0, "seal", skip="t")
    F.bundle(m, [[(-7.1, -.62 - k * .11, -9.21), (7.1, -.62 - k * .11, -9.21)] for k in range(3)], .045, [((x, -.73, -9.22), (.03, .24, .07)) for x in np.arange(-4.2, 5, 2.8)])


def bed(m, *a, **k):
    """A heap of the same silt that the floor of a trench is made of: no pale rim."""
    g = m.ground_at; m.ground_at = None
    try: m.heap(*a, **k)
    finally: m.ground_at = g


def toll_house(m):
    """The side that a raid sets out past: a counter window with its shutter half down, a lamp over it, pipes under the eaves, the signal
    mast and a rail on the roof, a boom that stands open over the road. In the rooms what a toll keeper leaves."""
    F.window(m, 12.0, 1.15, -2.3, N, 2.2, 1.15, .36, True, 0); m.box((10.8, 1.0, -2.44), (13.2, 1.06, -2.28), .01, "steel", skip=""); F.arm_lamp(m, 10.4, 3.4, -2.3, N, .8, .24)
    F.window(m, 19.98 + .32, 2.4, 2.3, E, 1.3, .55, 0, False, 5); F.window(m, 15.9, 2.55, -2.3, N, 1.0, .5, 0, False, 4); F.window(m, 17.2, 2.4, 8.3, S, 1.6, .55, .3, False, 5)
    F.ties(m, "z", -2.3, -1, 8.2, 19.8, 0, 4.4); F.ties(m, "x", 7.7, -1, 3.8, 7.8, 0, 4.4); F.ties(m, "x", 20.3, 1, -1.8, 7.8, 0, 4.4)
    # knees that carry the beams, and light strips on them where the road goes under
    for z in (-1.2, 7.2):
        for x, d in ((-5.3, 1), (7.68, -1)): m.prism([(x, 3.95), (x + d * 1.5, 3.95), (x + d * 1.1, 3.55), (x, 2.55)], "z", z - .4, z + .4, style="clean")
    z = -1.68; m.box((-3.2, 3.98, z), (-1.4, 4.08, z + .1), .02, "steel", skip=""); m.box((-3.1, 3.95, z + .01), (-1.5, 3.985, z + .07), 0, "lamp", skip="t"); m.box((4.0, 3.98, z), (5.8, 4.08, z + .1), .02, "steel", skip=""); m.box((4.1, 3.95, z + .01), (5.7, 3.985, z + .07), 0, "lamp", skip="t")
    F.bundle(m, [[(19.6, 4.2 - k * .12, -2.36), (8.0, 4.2 - k * .12, -2.36), (7.55, 4.2 - k * .12, -1.68), (-5.1 + k * .1, 4.2 - k * .12, -1.68), (-5.2 + k * .1, 4.1 - k * .12, -1.96), (-5.6 + k * .1, 1.4, -1.96)] for k in range(3)], .035, [((x, 4.08, -2.35), (.03, .2, .05)) for x in np.arange(8.6, 19.6, 1.8)] + [((x, 4.08, -1.67), (.03, .2, .05)) for x in np.arange(-4.6, 7.4, 1.7)], "steel")
    D.junction(m, -5.5, 1.35, -1.9, N, .6, .75)
    for x, z in ((14.1, -2.38), (8.06, 8.38), (19.7, -2.38)): F.pipe(m, [(x, 4.75, z), (x, .3, z), (x, .16, z + math.copysign(.13, z))], .06, 2.2); m.box((x - .13, 4.5, z - .1), (x + .13, 4.8, z + .1), .03, "steel", skip="")
    F.rail(m, [(-7.1, 5.2, 8.7), (-7.1, 5.2, -2.7), (6.4, 5.2, -2.7)]); F.rail(m, [(8.9, 5.2, -2.7), (20.7, 5.2, -2.7), (20.7, 5.2, 8.7), (13, 5.2, 8.7)]); F.rail(m, [(9.6, 5.2, 8.7), (-3.4, 5.2, 8.7)])
    F.tide_signal(m, 9.0, 5.2, .6, 6.4, 0, (.86, .42)); F.boom(m, -8.5, 0, -4.7, 0, 7.4, 61)
    # the toll room: behind the desk
    m.box((12.2, 1.23, -.85), (12.62, 1.55, -.45), .03, "steel"); m.box((12.24, 1.55, -.8), (12.58, 1.6, -.5), .02, "steel"); m.tube([(12.62, 1.4, -.65), (12.74, 1.4, -.65), (12.74, 1.5, -.65)], .012, 4, "steel", True)
    for i, (x, z, a) in enumerate(((11.6, -.55, 12), (11.68, -.52, 24), (11.62, -.56, -8))): m.push(x, 1.23 + i * .035, z, a); m.box((-.17, 0, -.12), (.17, .034, .12), .004, ("hull", "cast", "rubber")[i], base=-3, skip=""); m.pop()
    m.push(10.95, 1.232, -.62, 6); [m.box((min(0, sg * .2), 0, -.14), (max(0, sg * .2), .018, .14), .004, "cast", skip="") for sg in (-1, 1)]; m.pop()
    F.arm_lamp(m, 12.95, 2.2, -1.69, S, .7, .16); F.shelf(m, 11.0, 1.62, -1.7, S, 2.6, .14, 3, .36, 7); F.dial(m, 13.45, 2.5, -1.7, S, .27, 2.4); F.hooks(m, 9.1, 1.75, -1.7, S, .9, 5, 9); F.stove(m, 8.72, 0, 4.5, E, 2.9, .5)
    F.pipe(m, [(14.08, .1, 7.5), (14.08, 3.5, 7.5), (14.08, 3.5, -1.55), (8.4, 3.5, -1.62)], .055, 2.2); F.pipe(m, [(14.09, 3.32, 7.3), (14.09, 3.32, -1.5)], .03, 2.6); F.leak(m, 14.13, 3.3, 3.0, W, 2.3, .3); F.leak(m, 8.32, 4.1, .2, E, 2.6, .3)
    # its own face: boards up to the shoulder, a grille over the counter, an office rack, a bell lamp on a cord, walking boards on the wet floor
    F.lining(m, 10.95, 0, -1.7, S, 5.2, 1.25); F.lining(m, 14.15, 0, 4.7, W, 5.6, 1.25, gone=(.3, .34, .72)); F.lining(m, 8.3, 0, 4.85, E, 1.6, 1.25); F.lining(m, 8.3, 0, 7.3, E, .7, 1.25); F.lining(m, 8.3, 0, .1, E, 3.0, 1.25)
    F.pigeonholes(m, 9.15, 2.1, -1.7, S, 1.5, 1.0, .14, 7, 5); F.sheets(m, 8.3, 2.05, 6.0, E, 1.9, .95, 5); F.sheets(m, 14.15, 1.55, 6.1, W, 1.5, .8, 4, 8); F.grille(m, 9.82, 12.78, 1.24, 2.5, -.98, .13, (10.7, 11.3, 0, 1.6)); [m.box((x - .035, 1.2, -1.02), (x + .035, 2.55, -.94), .004, "steel", skip="") for x in (9.82, 12.78)]
    [m.tube([(11.2 + u, 3.36, 2.2), (11.2 + u, 4.5, 2.2)], .010, 4, "cable") for u in (-.5, .5)]; y = F.boards(m, 8.5, 13.6, 1.9, 3.1, 0); F.boards(m, 10.2, 11.4, .1, 1.8, 0, "z"); m.push(9.5, 0, 7.5); [m.box((-.95, .34, -.16 + k * .12), (.95, .385, -.06 + k * .12), .004, "timber", skip="") for k in range(3)]; [m.box((u - .05, 0, -.15), (u + .05, .34, .17), .02, "cast", skip="b") for u in (-.75, .75)]; m.pop(); F.suitcase(m, 9.9, .385, 7.5, 4, .5, .34, .17, False, "rubber")
    # the strong room: plates riveted over the cast, a wall of boxes, the door that kept it, a caged lamp by the way in
    F.lining(m, 17.2, 0, 7.7, N, 4.8, 2.35, "steel", t=.02, seam=1.0); F.lining(m, 19.7, 0, 3.9, W, .9, 2.35, "steel", t=.02); F.lining(m, 19.7, 0, 1.3, W, 5.6, 2.35, "steel", t=.02, seam=1.0); F.lining(m, 14.65, 0, 4.9, E, 5.4, 2.35, "steel", t=.02, seam=1.0); F.lining(m, 14.65, 0, -.6, E, 2.0, 2.35, "steel", t=.02, seam=1.0)
    F.deposit_boxes(m, 14.67, .35, 2.95, E, 1.7, 1.75, .13, 5, 6); F.deposit_boxes(m, 19.68, .35, 1.6, W, 3.4, 1.4, .13, 9, 5, 4); F.safe_door(m, 14.63, 0, -.45, E, 1.2, 2.2)
    F.boards(m, 16.3, 17.3, -1.3, 7.0, 0, "z"); F.boards(m, 17.5, 19.6, 4.5, 5.5, 0)      # a gangway over the wet floor, from door to door
    for z in (3.0,): D.portal(m, "x", z, .5, 14.65, 19.7, 4.5, .4, .7, base=0); D.portal(m, "x", z + 1.6, .5, 8.3, 14.15, 4.5, .4, .7, base=0)
    D.lamp(m, dict(at=(17.2, 3.1, 7.66), mount="wall", yaw=N)); F.pipe(m, [(17.2, 3.3, 7.66), (17.2, 4.45, 7.66)], .022, 1)
    F.locker(m, 14.67, 0, 4.8, E, 4, .42, ajar=(2,)); F.shelf(m, 17.0, 1.5, 7.69, N, 1.8, .14, 2, .36, 12); F.pipe(m, [(19.62, .1, -1.4), (19.62, 3.6, -1.4), (19.62, 3.6, 7.6)], .055, 2.4); F.leak(m, 19.68, 3.5, 2.2, W, 2.2, .3); F.leak(m, 17.4, 4.3, -1.68, S, 2, .5); F.window(m, 16.2, 2.0, -1.7, S, 1.0, .5, 0, False, 4, False)


def refuge_drain(m):
    """A folded gutter on the long eave feeding the two pipes against the wall."""
    # The lip folds outwards. The hangers wrap underneath and bolt into the slope of the slab.
    m.prism([(-26.23, 6.76), (-26.04, 6.76), (-25.99, 6.89), (-25.96, 6.87),
             (-26.02, 6.73), (-26.23, 6.73)], "z", 4.46, 12.54, "steel")
    for z in (4.46, 12.54):
        m.box((-26.22, 6.72, z - .016), (-25.98, 6.9, z + .016), 0, "steel", skip="")
    for z in (4.65, 5.95, 7.2, 8.45, 9.7, 10.95, 12.35):
        m.prism([(-26.4, 6.62), (-26.03, 6.72), (-25.98, 6.87), (-25.94, 6.88),
                 (-26.0, 6.68), (-26.4, 6.56)], "z", z - .036, z + .036, "steel")
    for z, r in ((5.6, .05), (11.2, .06)):
        m.box((-26.24, 6.57, z - .16), (-25.96, 6.75, z + .16), .035, "steel", skip="")
        # A short offset clears the bevel. The open shoe throws rain clear of the pier.
        path = [(-26.1, 6.61, z), (-26.1, 6.44, z), (-26.72, 6.17, z),
                (-26.72, 2.74, z), (-26.53, 2.58, z), (-26.4, 2.58, z)]
        m.tube(bend(path, .12, 3), r, 8, "steel")
        m.lathe((-26.4, 2.58, z), "x", [(-.06, r * 1.2), (.02, r * 1.2), (.02, r * .86), (-.08, r * .86)], 8, "steel")
        for y in (6.0, 5.15, 3.84, 2.94):
            m.tube([(-26.72, y - .05, z), (-26.72, y + .05, z)], r * 1.36, 8, "steel")
            m.box((-26.87, y - .035, z - .11), (-26.75, y + .035, z + .11), 0, "steel", skip="", near=True)


def refuge_piers(m):
    """A splayed foot buried in the mud and a steel jacket where each pier meets the deck."""
    for x in (-32.6, -27.4):
        for z in (5.6, 11.4):
            lo, hi = (x - .55, 0, z - .55), (x + .55, 3.1, z + .55)
            ring = lambda d: octagon(lo, hi, .22, d)
            loft(m, [(ring(.095), -.22), (ring(.095), .21), (ring(-.01), .34)], top=None)
            loft(m, [(ring(-.01), 2.81), (ring(.035), 2.83), (ring(.035), 3.07),
                     (ring(.065), 3.09), (ring(.065), 3.13)], mat="steel", top=None)
            for side in (-1, 1):
                for dz in (-.24, .24):
                    if x == -27.4 and side == 1 and dz < 0: continue  # leave room for the drain strap
                    m.lathe((x + side * .585, 2.95, z + dz), "x", [(-.035, .002), (-.035, .04), (.035, .04), (.035, .002)], 6, "steel", True)


def refuge_lamp_mount(m):
    # The wall fixture hangs under the open deck. Close its back and tie it to the slab.
    m.box((-30.14, 2.45, 6.05), (-29.86, 2.95, 6.09), .015, "steel", skip="")
    m.box((-30.045, 2.85, 6.03), (-29.955, 3.12, 6.08), 0, "steel", skip="t")
    m.box((-30.16, 3.065, 5.97), (-29.84, 3.12, 6.19), .014, "steel", skip="t")


def refuge_laundry(m):
    a, b = np.array((-32.75, 6.05, 6.9)), np.array((-30.6, 6.05, 5.45))
    # Both ends of the line stand five centimetres off the concrete.
    for at, axis in ((a, "x"), (b, "z")):
        m.lathe(at, axis, [(-.06, .065), (-.035, .065), (-.035, .022),
                            (.008, .022), (.008, .036), (.023, .036), (.023, 0)], 8)
    loads = [(.36, .95, .85, "sailcloth"), (.78, .5, .6, "rubber")]
    sag = .12
    F.line_with(m, a, b, loads, sag)
    # Peg both folds to the cord.
    for centre, width, _, _ in loads:
        for side in (-1, 1):
            t = centre + side * .36 * width / np.linalg.norm(b - a)
            x, y, z = a + (b - a) * t - (0, sag * 4 * t * (1 - t), 0)
            m.box((x - .019, y - .045, z - .018), (x + .019, y + .04, z + .018), 0, "timber", skip="")


def refuge(m):
    """The room on legs, as those who are caught by the tide find it: a light on the roof, a ring by the door, a bunk, a stove, a shelf."""
    y = 3.6; F.window(m, -26.8, 4.75, 8.4, E, 1.7, .75, .45, True); F.window(m, -33.2, 4.75, 7.6, W, 1.5, .75, 0, False); F.window(m, -31.3, 4.85, 5.0, N, 1.2, .6, .5, True); F.window(m, -28.7, 4.85, 12.0, S, 1.2, .6, 0, False)
    F.rail(m, [(-26.55, y, 12.2), (-26.55, y, 5.0)]); F.rail(m, [(-33.45, y, 5.0), (-33.45, y, 12.2)]); F.rail(m, [(-33.4, y, 4.75), (-30.2, y, 4.75)]); F.rail(m, [(-29.8, y, 12.25), (-26.6, y, 12.25)]); F.rail(m, [(-33.5, 6.9, 4.7), (-26.5, 6.9, 4.7), (-26.5, 6.9, 12.3), (-33.5, 6.9, 12.3)], closed=True)
    F.tide_signal(m, -32.2, 6.9, 6.2, 4.6, 90, (.9, .9)); F.arm_lamp(m, -30.05, 6.0, 5.0, N, .55, .2); F.arm_lamp(m, -30.0, 6.0, 12.0, S, .55, .2)
    m.tube([(-28.05 + .3 * math.cos(t), 5.3 + .3 * math.sin(t), 4.94) for t in np.linspace(0, math.tau, 15)[:-1]], .055, 7, "rubber", closed=True); [m.tube([(-28.05 + .3 * math.cos(t) - .07 * math.sin(t), 5.3 + .3 * math.sin(t) + .07 * math.cos(t), 4.87), (-28.05 + .3 * math.cos(t) + .07 * math.sin(t), 5.3 + .3 * math.sin(t) - .07 * math.cos(t), 4.87)], .02, 4, "cable", True) for t in (.8, 2.4, 3.9, 5.5)]
    refuge_drain(m); refuge_piers(m); refuge_lamp_mount(m)
    for x in (-32.6, -27.4):                                     # knees between the legs and the deck
        for z, d in ((6.15, 1), (10.85, -1)): m.prism([(z, 3.1), (z + d * .9, 3.1), (z, 2.2)] if d > 0 else [(z, 3.1), (z, 2.2), (z + d * .9, 3.1)], "x", x - .2, x + .2, style="clean")
    F.bunk(m, -32.8, y, 10.05, E, 1.95, .72, 2, (1, 0)); F.stove(m, -27.5, y, 7.9, W, 2.3, .5); F.shelf(m, -31.4, 5.0, 5.4, S, 1.7, .14, 2, .34, 21); F.hooks(m, -27.2, 5.3, 9.9, W, 1.3, 7, 5); F.dial(m, -29.9, 5.75, 11.6, N, .2, 5.2); F.leak(m, -32.79, 6.3, 8.3, E, 1.8, .3); F.leak(m, -29.6, 6.3, 11.59, N, 1.5, .3)
    F.shelf(m, -32.8, 5.75, 7.6, E, 1.5, .14, 1, .34, 33)
    # its own face: a painted lining as in a ship's cabin, boards underfoot, a storm lantern on a hook, blankets drying
    for x, z, yaw, w in ((-31.55, 5.4, S, 2.4), (-27.65, 5.4, S, .85), (-28.75, 11.6, N, 3.0), (-32.25, 11.6, N, 1.0), (-32.8, 8.5, E, 6.1), (-27.2, 8.5, W, 6.1)): F.lining(m, x, y, z, yaw, w, 1.9, "cabin", t=.02, seam=1.0)
    F.boards(m, -32.0, -27.4, 6.0, 11.0, y, gone=.04); F.lantern(m, -30, 5.62, 8.5, 6.4); refuge_laundry(m)


def along_the_wall(m):
    """The sea wall's crest and the drain: a broken rail, lamps, a run of cables in the drain on brackets."""
    for x0, x1 in ((-58, -49), (-46, -30.5), (-27, -11)): F.rail(m, [(x0, 5.2, -21.9), (x1, 5.2, -21.9)], gap=2.2)
    for x0, x1 in ((11, 22), (26, 36), (50, 59)): F.rail(m, [(x0, 5.2, -21.9), (x1, 5.2, -21.9)], gap=2.2)
    for x in (-24.5, -51, 17, 54.5): F.arm_lamp(m, x, 3.2, -19.95, S, .9, .24, x in (-24.5, 17))
    for x0, x1 in ((-20.6, -7.2), (7.2, 20.8)): F.bundle(m, [[(x0, -.5 - k * .15, -7.08), (x1, -.5 - k * .15, -7.08)] for k in range(3)], .06, [((x, -.65, -7.05), (.04, .32, .09)) for x in np.arange(x0 + 1.2, x1, 2.6)])
    for x0, x1 in ((-52.8, -7.2), (7.2, 52.8)): F.bundle(m, [[(x0, -.42 - k * .13, -9.92), (x1, -.42 - k * .13, -9.92)] for k in range(4)], .055, [((x, -.62, -9.95), (.04, .32, .09)) for x in np.arange(x0 + 1.2, x1, 3.0)])


def fewer(m, same=(("rubber", "seal"),), big=("cast", "silt", "sand", "hull", "timber", "floor", "road", "cable", "seal")):
    """Every material and every split into near and far costs the game a draw call in each piece of ground. Last of all: what looks the
    same becomes the same, and small amounts that are drawn from near only join the large part next to them."""
    m.grow(); same = dict(same)
    def join(a, b):
        n = m.counts[b]; P, N, U, I = m.parts.pop(a); m.counts[b] += m.counts.pop(a); q = m.parts[b]; q[0].extend(P), q[1].extend(N), q[2].extend(U), q[3].extend(i + n for i in I)
    for k in list(m.parts):
        if k[2] in same: join(k, (k[0], k[1], same[k[2]], k[3]))
    for mat in big:
        near = [k for k in m.parts if k[2] == mat and k[3]]
        if near and sum(sum(len(i) for i in m.parts[k][3]) for k in near) < 3 * 6000: [join(k, (k[0], k[1], mat, False)) for k in near]


def strewn(s, m, x0, x1, z0, z1, n, stones=.35):
    """As litter(), for this place: torn wrack instead of round mats of it, and nothing in the rooms."""
    solid = [(q["lo"], q["hi"]) for q in s.solids if q["lo"][1] < .3 and q["hi"][1] > -.2 and "ramp" not in q]; r = m.rng
    for _ in range(n):
        x, z = r.uniform(x0, x1), r.uniform(z0, z1)
        # The wrack lies at yard level. Keep its roots clear of the drop into the duct.
        edge = min(x - s.x0, s.x1 - x, z - s.z0, s.z1 - z)
        for a, b, c, d, *_ in s.cuts: edge = min(edge, max(a - x, x - b, c - z, z - d))
        if edge < .5 or any(a[0] - .4 < x < b[0] + .4 and a[2] - .4 < z < b[2] + .4 for a, b in solid) or any(q["lo"][0] - .3 < x < q["hi"][0] + .3 and q["lo"][2] - .3 < z < q["hi"][2] + .3 for q in s.rooms): continue
        if r.uniform() < stones: m.rubble(x, z, .7, 5, 0, (.06, .22))
        else: m.litter(x, z, min(r.uniform(.35, .9), edge), 5, .004, "wrack", size=r.uniform(1.0, 1.9), yaw=r.uniform(0, 180), squeeze=r.uniform(.3, 1))


def extras(s, m):
    from pieces import lying; lying(m, [(-19.2, -16.1), (-21, -16.0), (-23, -16.6), (-25.2, -16.2), (-26.6, -17.1), (-27.4, -16.3), (-26.6, -15.7)])      # paid out from the winch (pieces.py needs this module, so not at the top)
    tower_room(m); store_walls(m); duct(m); settle(m, s); shelters(m, s); pipe_piles(m, s); gatehouse(m); toll_house(m); refuge(m); along_the_wall(m); left_behind(m)
    track(m, [(-22, 29.6), (-17, 24), (-11.5, 18)], 1.7, .26); track(m, [(-20.4, 29.5), (-20.6, 23.8)], 2.6, .3); track(m, [(49.6, 29.4), (49.2, 19.4)], 2.6, .3, .05, "sand"); track(m, [(59, 9.8), (52, 7.4), (44.2, 7.6)], 2.4, .5); track(m, [(42, 18), (34, 15.4), (28.8, 17.6), (22, 29)], .7, .12, .02); track(m, [(-42, 15.4), (-34, 17.4), (-26, 22), (-24.4, 29.4)], 2.6, .3, .04)
    for w in s.walls:
        if w["name"] == "toll_wall" and w["at"] != 14.4: D.pilasters(m, w, 6.0, .12, .8, (1,) if w["at"] in (20, 8) and w["axis"] == ("z" if w["at"] == 20 else "x") else (-1,), 2.4)
    # the toll house: a beam along the rim, cowls and a rail for the lamps on top
    for z in (-1.2, 7.2): m.prism([(-6.7, 4.5), (8, 4.5), (8, 3.9), (-6.7, 3.9)], "z", z - .4, z + .4, style="clean")
    cowl(m, 12, 1, 5.2); cowl(m, 17, 5, 5.2); cowl(m, -30, 9.6, 6.9, .7, 1.3)
    m.heap(3, 5, 5, 2.4, .1, 5.2, "silt", 10)
    D.junction(m, -5.29, 1.5, -1.2, E, .4, .6)
    for x, y, z, yaw in ((20.3, 1.5, 2.6, E), (9.6, 1.5, -2.3, N), (13.4, 1.5, 8.3, S), (-5.0, 1.5, -17, S), (8.3, 1.5, -17, S), (14.1, 1.5, 4, W)): D.junction(m, x, y, z, yaw)
    for k, y in enumerate((3.3, 3.45)): D.conduit(m, [(-59, y, -19.94), (-48.6, y, -19.94)], .04); D.conduit(m, [(-36.4, y, -19.94), (-9.4, y, -19.94)], .04); D.conduit(m, [(9.4, y, -19.94), (26.4, y, -19.94)], .04)
    for x, z in ((14.8, -1.6), (19.6, 7.6)): D.conduit(m, [(x, 4.45, z), (x, .2, z)], .05, 2)
    # gratings where the drain takes the road's water, flaps in the wall
    for x in (-50, -26, -17.4, 16.8, 54):
        m.lathe((x, 2.2, -19.98), "z", [(-.02, 0), (-.02, .52), (.06, .52), (.06, .4), (.1, .36), (.1, 0)], 18)
    for x in (-46, -29, -16, 16, 29, 40): bed(m, x, -9.6, 3.4, .5, .18, -1.6, "silt")
    for x, z, rx, rz, h, a in ((-19, -17, 5, 1.8, .25, 0), (-54, -17.4, 4, 1.8, .3, 0), (17, -17.6, 3, 1.6, .22, 0), (54, -17.8, 5, 1.6, .3, 0), (-42, -16, 4, 2, .2, 0), (30.4, -17.6, 2.2, 1.1, .2, 0), (-5.6, 3, 1.2, 5, .16, 0), (6.6, 4, 1.1, 4, .14, 0), (-36, 27, 9, 2.4, .35, 0), (-50, 25, 8, 3, .35, 10), (34, 27, 10, 2.4, .35, 0), (50, 25, 7, 3, .3, -10), (-30, 8.6, 5, 4, .22, 0), (20.8, 12, 2, 4, .2, 0), (14, -3.6, 4, 1, .18, 0), (43, -23.6, 5, 1.4, .4, 0), (-28, -24, 9, 1.4, .35, 0), (24, -24, 9, 1.4, .35, 0), (-9, 15, 5, 2, .15, 40), (12, 14, 4, 2, .15, -50), (-15, 26, 3, 5, .2, 0), (46, 11, 6, 2, .2, 0), (-24, 1, 6, 2.4, .2, 0), (-52, 8, 5, 4, .3, 0), (55, 10, 3, 5, .28, 0)):
        m.heap(x, z, rx, rz, h, 0, "silt" if abs(x) < 34 or z < 20 else "sand", a)
    m.rubble(43.6, -15.6, 5, 60); m.rubble(43.6, -23.8, 3.4, 26); m.rubble(24, 0, 2.4, 14)
    for x, z, rx, rz, a in ((-46, 22, 12, 6, 8), (-22, 25, 7, 4, -20), (-50, 4, 7, 6, 0), (44, 25, 13, 4, 4), (55, 16, 4, 9, 0), (30, 20, 8, 4, 25), (2, 27, 6, 3, 0)): m.heap(x, z, rx, rz, .16, 0, "sand", a, 24, 5)
    strewn(s, m, -59, 59, -6, 29, 190); strewn(s, m, -59, 59, -18.5, -11, 30)
    fewer(m)
