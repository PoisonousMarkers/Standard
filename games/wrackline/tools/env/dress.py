"""The looks of each kind of piece: `dress(site)` draws a whole Site into a Mesh. A site adds its own on top.

LOOKS maps a solid's name to a function (mesh, lo, hi, solid). A name that isn't there becomes a plain chamfered block of
its kind. Everything drawn here stays inside its solid, or sticks out no more than 0.15 m below 2.5 m.
"""
import math
import numpy as np
import seams
import castings
from kit import CHUNK, Mesh, at_random, unit

LOOKS = {}
def look(*names):
    def put(f):
        for n in names: LOOKS[n] = f
        return f
    return put


# --- Loose pieces of concrete -----------------------------------------------------------------------------------------
def segments(a, b, step=2.0):
    n = max(1, round((b - a) / step))
    return [(a + (b - a) * i / n, a + (b - a) * (i + 1) / n) for i in range(n)]


@look("block_low", "block_high", "gallery_screen")
def block(m, lo, hi, q, weed=True):
    """A cast barrier: pieces of 2 m side by side, a foot that steps out, a flat groove under the top."""
    ax = 0 if hi[0] - lo[0] >= hi[2] - lo[2] else 2
    cr = 2 - ax; h = hi[1] - lo[1]
    for a, b in segments(lo[ax], hi[ax]):
        p, r = np.array(lo, float), np.array(hi, float); p[ax], r[ax] = a + .006, b - .006
        foot = p.copy(), r.copy(); foot[1][1] = lo[1] + .28
        body = p.copy(), r.copy(); body[0][1] = lo[1] + .20; body[0][cr] += .07; body[1][cr] -= .07; body[1][1] = hi[1] - .16
        cap = p.copy(), r.copy(); cap[0][1] = hi[1] - .20
        m.box(*foot, .06, base=lo[1]); m.box(*body, .03, base=lo[1], skip="bt"); m.box(*cap, .07, base=lo[1], skip="")
        for e in (.28, .72): c = np.array(lo, float); c[ax] = (a + b) / 2 + (e - .5) * (b - a); c[1] = hi[1]; c[cr] = (lo[cr] + hi[cr]) / 2; eye(m, c, ax)
        centre = (p + r) / 2; centre[ax] = (a + b) / 2; centre[1] = lo[1]
        m.push(*centre, 90 if ax == 2 else 0)
        castings.ties(m, b - a, h, (hi[cr] - lo[cr]) / 2 - .07)
        m.pop()
    if weed: fringe(m, lo, hi)


def eye(m, c, ax=0, r=.055):
    """A lifting eye: a bent bar that comes out of a dark pocket in the concrete, and the rust under it."""
    t = np.eye(3)[ax]; u = np.eye(3)[2 - ax]; c = np.asarray(c, float); q = [c + t * a + u * b + (0, .003, 0) for a, b in ((-r * 1.7, -.045), (r * 1.7, -.045), (r * 1.7, .045), (-r * 1.7, .045))]; m.face(q, (0, 1, 0), "seal", near=True)
    m.tube([c - t * r + (0, -.02, 0), c - t * r * .8 + (0, r * .8, 0), c + (0, r * 1.25, 0), c + t * r * .8 + (0, r * .8, 0), c + t * r + (0, -.02, 0)], .011, 4, "steel", True)


def drip(m, lo, hi, y, inset=.09, w=.018):
    """The groove under the edge of a slab that keeps the water off the wall."""
    a, b = lo[0] + inset, hi[0] - inset; c, d = lo[2] + inset, hi[2] - inset
    for x0, x1, z0, z1 in ((a, b, c, c + w), (a, b, d - w, d), (a, a + w, c + w, d - w), (b - w, b, c + w, d - w)): m.face([(x0, y - .002, z0), (x1, y - .002, z0), (x1, y - .002, z1), (x0, y - .002, z1)], (0, -1, 0), "seal", near=True)


def fringe(m, lo, hi, high=.4, density=3.0):
    y = lo[1]
    for a, b, o in (((lo[0], lo[2]), (hi[0], lo[2]), (0, -1)), ((lo[0], hi[2]), (hi[0], hi[2]), (0, 1)), ((lo[0], lo[2]), (lo[0], hi[2]), (-1, 0)), ((hi[0], lo[2]), (hi[0], hi[2]), (1, 0))): m.weed(a, b, o, y, high, density)


@look("pad", "step")
def pad(m, lo, hi, q):
    m.box(lo, hi, .08)
    if hi[0] - lo[0] > 1.8 and hi[2] - lo[2] > 1.8: m.box((lo[0] + .3, hi[1] - .005, lo[2] + .3), (hi[0] - .3, hi[1] + .015, hi[2] - .3), .015, "floor")
    fringe(m, lo, hi)


@look("canopy_wall")
def canopy_wall(m, lo, hi, q):
    castings.shelter(m, lo, hi)
    ax = 0 if hi[0] - lo[0] > hi[2] - lo[2] else 2
    for a, b in segments(lo[ax], hi[ax], 3.0):
        p, r = np.array(lo, float), np.array(hi, float); p[ax], r[ax] = a + .005, b - .005
        m.box(p, r, .05, skip="bt")
    fringe(m, lo, hi)


@look("canopy_slab")
def canopy_slab(m, lo, hi, q):
    m.box(lo, hi, .14, style="clean", skip=""); drip(m, lo + (.14, 0, .14), hi - (.14, 0, .14), lo[1])
    x, z = (lo[0] + hi[0]) / 2, (lo[2] + hi[2]) / 2
    m.box((lo[0] + .5, lo[1] - .12, z - .15), (hi[0] - .5, lo[1] + .01, z + .15), .05, style="clean", skip="t")
    m.heap(x, z, (hi[0] - lo[0]) * .3, (hi[2] - lo[2]) * .22, .06, hi[1], "silt", 20)


@look("fallen_slab")
def fallen_slab(m, lo, hi, q):
    """A piece of roof that came down: broken all round, bars sticking out."""
    lo, hi = np.array(lo, float), np.array(hi, float); n = 14; c = (lo + hi) / 2; pts = []
    for i in range(n):
        a = i * math.tau / n + m.rng.uniform(-.12, .12); d = np.array([math.cos(a), math.sin(a)]); k = min((hi[0] - lo[0]) / 2 / max(abs(d[0]), 1e-3), (hi[2] - lo[2]) / 2 / max(abs(d[1]), 1e-3)) * m.rng.uniform(.88, 1.0)
        pts.append((c[0] + d[0] * k, c[2] + d[1] * k))
    top, low = hi[1], lo[1]
    for i in range(n):
        a, b = pts[i], pts[(i + 1) % n]; o = (a[0] + b[0] - 2 * c[0], 0, a[1] + b[1] - 2 * c[2]); k = .93
        ia, ib = [(c[0] + (p[0] - c[0]) * k, c[2] + (p[1] - c[2]) * k) for p in (a, b)]
        m.face([(a[0], low, a[1]), (b[0], low, b[1]), (b[0], top - .15, b[1]), (a[0], top - .15, a[1])], o, base=low, style="block")
        m.face([(a[0], top - .15, a[1]), (b[0], top - .15, b[1]), (ib[0], top, ib[1]), (ia[0], top, ia[1])], (o[0], 2, o[2]), style="clean")
        m.face([(ia[0], top, ia[1]), (ib[0], top, ib[1]), (c[0], top, c[2])], (0, 1, 0), "floor")
        if i % 3 == 0: m.rebar((a[0] + b[0]) / 2, top - .3, (a[1] + b[1]) / 2, 3, ("x" if abs(o[2]) > abs(o[0]) else "z", .5), (o[0], .3, o[2]), .4)
    m.rubble(c[0], c[2], max(hi[0] - lo[0], hi[2] - lo[2]) * .8, 26, low)


# --- Cable ------------------------------------------------------------------------------------------------------------
@look("cable_drum")
def drum(m, lo, hi, q, full=.86):
    """A drum of sea cable on its stand: two steel rims with spokes, cable wound between."""
    ax = q["axis"]; c = [(a + b) / 2 for a, b in zip(lo, hi)]; r, w = (hi[1] - lo[1]) / 2, ((hi[0] - lo[0]) if ax == "x" else (hi[2] - lo[2])) / 2
    P = (lambda a, u, v: (c[0] + a, c[1] + v, c[2] + u)) if ax == "x" else (lambda a, u, v: (c[0] + u, c[1] + v, c[2] + a))
    n = 5; ropes = [(-w + .13, r * full - .1)]                # rounds of cable, seen as ribs
    for i in range(n):
        a0 = -w + .13 + (2 * w - .26) * i / n; d = (2 * w - .26) / n
        ropes += [(a0 + d * .2, r * full), (a0 + d * .8, r * full), (a0 + d, r * full - .05)]
    m.lathe(c, ax, ropes, 22, "cable")
    for sg in (-1, 1):
        a, b = sorted((sg * w, sg * (w - .13)))
        m.lathe(c, ax, [(a, r - .16), (a, r), (b, r), (b, r - .16), (a, r - .16)], 26, "steel")
        inner = sg * (w - .11); m.lathe(c, ax, [(inner - .01, .0), (inner - .01, r * .95), (inner + .01, r * .95), (inner + .01, 0)], 22, "seal")
        a, b = sorted((sg * (w + .02), sg * (w - .13))); m.lathe(c, ax, [(a, 0), (a, .2), (b, .2), (b, 0)], 12, "steel")
        for k in range(6):
            t = k * math.tau / 6 + .26; u, v = math.cos(t), math.sin(t); s, e = .16, r - .1; h = .055
            m.tube([P(sg * (w - .06), u * s, v * s), P(sg * (w - .06), u * e, v * e)], h, 4, "steel")
    for sg in (-1, 1):                                       # chocks
        u = sg * r * .62; a = P(-w, u - .22, -r); b = P(w, u + .22, -r + .34); m.box(np.minimum(a, b), np.maximum(a, b), .1, base=lo[1])
    fringe(m, (lo[0], lo[1], lo[2]), (hi[0], hi[1], hi[2]), .3, 2.0)


@look("cable_rack")
def rack(m, lo, hi, q):
    """Steel uprights with arms, and lengths of cable lying on them. You can see and shoot through."""
    along = q["along"]; L = (hi[2] - lo[2]) if along == "z" else (hi[0] - lo[0]); c = [(a + b) / 2 for a, b in zip(lo, hi)]
    m.push(c[0], lo[1], c[2], 0 if along == "z" else 90); H = hi[1] - lo[1]; W = .5
    n = max(2, round(L / 2) + 1); zs = np.linspace(-L / 2 + .08, L / 2 - .08, n)
    levels = [.42, .92, 1.42, 1.92]
    for z in zs:
        for x in (-W + .05, W - .05): m.box((x - .05, 0, z - .05), (x + .05, H, z + .05), .012, "steel")
        m.box((-W, H - .08, z - .04), (W, H, z + .04), .01, "steel", skip="")
        for y in levels: m.box((-W + .1, y - .06, z - .035), (W - .1, y, z + .035), .01, "steel", skip="we", near=True)
        m.box((-W - .06, 0, z - .1), (W + .06, .06, z + .1), .02, "steel")
    for y in levels:
        x = -W + .16
        while x < W - .12:
            r = float(m.rng.choice([.05, .065, .08])); sag = m.rng.uniform(.0, .03)
            if m.rng.uniform() < .82:
                e0, e1 = -L / 2 + m.rng.uniform(-.0, .25), L / 2 - m.rng.uniform(-.0, .25)
                m.tube([(x + r, y + r, e0), (x + r + m.rng.uniform(-.01, .01), y + r - sag, 0), (x + r, y + r, e1)], r, 6, "cable")
            x += 2 * r + .015
    m.pop(); fringe(m, lo, hi, .3, 1.5)


@look("sea_cable")
def sea_cable(m, lo, hi, q):
    """A cable as thick as a leg, lying where it was laid."""
    ax = 0 if hi[0] - lo[0] > hi[2] - lo[2] else 2; r = (hi[1] - lo[1]) / 2; cr = 2 - ax; n = max(2, int((hi[ax] - lo[ax]) / 1.5)); ph = m.rng.uniform(0, 6); path = []
    for i in range(n + 1):
        p = np.zeros(3); f = i / n; p[ax] = lo[ax] + (hi[ax] - lo[ax]) * f; p[1] = lo[1] + r + .02 * math.sin(f * 17 + ph); p[cr] = (lo[cr] + hi[cr]) / 2 + .03 * math.sin(f * 11 + ph); path.append(p)
    for i in range(0, n, 8): m.tube(path[i:i + 9], r * .97, 12, "cable")
    for i in range(2, n, 6): m.tube([path[i] - np.eye(3)[ax] * .09, path[i] + np.eye(3)[ax] * .09], r * 1.05, 12, "steel")


# --- Steel ------------------------------------------------------------------------------------------------------------
@look("walkway")
def walkway(m, lo, hi, q):
    """A deck: a thin steel plate on two beams with cross pieces."""
    lo, hi = np.array(lo, float), np.array(hi, float); ax = 0 if hi[0] - lo[0] > hi[2] - lo[2] else 2; cr = 2 - ax
    for a, b in segments(lo[ax], hi[ax], 4.0):
        p, r = lo.copy(), hi.copy(); p[ax], r[ax] = a + .004, b - .004; p[1] = hi[1] - .08; m.box(p, r, .015, "steel", skip="")
        for e in (lo[cr] + .02, hi[cr] - .14):
            p, r = lo.copy(), hi.copy(); p[ax], r[ax] = a, b; p[cr], r[cr] = e, e + .12; p[1] = lo[1] - .08; r[1] = hi[1] - .08; m.box(p, r, .02, "steel", skip="t")
        for k in (.25, .75):
            p, r = lo.copy(), hi.copy(); c = a + (b - a) * k; p[ax], r[ax] = c - .05, c + .05; p[cr] += .12; r[cr] -= .12; r[1] = hi[1] - .08; m.box(p, r, .01, "steel", skip="t", near=True)


@look("walk_rail")
def walk_rail(m, lo, hi, q):
    ax = 0 if hi[0] - lo[0] > hi[2] - lo[2] else 2; c = (lo[2 - ax] + hi[2 - ax]) / 2
    P = (lambda a, y: (a, y, c)) if ax == 0 else (lambda a, y: (c, y, a))
    for y, r in ((hi[1] - .04, .04), (lo[1] + .55, .025)): m.tube([P(lo[ax], y), P(hi[ax], y)], r, 6, "steel")
    n = max(1, round((hi[ax] - lo[ax]) / 2))
    for i in range(n + 1):
        a = lo[ax] + .04 + (hi[ax] - lo[ax] - .08) * i / n; m.tube([P(a, lo[1]), P(a, hi[1] - .04)], .035, 6, "steel")
    p, r = np.array(lo, float), np.array(hi, float); r[1] = lo[1] + .14; p[2 - ax], r[2 - ax] = c - .01, c + .01; m.box(p, r, .003, "steel", skip="", near=True)


@look("walkway_post", "hall_pier", "portal_leg")
def pier(m, lo, hi, q):
    """A pier with cut corners, a foot and joints every 4 m."""
    y = lo[1]; k = min(.22, .28 * min(hi[0] - lo[0], hi[2] - lo[2]))
    out = [(lo[0] + k, lo[2]), (hi[0] - k, lo[2]), (hi[0], lo[2] + k), (hi[0], hi[2] - k), (hi[0] - k, hi[2]), (lo[0] + k, hi[2]), (lo[0], hi[2] - k), (lo[0], lo[2] + k)]
    c = ((lo[0] + hi[0]) / 2, (lo[2] + hi[2]) / 2)
    while y < hi[1] - .01:
        t = min(y + 4, hi[1])
        if hi[1] - t < 1: t = hi[1]
        for i in range(8):
            a, b = out[i], out[(i + 1) % 8]; n = (a[0] + b[0] - 2 * c[0], 0, a[1] + b[1] - 2 * c[1])
            m.face([(a[0], y + .02, a[1]), (b[0], y + .02, b[1]), (b[0], t - .02, b[1]), (a[0], t - .02, a[1])], n, base=lo[1])
            j = lambda p: (c[0] + (p[0] - c[0]) * .96, c[1] + (p[1] - c[1]) * .96)
            if t < hi[1]:
                ja, jb = j(a), j(b); m.face([(a[0], t - .02, a[1]), (b[0], t - .02, b[1]), (jb[0], t, jb[1]), (ja[0], t, ja[1])], (n[0], 1, n[2]), base=lo[1], style="clean")
                m.face([(ja[0], t, ja[1]), (jb[0], t, jb[1]), (b[0], t + .02, b[1]), (a[0], t + .02, a[1])], (n[0], -1, n[2]), base=lo[1], style="clean")
        y = t
    m.face([(p[0], hi[1], p[1]) for p in out], (0, 1, 0))
    fringe(m, lo, hi, .5, 3)


def portal(m, axis, at, depth, u0, u1, top, beam=1.0, haunch=1.6, base=0.0, leg=None, foot=2.6):
    """A frame across a hall: a beam under `top` with 45 degree corners. `axis` is the way it spans. leg: how far its legs
    come in from the walls (one number, or two), drawn from `foot` up: no lower than 2.6 where no solid stands."""
    a, b = at - depth / 2, at + depth / 2; kw = dict(base=base, style="wall"); put = "z" if axis == "x" else "x"
    m.prism([(u0, top - beam), (u1, top - beam), (u1, top), (u0, top)], put, a, b, caps=True, **kw)
    legs = leg if isinstance(leg, tuple) else (leg or 0, leg or 0)
    for (u, d), w in zip(((u0, 1), (u1, -1)), legs):
        m.prism([(u, top - beam), (u + d * (w + haunch), top - beam), (u + d * w, top - beam - haunch), (u, top - beam - haunch)] if w else [(u, top - beam), (u + d * haunch, top - beam), (u, top - beam - haunch)], put, a, b, **kw)
        if w and foot < top - beam - haunch - .01: m.prism([(u, foot), (u + d * w, foot), (u + d * w, top - beam - haunch), (u, top - beam - haunch)], put, a, b, **kw)


@look("portal_beam")
def portal_beam(m, lo, hi, q):
    ax = "x" if hi[0] - lo[0] > hi[2] - lo[2] else "z"; i = 0 if ax == "x" else 2
    portal(m, ax, (lo[2 - i] + hi[2 - i]) / 2, hi[2 - i] - lo[2 - i], lo[i], hi[i], hi[1], hi[1] - lo[1], 1.8, leg=q.get("leg"), foot=q.get("foot", 99))


# --- Walls and roofs --------------------------------------------------------------------------------------------------
def pilasters(m, w, step=8.0, out=.14, wide=1.1, sides=(-1, 1), start=4.0, head=True):
    """Flat piers on a wall between its openings."""
    P = "z" if w["axis"] == "x" else "x"
    for u in np.arange(w["a0"] + start, w["a1"] - 1, step):
        if any(h[0] - wide / 2 - .35 < u < h[1] + wide / 2 + .35 for h in w["holes"]): continue
        for sd in sides:
            f = w["at"] + sd * w["t"] / 2; k = .12; y0, y1 = w["y0"], w["y1"]; g = f + sd * out
            put = (lambda a, y, c: (a, y, c)) if w["axis"] == "x" else (lambda a, y, c: (c, y, a))
            for a0, a1, c0, c1, n in ((u - wide / 2 + k, u + wide / 2 - k, g, g, (0, sd)), (u - wide / 2, u - wide / 2 + k, f, g, (-1, sd)), (u + wide / 2 - k, u + wide / 2, g, f, (1, sd))):
                m.face([put(a0, y0, c0), put(a1, y0, c1), put(a1, y1, c1), put(a0, y1, c0)], put(n[0], 0, n[1]), base=w["base"])
            m.face([put(u - wide / 2, y1, f), put(u - wide / 2 + k, y1, g), put(u + wide / 2 - k, y1, g), put(u + wide / 2, y1, f)], (0, 1, 0))


def coping(m, w, out=.1, high=.35):
    """A thicker rim along the top of a wall: stones of 2 m where you can see them, longer ones high up."""
    m.coped.add(id(w)); step = 2.0 if w["y1"] < 6 else 8.0
    lo, hi = np.zeros(3), np.zeros(3); i = 0 if w["axis"] == "x" else 2
    for a, b in segments(w["a0"] - out, w["a1"] + out, step):
        lo[i], hi[i] = a + .005, b - .005; lo[2 - i], hi[2 - i] = w["at"] - w["t"] / 2 - out, w["at"] + w["t"] / 2 + out; lo[1], hi[1] = w["y1"] - high, w["y1"] + .02
        m.box(lo.copy(), hi.copy(), .08, style="clean", skip="")


def draw_wall(m, w, **k):
    small = w["y1"] - w["y0"] < 4
    hull = w["kind"] == "hull"
    k = dict(dict(bay=4.0 if not small else 2.0, frame="steel" if not hull else None, mat="hull" if hull else "concrete"), **k)
    m.wall(w["axis"], w["at"], w["t"], w["a0"], w["a1"], w["y0"], w["y1"], w["holes"], base=w["base"], **k)
    foot_ = not hull and not small and w["t"] >= .4
    for sd in (-1, 1):                                       # weed along the foot, not in the doors
        c = w["at"] + sd * (w["t"] / 2 + .01); stops = [w["a0"], *[e for h in w["holes"] if h[2] < w["y0"] + .1 for e in h[:2]], w["a1"]]
        for a, b in zip(stops[::2], stops[1::2]):
            p, q = ((a, c), (b, c)) if w["axis"] == "x" else ((c, a), (c, b)); m.weed(p, q, (0, sd) if w["axis"] == "x" else (sd, 0), w["base"], .55, 3.5)
        if foot_ and abs(w["base"] - w["y0"]) < .01:         # the kicker the formwork stood on
            f = w["at"] + sd * w["t"] / 2; y = w["y0"]; X = (lambda u, v, c: (u, v, c)) if w["axis"] == "x" else (lambda u, v, c: (c, v, u)); n = X(0, 0, sd)
            for a, b in zip(stops[::2], stops[1::2]):
                if b - a < .4: continue
                for c, d in segments(a, b, 6.0): m.face([X(c, y, f + sd * .035), X(d, y, f + sd * .035), X(d, y + .11, f + sd * .035), X(c, y + .11, f + sd * .035)], n, base=y); m.face([X(c, y + .11, f + sd * .035), X(d, y + .11, f + sd * .035), X(d, y + .30, f - sd * .002), X(c, y + .30, f - sd * .002)], np.add(n, (0, .3, 0)), base=y - .25)
                for u, d in ((a, -1), (b, 1)): m.face([X(u, y, f - sd * .01), X(u, y, f + sd * .035), X(u, y + .11, f + sd * .035), X(u, y + .30, f - sd * .002)], X(d, 0, 0), base=y)
        if w["kind"] == "concrete" and w["y1"] - w["y0"] >= 2.8:      # here and there the skin is gone, and the bars show
            g = at_random(w["at"], w["a0"], w["y0"], sd); f = w["at"] + sd * w["t"] / 2
            for _ in range(g.poisson((w["a1"] - w["a0"]) / 11)):
                u, v, r = g.uniform(w["a0"] + .6, w["a1"] - .6), w["y0"] + g.uniform(.7, 3.3), g.uniform(.12, .38)
                if any(h[0] - r - .4 < u < h[1] + r + .4 and v < h[3] + r + .4 for h in w["holes"]) or v + r > w["y1"] - .3: continue
                m.spall((u, v, f) if w["axis"] == "x" else (f, v, u), (0, 0, sd) if w["axis"] == "x" else (sd, 0, 0), r, 2 if r > .2 else 1)


@look("hall_roof", "switch_roof", "alcove_roof", "bay_roof", "cabin_roof", "roof")
def roof(m, lo, hi, q):
    """A slab with a kerb and rolled gravel on top, joints below every 4 m with the dark behind them."""
    lo, hi = np.array(lo, float), np.array(hi, float); c = .1; w = hi - lo
    if min(w[0], w[2]) > 2.4 and w[1] >= .24:
        m.box(lo, hi, c, style="clean", skip="b"); k = .28; y = hi[1] + .006; m.face([(lo[0] + k, y, lo[2] + k), (hi[0] - k, y, lo[2] + k), (hi[0] - k, y, hi[2] - k), (lo[0] + k, y, hi[2] - k)], (0, 1, 0), "top"); outlets(m, lo + k, hi - k, y)
    else: m.box(lo, hi, c if w[1] > .3 else .05, style="clean", skip="b")
    b = .012; deep = min(.16, w[1] * .5); m.face([(lo[0] + b, lo[1] + deep, lo[2] + b), (hi[0] - b, lo[1] + deep, lo[2] + b), (hi[0] - b, lo[1] + deep, hi[2] - b), (lo[0] + b, lo[1] + deep, hi[2] - b)], (0, -1, 0), "seal")
    for i, (x0, x1) in enumerate(segments(lo[0], hi[0], 4)):
        for j, (z0, z1) in enumerate(segments(lo[2], hi[2], 4)):
            g = .03
            m.face([(x0 + g, lo[1], z0 + g), (x1 - g, lo[1], z0 + g), (x1 - g, lo[1], z1 - g), (x0 + g, lo[1], z1 - g)], (0, -1, 0))
            o, n = [(x0, z0), (x1, z0), (x1, z1), (x0, z1)], [(x0 + g, z0 + g), (x1 - g, z0 + g), (x1 - g, z1 - g), (x0 + g, z1 - g)]
            for e in range(4): f = (e + 1) % 4; m.face([(o[e][0], lo[1] + g, o[e][1]), (o[f][0], lo[1] + g, o[f][1]), (n[f][0], lo[1], n[f][1]), (n[e][0], lo[1], n[e][1])], (0, -1, 0))


def outlets(m, lo, hi, y):
    """Where the water leaves a roof: a grate in a dark, stained hollow, one for about 90 m2."""
    w, d = hi[0] - lo[0], hi[2] - lo[2]; g = at_random(*(m.stack[-1][1] + lo), w, d)
    for _ in range(max(1, round(w * d / 90)) if w * d > 25 else 0):
        x, z = lo[0] + g.uniform(.12, .88) * w, lo[2] + g.uniform(.12, .88) * d
        m.lathe((x, y, z), "y", [(.0, .17), (.025, .15), (.025, .11), (.004, .10)], 12, "steel"); m.lathe((x, y, z), "y", [(.006, .11), (.006, 0)], 12, "seal")


def broken_edge(m, x0, x1, y0, y1, z, out, reach=1.2, axis="x"):
    """What is left where a roof broke off along x at z (or along z at x=z for axis z): a jagged lip and bent bars."""
    n = max(3, int(abs(x1 - x0) / .9)); us = np.linspace(x0, x1, n + 1); us[1:-1] += m.rng.uniform(-.25, .25, n - 1); top = m.rng.uniform(.0, reach, n + 1); low = top * m.rng.uniform(.2, .7, n + 1); P = (lambda u, y, d: (u, y, z + out * d)) if axis == "x" else (lambda u, y, d: (z + out * d, y, u)); N = (lambda y, d: (0, y, d * out)) if axis == "x" else (lambda y, d: (d * out, y, 0))
    for i in range(n):
        a, b = us[i], us[i + 1]
        m.face([P(a, y1, -.02), P(b, y1, -.02), P(b, y1, top[i + 1]), P(a, y1, top[i])], (0, 1, 0), "floor")
        m.face([P(a, y0, -.02), P(b, y0, -.02), P(b, y0, low[i + 1]), P(a, y0, low[i])], (0, -1, 0))
        m.face([P(a, y0, low[i]), P(b, y0, low[i + 1]), P(b, y1, top[i + 1])], N(-.3, 1), style="clean"); m.face([P(a, y0, low[i]), P(b, y1, top[i + 1]), P(a, y1, top[i])], N(-.3, 1), style="clean")
    for u in us[1:-1:2]: p = P(u, (y0 + y1) / 2, .3); m.rebar(*p, 3, ("x" if axis == "x" else "z", .7), N(-.25, 1), 1.0)


# --- Lamps, pipes and boxes -------------------------------------------------------------------------------------------
def lamp(m, l):
    x, y, z = l["at"]
    if l["mount"] == "none": return
    if l["mount"] == "ceiling":                              # `at` is the lamp; the slab is just above
        m.box((x - .7, y, z - .1), (x + .7, y + .12, z + .1), .03, "steel", skip="t"); m.box((x - .62, y - .035, z - .06), (x + .62, y + .005, z + .06), .015, "lamp", skip="t")
        return
    m.push(x, y, z, l["yaw"]); m.box((-.13, -.24, .0), (.13, .24, .12), .03, "steel", skip="s"); m.box((-.075, -.17, -.05), (.075, .17, .01), .02, "lamp", skip="s")
    for k in (-.09, .09): m.tube([(-.1, k, 0), (-.1, k, -.07), (.1, k, -.07), (.1, k, 0)], .009, 4, "steel", True)
    m.pop()


def conduit(m, path, r=.035, clips=2.0):
    """A pipe on a wall, with clips."""
    m.tube(path, r, 6, "steel")
    for a, b in zip(path, path[1:]):
        a, b = np.array(a, float), np.array(b, float); L = np.linalg.norm(b - a)
        for i in range(1, int(L / clips) + 1): c = a + (b - a) * (i / (int(L / clips) + 1)); d = (b - a) / L * .03; m.tube([c - d, c + d], r * 1.5, 6, "steel", True)


def junction(m, x, y, z, yaw=0, w=.5, h=.7, d=.14):
    """A sealed box on a wall, looking along `yaw`."""
    m.push(x, y, z, yaw); m.box((-w / 2, -h / 2, -d), (w / 2, h / 2, 0), .03, "steel", skip="s", near=True); m.box((-w / 2 + .06, -h / 2 + .06, -d - .012), (w / 2 - .06, h / 2 - .06, -d + .01), .01, "steel", near=True); m.box((w / 2 - .11, -.05, -d - .04), (w / 2 - .08, .05, -d), .005, "seal", near=True); m.pop()


# --- The ground ---------------------------------------------------------------------------------------------------------
def soft_floor(m, x0, x1, z0, z1, y, mat, ends, wide=.5):
    """Level ground whose puddles end before the sides named in `ends` ("-x", "+x", "-z", "+z"), where another ground begins: the rim
    leans as far as water still lies (mesh.frag.hlsl), which nobody sees otherwise."""
    cut = lambda a, b, lo, hi: [a] + [a + min(wide, (b - a) * .4)] * lo + [b - min(wide, (b - a) * .4)] * hi + [b]
    X, Z = cut(x0, x1, "-x" in ends, "+x" in ends), cut(z0, z1, "-z" in ends, "+z" in ends); P, N, k = [], [], len(Z)
    for x in X:
        for z in Z: P.append((x, y, z)); N.append(unit(((x == x1 and "+x" in ends) * .21 - (x == x0 and "-x" in ends) * .21, .978, (z == z1 and "+z" in ends) * .21 - (z == z0 and "-z" in ends) * .21)))
    m.sheet(P, [t for i in range(len(X) - 1) for j in range(k - 1) for a in (i * k + j,) for t in ((a, a + 1, a + k + 1), (a, a + k + 1, a + k))], (0, 1, 0), mat, N=N)


HOLDS = ("floor", "silt", "deep", "road")                        # grounds with puddles (soak() in SiteView.cpp)


def ground(m, s, step=4.0):
    """Level ground, trenches with cast walls, covered ducts."""
    xs, zs, level = s.grid()
    def refine(v): return sorted({round(x, 4) for a, b in zip(v, v[1:]) for x in np.linspace(a, b, max(1, math.ceil((b - a) / step - .01)) + 1)} | {e for f in s.floors for e in (f[:2] if v is xs else f[2:4]) if v[0] < e < v[-1]} | {round(e, 4) for c in s.cuts if not c[5] for e in ((c[0] - seams.APRON, c[1] + seams.APRON) if v is xs else (c[2] - seams.APRON, c[3] + seams.APRON)) if v[0] < e < v[-1]})
    dry = [r for r in s.rooms if abs(r["lo"][1]) < .3 and r["hi"][1] > 1.9 and (r["hi"][0] - r["lo"][0]) * (r["hi"][2] - r["lo"][2]) > 14]
    X, Z = (sorted({round(e, 4) for e in v} | {round(r[k][i], 4) for r in dry for k in ("lo", "hi") if v[0] < r[k][i] < v[-1]}) for v, i in ((refine(xs), 0), (refine(zs), 2)))
    X, Z = ([v[0]] + [b for a, b in zip(v, v[1:]) if b - a > .004] for v in (X, Z))
    under = lambda x, z: any(r["lo"][0] - .01 < x < r["hi"][0] + .01 and r["lo"][2] - .01 < z < r["hi"][2] + .01 for r in dry)
    plain_ = lambda x, z: next((f[4] for f in reversed(s.floors) if f[0] < x < f[1] and f[2] < z < f[3]), "silt")
    kind = lambda x, z: (lambda k: "floor_in" if k == "floor" and under(x, z) else k)(plain_(x, z))
    stands = lambda x, z: any(b["lo"][0] <= x <= b["hi"][0] and b["lo"][2] <= z <= b["hi"][2] and b["lo"][1] < .05 and b["hi"][1] > .3 for b in s.solids if "ramp" not in b)
    for x0, x1 in zip(X, X[1:]):
        for z0, z1 in zip(Z, Z[1:]):
            cx, cz = (x0 + x1) / 2, (z0 + z1) / 2; c = level(cx, cz); q = lambda y: [(x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z1)]
            if (c is None or c[1]) and not (hasattr(s, "key") and seams.bare(s, cx, cz, plain_(cx, cz))):
                k = kind(cx, cz); k = "floor" if k in seams.BARE and s.key != "marigold" else k; ends = [e for e, x, z in (("-x", x0 - .01, cz), ("+x", x1 + .01, cz), ("-z", cx, z0 - .01), ("+z", cx, z1 + .01)) if k in HOLDS and s.x0 < x < s.x1 and s.z0 < z < s.z1 and kind(x, z) != k and (level(x, z) or (0, 1))[1]]
                if ends: soft_floor(m, x0, x1, z0, z1, 0, k, ends)
                else: m.face(q(0), (0, 1, 0), k)
            if c is None: continue
            y = c[0]; m.face(q(y), (0, 1, 0), "floor" if getattr(s, "cast_cuts", False) else "silt" if c[1] or y > -2.05 else "deep")
            if c[1]: m.face(q(-.3), (0, -1, 0))
            for (ax, sd) in ((0, -1), (0, 1), (2, -1), (2, 1)):
                e = 1e-3; p = [cx, cz]; p[0 if ax == 0 else 1] = (x0 if sd < 0 else x1) + sd * e if ax == 0 else (z0 if sd < 0 else z1) + sd * e
                # at the border a trench ends in a wall
                o = level(*p) if s.x0 < p[0] < s.x1 and s.z0 < p[1] < s.z1 else None; n = (-sd, 0, 0) if ax == 0 else (0, 0, -sd); p[0 if ax == 0 else 1] += sd * (7e-3 if stands(*p) else -e)      # on the very edge: when settle.py lifts the ground, the top of the side goes with it. Behind the foot of a wall that stands there
                side = lambda ya, yb: m.face([(p[0], ya, z0), (p[0], ya, z1), (p[0], yb, z1), (p[0], yb, z0)] if ax == 0 else [(x0, ya, p[1]), (x1, ya, p[1]), (x1, yb, p[1]), (x0, yb, p[1])], n, base=y, style="block")
                top = -.3 if c[1] else 0
                if o is None: side(y, top)
                else:
                    if o[0] > y + .01: side(y, min(o[0], top))
                    if o[1] and not c[1]: side(-.3, 0)


    for a, b, c, d in seams.lips(s) if hasattr(s, "key") else ():
        for x0, x1 in zip(v := np.linspace(a, b, max(1, math.ceil((b - a) / step)) + 1), v[1:]):
            for z0, z1 in zip(w := np.linspace(c, d, max(1, math.ceil((d - c) / step)) + 1), w[1:]): m.face([(x0, 0, z0), (x1, 0, z0), (x1, 0, z1), (x0, 0, z1)], (0, 1, 0), "floor")
        for p, q, n in (((a, c), (b, c), (0, 0, -1)), ((a, d), (b, d), (0, 0, 1)), ((a, c), (a, d), (-1, 0, 0)), ((b, c), (b, d), (1, 0, 0))):
            m.face([(p[0], -seams.LIP_DEPTH, p[1]), (q[0], -seams.LIP_DEPTH, q[1]), (q[0], 0, q[1]), (p[0], 0, p[1])], n, style="clean")
    for r in dry: wet_edges(m, s, r, plain_, level)


def wet_edges(m, s, r, kind, level):
    """Under a roof the floor is dry, but not where it is open to the yard: there the wet comes in, in tongues."""
    x0, z0, x1, z1 = r["lo"][0], r["lo"][2], r["hi"][0], r["hi"][2]
    solid = [q for q in s.solids if q["kind"] in ("concrete", "hull", "roof", "small") and q["hi"][1] > .9 and q["lo"][1] < .3]
    shut = lambda x, z: any(q["lo"][0] - .02 < x < q["hi"][0] + .02 and q["lo"][2] - .02 < z < q["hi"][2] + .02 for q in solid) or any(o is not r and o["lo"][0] < x < o["hi"][0] and o["lo"][2] < z < o["hi"][2] and o["lo"][1] < .5 for o in s.rooms)
    for a, b, inn in (((x0, z0), (x1, z0), (0, 1)), ((x0, z1), (x1, z1), (0, -1)), ((x0, z0), (x0, z1), (1, 0)), ((x1, z0), (x1, z1), (-1, 0))):
        a, b, inn = np.array(a), np.array(b), np.array(inn); L = np.linalg.norm(b - a); t = (b - a) / L; n = int(L / .2); run = []
        for i in range(n + 2):
            u = (i + .5) * L / n; p = a + t * u; q = p - inn * .3
            if i <= n - 1 and not shut(*q) and kind(*(p + inn * .1)) == "floor": run.append(u); continue
            if len(run) > 3:
                g = at_random(*(a + t * run[0]), *(a + t * run[-1])); u0, u1 = run[0] - .1, run[-1] + .1; w = u1 - u0; k = max(6, int(w / .22)); us = np.linspace(u0, u1, k); ph = g.uniform(0, 6.28, 4); e = np.minimum(us - u0, u1 - us)
                d = (.75 + .35 * np.sin(us * 1.3 + ph[0]) + .28 * np.sin(us * 2.9 + ph[1]) + .16 * np.sin(us * 6.7 + ph[2])) * np.clip(.55 + w * .10, .6, 1.5) * np.clip(.35 + e / .5, 0, 1) + g.uniform(-.12, .12, k); d = np.maximum(d, .05); y = .005
                P = np.array([[*(a + t * v - inn * .02), 0] for v in us] + [[*(a + t * v * 1 + inn * c + t * o), 0] for v, c, o in zip(us, d, g.uniform(-.08, .08, k))]); P = np.c_[P[:, 0], np.full(2 * k, y), P[:, 1]]
                ok = lambda j: level(P[j, 0], P[j, 2]) is None; m.sheet(P, [q for i in range(k - 1) if ok(k + i) and ok(k + i + 1) and ok(i) and ok(i + 1) for q in ((i, i + 1, k + i + 1), (i, k + i + 1, k + i))], (0, 1, 0), "floor", N=[(0, 1, 0)] * k + [unit((inn[0] * .21, .978, inn[1] * .21))] * k)
            run = []


@look("ramp")
def ramp(m, lo, hi, q):
    ax, a, b = q["ramp"]
    o = [(lo[2 if ax == "z" else 0], lo[1]), (hi[2 if ax == "z" else 0], lo[1]), (hi[2 if ax == "z" else 0], b), (lo[2 if ax == "z" else 0], a)]
    m.prism(o, "x" if ax == "z" else "z", lo[0 if ax == "z" else 2], hi[0 if ax == "z" else 2], base=min(a, b), style="block")


@look("slab")
def slab(m, lo, hi, q):
    """A bridge plate, level with the ground."""
    m.box(lo, hi, .05, style="clean", skip="")


def plain(m, lo, hi, q):
    k = q["kind"]
    if k in ("walk",): return walkway(m, lo, hi, q)
    if k == "thin": return m.box(lo, hi, .02, "steel")
    if k == "hull": return m.box(lo, hi, .04, "hull", style="clean", skip="")
    if k == "roof": return roof(m, lo, hi, q)
    m.box(lo, hi, .06); fringe(m, lo, hi)


def hearts(m, s, deep=.30):
    """The inside of the big masses that a site draws from faces of its own: dark, so that no sky comes through their joints. Last of
    all, and only as big as fits behind what is really drawn there."""
    todo = [q for q in s.solids if q.get("draw") is False and q["kind"] in ("concrete", "roof") and q["name"] != "prop" and "ramp" not in q and not any(q["name"] == w["name"] for w in s.walls)]
    todo = [(np.array(q["lo"], float), np.array(q["hi"], float)) for q in todo]; todo = [(a, b) for a, b in todo if min(b - a) >= 1.1 and np.prod(b - a) >= 30]
    if not todo: return
    R, o = m.stack[-1]

    def fill():
        T = [np.vstack(P)[np.concatenate(I).reshape(-1, 3)] for (_, _, mat, near), (P, _, _, I) in m.parts.items() if not near and mat != "seal"]
        T = (np.vstack(T) - o) @ R; w = np.array([(i, j, 6 - i - j) for i in range(7) for j in range(7 - i)]) / 6.0; m.stack.append((R, o)); lo, hi = T.min(1), T.max(1)
        for a, b in todo:
            on = np.all((hi > a) & (lo < b), 1); X = (w @ T[on]).reshape(-1, 3) if on.any() else np.zeros((0, 3)); a, b = a + deep, b - deep
            for _ in range(12):                              # step back from every face that lies inside
                X = X[np.all((X > a - .2) & (X < b + .2), 1)]
                if not len(X) or min(b - a) < .3: break
                d = np.c_[X - a, b - X]; k = np.bincount(d.argmin(1), minlength=6).argmax(); mine = d[d.argmin(1) == k, k].max() + .3
                if k < 3: a = a + np.eye(3)[k] * mine
                else: b = b - np.eye(3)[k - 3] * mine
            if min(b - a) >= .3 and not len(X): m.box(a, b, 0, "seal", skip="")
        m.stack.pop()
    m.later.append(fill)


def covered(s, w):
    """Whether something lies on this wall."""
    y = w["y1"]
    for u in np.linspace(w["a0"] + .1, w["a1"] - .1, max(3, int((w["a1"] - w["a0"]) / 1.0))):
        x, z = (u, w["at"]) if w["axis"] == "x" else (w["at"], u)
        if any(q["lo"][0] < x < q["hi"][0] and q["lo"][2] < z < q["hi"][2] and q["lo"][1] - .3 < y < q["hi"][1] + .25 and q["hi"][1] > y + .05 for q in s.solids): return True
    return False


def floor_under(s):
    """(x, z) -> (height, material) of the ground that a site brings."""
    _, _, level = s.grid()
    def at(x, z):
        if not (s.x0 < x < s.x1 and s.z0 < z < s.z1): return None
        c = level(x, z)
        if c is not None and not c[1]: return c[0], "floor" if getattr(s, "cast_cuts", False) else "silt" if c[0] > -2.05 else "deep"
        return 0.0, next((f[4] for f in reversed(s.floors) if f[0] < x < f[1] and f[2] < z < f[3]), "silt")
    return at


def dress(s, seed=1):
    """The whole of a Site, from its data."""
    m = Mesh(seed, getattr(s, "chunk", CHUNK)); m.coped = set()
    ways = [[(r[0], r[-1]) for r in [q["at"], *q["route"], q["at"]]] for q in s.posts if q["route"]] + [[(q[0], q[1]) for q in r[2]] for r in s.routes]
    for w in s.walls:                                        # doors are trodden too
        for h in w["holes"]:
            if h[2] <= w["y0"] + .4: c = (h[0] + h[1]) / 2; ways.append([(c, w["at"] - 1.2), (c, w["at"] + 1.2)] if w["axis"] == "x" else [(w["at"] - 1.2, c), (w["at"] + 1.2, c)])
    m.traffic = [(a, b) for w in ways for a, b in zip(w, w[1:])]
    if s.own_ground:
        m.ground_at = floor_under(s); m.open_at = lambda x, z: hasattr(s, "key") and seams.bare(s, x, z, (m.ground_at(x, z) or (0, "silt"))[1])
        ground(m, s)
    for q in s.solids:
        if q["kind"] == "loot" or q.get("draw") is False: continue
        f = LOOKS.get(q["name"]) or (ramp if "ramp" in q else plain)
        f(m, np.array(q["lo"], float), np.array(q["hi"], float), q)
    for q in s.turned:
        if q.get("draw") is False: continue
        w, h, d = q["size"]; m.push(*q["at"], q["yaw"]); (LOOKS.get(q["name"]) or plain)(m, np.array([-w / 2, 0, -d / 2]), np.array([w / 2, h, d / 2]), q); m.pop()
    for w in s.walls: draw_wall(m, w)
    hearts(m, s)
    top_free = [w for w in s.walls if w["kind"] == "concrete" and .4 <= w["t"] <= 1.6 and w["y1"] - w["y0"] >= 1.0 and w["a1"] - w["a0"] > 1.2 and not covered(s, w)]
    m.later.append(lambda: [coping(m, w, .06, .16) for w in top_free if id(w) not in m.coped])      # after the site's own extras, which may have done it their way
    for l in s.lamps: lamp(m, l)
    return m
