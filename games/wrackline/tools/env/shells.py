"""Machines of the robots' own make for the waterworks (Pumphouse Nine, Settling Ponds): pale chamfered plates over a graphite frame,
actuators in place of hand wheels, control pillars, modular racks. The plates and their one picture are those of relic_kit.py.

`with on(m, x, y, z, yaw, lift) as k:` gives a Kit whose drawing goes into the site's mesh, front to -Z, y = 0 the floor there. lift: how
many metres over the silt that floor stands, so that weed and runs sit where the tide left them; 3 for what the water never reached.

`swap` stands a piece of ours where a ready-made model stood, with that model's solids; `machines` draws them all, in a site's extras.
"""
import math, zlib
from collections import defaultdict
import numpy as np
import kit
from relic_kit import Kit, V, inset, unit
from props import boxes
from pieces import stand

kit.METAL.add("relic"); kit.MATERIALS.setdefault("relic", (1, 1))


class Lean(Kit):
    """The same plates with fewer faces: a site has some hundreds of them. The rim slopes straight down to the frame, a bolt is a stud."""
    def plate(s, P, n, th=.04, c=.012, mat="shell", bolts=0, back=False, gap=0.0):
        s.id += 1; P = np.asarray(P, float); a = np.zeros(3)
        for i in range(1, len(P) - 1): a += np.cross(P[i] - P[0], P[i + 1] - P[0])
        if a @ np.asarray(n, float) < 0: P, a = P[::-1], -a
        n = unit(a); P = inset(P, n, gap) if gap else P
        if np.linalg.norm(P - P.mean(0), axis=1).max() < .02: return
        C = inset(P, n, c) + n * th; s.poly(C, mat, n=n); k = len(P)
        for i in range(k): j = (i + 1) % k; s.poly([P[i], P[j], C[j], C[i]], "edge" if mat == "shell" and th < .06 else "edge2", n=np.cross(P[j] - P[i], n) + n * .01)
        for p in inset(P, n, c + bolts * 2.6) if bolts else (): s.bolt(p + n * th, n, bolts)

    def drum(s, p, q, r, mat="mech", c=.02, n=16, cap=None):
        p, q = np.asarray(p, float), np.asarray(q, float); L = np.linalg.norm(q - p); m = cap or mat; n = min(n, 6 if r < .05 else 8 if r < .13 else 10 if r < .3 else 24); c = min(c, r * .4, L * .3)
        s.turned(p, q - p, [(0, r, mat), (L, r, m), (L, 0)] if p[1] < .02 and abs(q[1] - p[1]) > .9 * L else [(0, 0, m), (0, r, mat), (L - c, r, "edge2"), (L, r - c, m), (L, 0)] if r > .3 else [(0, 0, m), (0, r, mat), (L, r, m), (L, 0)], mat, n)

    def vent(s, c, n, up, w, h, k=5, d=.05, mat="slate"):
        c, x, y, z = s.frame(c, n, up); at = lambda a, b, e: c + x * a + y * b + z * e; a, b = w / 2 + .035, h / 2 + .035; s.plate([at(-a, -b, 0), at(a, -b, 0), at(a, b, 0), at(-a, b, 0)], z, .016, .006, mat); s.poly([at(-w / 2, -h / 2, .029), at(w / 2, -h / 2, .029), at(w / 2, h / 2, .029), at(-w / 2, h / 2, .029)], "black", n=z)
        for i in range(k): b = (i + .5) / k * h - h / 2; o = h / k * .33; s.poly([at(-w / 2, b + o, .031), at(w / 2, b + o, .031), at(w / 2, b - o, .029 + d * .7), at(-w / 2, b - o, .029 + d * .7)], "mech", n=y + z)

    def hatch(s, c, n, up, w, h, mat="slate", th=.03, cut=.06):
        c, x, y, z = s.frame(c, n, up); k = min(cut, w * .25, h * .25); at = lambda i, j, e=0.0: c + x * i + y * j + z * e; ring = lambda a, b, k, e: [at(i, j, e) for i, j in ((-a + k, -b), (a - k, -b), (a, -b + k), (a, b - k), (a - k, b), (-a + k, b), (-a, b - k), (-a, -b + k))]
        s.plate(ring(w / 2 + .02, h / 2 + .02, k, 0), z, .013, .003, "black"); s.plate(ring(w / 2, h / 2, k, .013), z, th, .010, mat, .013); s.plate([at(w * .24, -.1, th + .013), at(w * .24 + .045, -.1, th + .013), at(w * .24 + .045, .1, th + .013), at(w * .24, .1, th + .013)], z, .022, .008, "steel")

    def bolt(s, p, n, r=.018, mat="mech"):
        n = unit(n); a = unit(np.cross(n, (0, 1, 0) if abs(n[1]) < .9 else (1, 0, 0))) * r; b = np.cross(n, a); p = np.asarray(p, float); q = [p + a, p + b, p - a, p - b]; e = p + n * r * .7
        for i in range(4): s.poly([q[i], q[i - 1], e], mat, n=n * .2 + (q[i] + q[i - 1] - 2 * p) / r)


class on:
    def __init__(s, m, x, y, z, yaw=0.0, lift=0.0, near=False):
        s.m, s.at, s.lift, s.near = m, (x, y, z, yaw), lift, near; R, t = m.stack[-1]; w = R @ np.array([x, y, z], float) + t; s.k = Lean(zlib.crc32(np.round(w * 20).astype(np.int64).tobytes()) % 100000)
        s.k.id = s.k.g.integers(9999); s.k.stack = [(np.eye(3), np.array([0, lift, 0], float))]
    def __enter__(s): return s.k
    def __exit__(s, *e):
        if e[0]: return
        m = s.m; m.push(*s.at)
        for mat, faces in s.k.out.items():
            sets = defaultdict(lambda: ([], [], [], [], [0]))
            for p, n, u in faces:
                small = bool(s.near or np.ptp(p, axis=0).max() < .10); P, N, U, I, c = sets[small]; u = u.copy(); u[:, 0] -= math.floor(u[:, 0].min()); P.append(p); N.append(n); U.append(u); I += [c[0] + z for i in range(1, len(p) - 1) for z in (0, i, i + 1)]; c[0] += len(p)
            for small, (P, N, U, I, _) in sets.items():
                P, N, U = np.vstack(P) - (0, s.lift, 0), np.vstack(N), np.vstack(U); A = np.round(np.c_[P, N, U], 4); _, first, inv = np.unique(A, axis=0, return_index=True, return_inverse=True); U = U[first]
                m.raw(P[first], N[first], np.c_[U[:, 0], 1 - U[:, 1]], inv.reshape(-1)[np.array(I)], mat, small)
        m.pop()


def gon(r, y, n=8, a0=None, x=0.0, z=0.0): a0 = math.pi / n if a0 is None else a0; return [(x + r * math.cos(a0 + i * math.tau / n), y, z + r * math.sin(a0 + i * math.tau / n)) for i in range(n)]
def rect(w, d, y, c=.08, x=0.0, z=0.0): a, b = w / 2, d / 2; return [(x + p, y, z + q) for p, q in ((-a + c, -b), (a - c, -b), (a, -b + c), (a, b - c), (a - c, b), (-a + c, b), (-a, b - c), (-a, -b + c))]
def light(k, c, w, h, d=.012, axis="z"): x, y, z = c; k.box(*(((x - w / 2, y - h / 2, z - d), (x + w / 2, y + h / 2, z)) if axis == "z" else ((x - d, y - h / 2, z - w / 2), (x, y + h / 2, z + w / 2))), 0, "lamp")


# --- In place of iron ---------------------------------------------------------------------------------------------------------
def actuator(m, x, y, z, up=1.3, h=.75, side=0, r=.32, s=1.0, lit=None, lift=None):
    """Instead of a pillar with a crank wheel: a sealed drive on a clad stem, its screw in a sleeve above."""
    lift = max(0, y) if lift is None else lift; H = h + .34 * s; top = h + up
    with on(m, x, y, z, side or 0, lift) as k:
        k.drum((0, 0, 0), (0, .06, 0), .27 * s, "mech", .015, 10); k.clad([gon(.17 * s, .06, 6), gon(.14 * s, h - .06, 6)], "shell", .025, .012, .008); k.box((-.24 * s, h - .06, -.22 * s), (.24 * s, H, .22 * s), .05 * s, "shell"); k.box((-.18 * s, h + .02, -.25 * s), (.18 * s, H - .08 * s, -.22 * s), .012, "slate"); k.drum((.24 * s, h + .13 * s, 0), (.42 * s, h + .13 * s, 0), .11 * s, "mech", .02, 10)
        k.drum((0, H, 0), (0, H + .07, 0), .10 * s, "mech", .015, 10); k.drum((0, H + .07, 0), (0, max(top, H + .3), 0), .042, "steel", .01, 8)
        lit = (int(abs(x * 7 + z * 3)) % 3 == 0) if lit is None else lit
        if lit: light(k, (.08 * s, h + .13 * s, -.25 * s), .07, .025)


def drive(m, c, axis="y", r=.3):
    """Instead of a hand wheel: a small geared motor on the spindle's end."""
    c = np.asarray(c, float); i = "xyz".index(axis); R = np.clip(r * .62, .05, .24); a = np.eye(3)[i]
    with on(m, *c, 0, max(0, c[1])) as k:
        k.drum(-a * R * .55, a * R * .55, R, "mech", .02, 10)
        for sg in (-1, 1): k.drum(a * sg * R * .55, a * sg * R * .8, R * .82, "shell" if sg < 0 else "slate", .015, 8)


def cabinet(k, lo, hi, doors=2, lit=True, open_=False):
    """A control cabinet: graphite carcass, pale doors with a gap between, louvres below, one line of light where it still runs."""
    (x0, y0, z0), (x1, y1, z1) = lo, hi; w = (x1 - x0) / doors; k.box((x0, y0, z0 + .04), (x1, y1 - .03, z1), .03, "mech"); k.box((x0 - .02, y1 - .06, z0), (x1 + .02, y1, z1 + .02), .02, "slate"); k.box((x0 + .02, y0, z0 + .02), (x1 - .02, y0 + .1, z1), .01, "mech")
    for i in range(doors):
        a, b = x0 + i * w + .02, x0 + (i + 1) * w - .02; n = (0, 0, -1); f = z0 + .04; ym = y0 + .12 + (y1 - y0) * .30
        k.plate([(a, ym + .02, f), (b, ym + .02, f), (b, y1 - .10, f), (a, y1 - .10, f)], n, .035, .012, "shell", .012); k.plate([(a, y0 + .13, f), (b, y0 + .13, f), (b, ym, f), (a, ym, f)], n, .035, .012, "slate" if i % 2 else "shell")
        k.vent(((a + b) / 2, (y0 + .13 + ym) / 2, f - .035), n, (0, 1, 0), (b - a) * .62, (ym - y0 - .13) * .55, 4, .02, "mech"); k.grip((b - .06, ym + .25, f - .035), (b - .06, ym + .5, f - .035), n)
        if lit and i == doors - 1: light(k, ((a + b) / 2, y1 - .22, f - .034), (b - a) * .5, .02)
    for sx, x in ((-1, x0), (1, x1)): k.plate([(x, y0 + .13, z0 + .08), (x, y1 - .1, z0 + .08), (x, y1 - .1, z1 - .04), (x, y0 + .13, z1 - .04)], (sx, 0, 0), .015, .006, "shell")


def pillar(k, h=1.5, w=.42, lit=True):
    """A control pillar: a leaning head with a dark face."""
    k.clad([rect(w, w * .7, 0, .05), rect(w * .92, w * .62, h * .68, .05)], "shell", .02, .01, .008, other={(0, 2): "slate", (0, 6): "slate"}); a = w / 2 + .03
    P = [(-a, h * .68, -a * .8), (-a, h * .74, -a), (-a, h, -a * .1), (-a, h, a * .7), (-a, h * .68, a * .7)]; Q = [(-p[0], p[1], p[2]) for p in P]
    k.loft([P, Q], "slate"); n = unit((0, a * .9, -h * .26)); c = V(0, h * .87, -a * .55); c, x, y, z = k.frame(c, n, (0, 1, 0)); at = lambda i, j, e: c + x * i + y * j + z * e
    k.plate([at(-a * .82, -h * .10, 0), at(a * .82, -h * .10, 0), at(a * .82, h * .10, 0), at(-a * .82, h * .10, 0)], z, .012, .004, "black")
    if lit: [k.poly([at(-a * .6, v, .014), at(-a * .6 + l, v, .014), at(-a * .6 + l, v + .012, .014), at(-a * .6, v + .012, .014)], "lamp", n=z) for v, l in ((.05, a * .9), (.02, a * .5), (-.05, a * .7))]


def desk(k, lo, hi, lit=True):
    """A sealed console: pale skirt in panels, a dark sloped face with a few quiet lines of light."""
    (x0, y0, z0), (x1, y1, z1) = np.asarray(lo, float), np.asarray(hi, float); k.box((x0 + .05, y0, z0 + .07), (x1 - .05, y0 + .12, z1 - .03), 0, "mech"); H = y1 - y0; s = min(.45, (z1 - z0) * .5)
    P = [(z0 + .03, y0 + .12), (z0 + .03, y1 - .38 * H), (z0 + s + .03, y1 - .03), (z1 - .02, y1 - .03), (z1 - .02, y0 + .12)]; k.loft([[(x0 + .02, b, a) for a, b in P], [(x1 - .02, b, a) for a, b in P]], "mech"); n = max(2, round((x1 - x0) / .85)); w = (x1 - x0) / n; f = unit((0, s, -(.35 * H)))
    for i in range(n):
        a, b = x0 + i * w + .012, x0 + (i + 1) * w - .012; k.plate([(a, y0 + .14, z0 + .03), (b, y0 + .14, z0 + .03), (b, y1 - .40 * H, z0 + .03), (a, y1 - .40 * H, z0 + .03)], (0, 0, -1), .028, .01, "shell" if (i + 1) % 3 else "slate", .011 if i % 2 else 0)
        k.plate([(a, y0 + .14, z1 - .02), (b, y0 + .14, z1 - .02), (b, y1 - .05, z1 - .02), (a, y1 - .05, z1 - .02)], (0, 0, 1), .018, .008, "shell")
        p, q = V(0, y1 - .38 * H, z0 + .03), V(0, y1 - .03, z0 + s + .03); at = lambda u, t, e: V(a + (b - a) * u, 0, 0) + p + (q - p) * t + f * e; k.plate([at(.02, .06, 0), at(.98, .06, 0), at(.98, .94, 0), at(.02, .94, 0)], f, .012, .004, "black" if i % 2 == 0 else "slate")
        for t, u0, u1 in ((.28, .1, .5), (.45, .1, .75), (.72, .1, .3)) if lit and i % 2 == 0 else (): k.poly([at(u0, t, .015), at(u1, t, .015), at(u1, t + .035, .015), at(u0, t + .035, .015)], "lamp", n=f)
        if i % 2: [k.box(at(u, .35, .012) - (.03, 0, .03), at(u, .35, .012) + (.03, .03, .03), .006, "mech") for u in (.2, .4, .6, .8)]
    k.plate([(x0, y1 - .03, z0 + s + .06), (x1, y1 - .03, z0 + s + .06), (x1, y1 - .03, z1), (x0, y1 - .03, z1)], (0, 1, 0), .03, .01, "shell"); [k.plate([(x, y0 + .14, z0 + .05), (x, y1 - .42 * H, z0 + .05), (x, y1 - .06, z0 + s + .05), (x, y1 - .06, z1 - .04), (x, y0 + .14, z1 - .04)], (sg, 0, 0), .018, .008, "shell") for sg, x in ((-1, x0 + .02), (1, x1 - .02))]


def canister(k, r=.26, h=.8, y=0.0):
    k.drum((0, y, 0), (0, y + .07, 0), r, "mech", .02, 10); k.clad([gon(r * .94, y + .07), gon(r * .94, y + h - .13)], "shell", .02, .01, .008, other={(0, 1): "slate"}); k.drum((0, y + h - .13, 0), (0, y + h - .03, 0), r, "mech", .02, 10); k.drum((0, y + h - .03, 0), (0, y + h, 0), r * .5, "slate", .01, 8)


def case(k, lo, hi, mat="shell"):
    """A transport case: a pale box, graphite corners and straps, two grips."""
    lo, hi = np.asarray(lo, float), np.asarray(hi, float); k.box(lo + .025, hi - .025, .03, mat); e = min(.09, (hi - lo).min() * .25)
    for x in (lo[0], hi[0] - e):
        for z in (lo[2], hi[2] - e): k.box((x, lo[1], z), (x + e, hi[1], z + e), .015, "mech")
    y = lo[1] + (hi[1] - lo[1]) * .66; k.box((lo[0] + .01, y - .018, lo[2] + .01), (hi[0] - .01, y + .018, hi[2] - .01), .004, "black"); c = (lo + hi) / 2
    for sg, x in ((-1, lo[0] + .025), (1, hi[0] - .025)): k.grip((x, y - .1, c[2] - .09), (x, y - .1, c[2] + .09), (sg, 0, 0), .012, .04)


# --- The pieces that stand where models stood: each fills the box lo..hi of the solid ------------------------------------------------
def f_cabinet(k, lo, hi, n): cabinet(k, lo, (*hi[:2], min(hi[2], .4)), 2, n % 2 == 0)
def f_desk(k, lo, hi, n): desk(k, (lo[0], 0, lo[2]), hi, True)
def f_canister(k, lo, hi, n): canister(k, min(hi[0], hi[2]), hi[1])
def f_canisters(k, lo, hi, n):
    """One lying, one behind it."""
    r = min(.27, hi[1] / 2 + .06); x = hi[0]; k.drum((-x, r, -.18), (-x + .08, r, -.18), r, "mech", .02, 10); a = [[(p[1], r + p[0], -.18 + p[2]) for p in gon(r * .94, y)] for y in (-x + .08, x - .5)]; k.clad(a, "shell", .02, .01, .008, other={(0, 2): "slate"}); k.drum((x - .5, r, -.18), (x - .4, r, -.18), r, "mech", .02, 10); k.push((x - .28, 0, .22)); canister(k, .22, hi[1]); k.pop()
def f_cart(k, lo, hi, n):
    """A case on two small tracks."""
    for z in (lo[2] + .07, hi[2] - .07): k.box((lo[0] + .1, 0, z - .06), (hi[0] - .1, .18, z + .06), .05, "rubber")
    k.box((lo[0] + .05, .17, lo[2] + .05), (hi[0] - .05, .24, hi[2] - .05), .01, "mech"); case(k, (lo[0] + .08, .24, lo[2] + .03), (hi[0] - .16, hi[1] - .12, hi[2] - .03)); k.tube([(hi[0] - .12, .22, lo[2] + .08), (hi[0] - .02, hi[1], lo[2] + .1), (hi[0] - .02, hi[1], hi[2] - .1), (hi[0] - .12, .22, hi[2] - .08)], .016, "steel", 5); case(k, (-.3, hi[1] - .12, -.16), (.1, hi[1] + .02, .16), "slate")
def f_bench(k, lo, hi, n):
    k.plate([(lo[0], hi[1] - .05, lo[2]), (hi[0], hi[1] - .05, lo[2]), (hi[0], hi[1] - .05, hi[2]), (lo[0], hi[1] - .05, hi[2])], (0, 1, 0), .05, .012, "shell"); k.poly([(lo[0], hi[1] - .052, lo[2]), (hi[0], hi[1] - .052, lo[2]), (hi[0], hi[1] - .052, hi[2]), (lo[0], hi[1] - .052, hi[2])], "mech", n=(0, -1, 0))
    for x in (lo[0] + .14, hi[0] - .14): k.beam((x, 0, lo[2] + .06), (x, 0.0 + .05, hi[2] - .06), .07, .05, "mech"); k.beam((x, .04, 0), (x, hi[1] - .06, 0), .09, .12, "mech", up=(0, 0, 1))
    case(k, (lo[0] + .1, hi[1], -.2), (lo[0] + .62, hi[1] + .24, .18), "slate"); k.drum((.3, hi[1], .05), (.3, hi[1] + .12, .05), .14, "mech", .02, 12); k.tube([(.3, hi[1] + .1, .05), (.55, hi[1] + .03, -.05), (hi[0] - .1, hi[1] + .025, .08)], .012, "rubber", 5, 4)
def f_lamp(k, lo, hi, n):
    H = hi[1]; [k.beam((0, .5, 0), (.36 * math.cos(a), 0, .36 * math.sin(a)), .035, .03, "mech") for a in (.5, 2.6, 4.7)]; k.drum((0, .3, 0), (0, H - .2, 0), .024, "steel", .005, 7); k.box((-.24, H - .2, -.06), (.24, H + .06, .05), .025, "shell"); k.poly([(-.2, H - .15, -.063), (.2, H - .15, -.063), (.2, H + .01, -.063), (-.2, H + .01, -.063)], "lamp", n=(0, 0, -1))
def f_manifold(k, lo, hi, n):
    """Four valve drives on one skid."""
    x0, x1, H = lo[0], hi[0], hi[1]; k.box((x0, 0, lo[2] + .05), (x1, .16, hi[2] - .05), .03, "mech"); w = (x1 - x0) / 4
    for i in range(4):
        x = x0 + (i + .5) * w; k.drum((x, .4, lo[2]), (x, .4, hi[2]), .16, "mech", .02, 12); k.drum((x, .4, lo[2] + .02), (x, .4, lo[2] + .1), .21, "steel", .015, 12); k.drum((x, .4, hi[2] - .1), (x, .4, hi[2] - .02), .21, "steel", .015, 12); k.drum((x, .5, 0), (x, .72, 0), .09, "mech", .01, 8); k.box((x - w * .38, .72, -.2), (x + w * .38, H, .2), .05, "slate" if i == 2 else "shell"); i % 2 or light(k, (x, H - .16, -.2), .10, .02)
    k.tube([(x0 + .1, .2, hi[2] - .1), (x0 + .1, .95, .24), (x1 - .1, .95, .24)], .025, "rubber", 6)
def f_pump(k, lo, hi, n):
    """A small sealed pump: motor under plates, a graphite volute, two flanges."""
    x0, x1, H = lo[0], hi[0], hi[1]; D = min(-lo[2], hi[2]); k.box((x0, 0, -D), (x1, .14, D), .03, "mech")
    if H > 1.5: k.drum((0, .14, 0), (0, .75, 0), D * .95, "mech", .06, 16); k.clad([gon(D * .72, .75), gon(D * .82, .95), gon(D * .82, H - .25), gon(D * .5, H - .04)], "shell", .03, .012, .01, other={(1, 2): "slate", (1, 5): "slate"}); k.drum((x0 + .03, .42, 0), (x1 - .03, .42, 0), .15, "mech", .02, 12); [k.drum((a, .42, 0), (a + .08, .42, 0), .22, "steel", .01, 12) for a in (x0, x1 - .08)]; light(k, (0, H - .4, -D * .82 * .924 - .03), .16, .02); return
    c = H * .52; r = min(D, H * .42); L = (x1 - x0) * .56; ring = lambda x, q: [(x, c + p[0], p[2]) for p in gon(q, 0)]; k.clad([ring(x0, r * .5), ring(x0 + .12, r * .86), ring(x0 + L, r * .86)], "shell", .03, .012, .01, other={(1, 1): "slate", (1, 2): "slate"}); k.drum((x0 + L, c, 0), (x0 + L + .14, c, 0), r * .5, "mech", .02, 12); k.drum((x0 + L + .14, c, 0), (x1 - .06, c, 0), r, "mech", .06, 16); k.drum((x1 - .3, c, 0), (x1 - .3, H - .04, 0), .15, "mech", .02, 12); k.drum((x1 - .3, H - .1, 0), (x1 - .3, H, 0), .21, "steel", .01, 12); [k.box((x - .05, .1, -r * .8), (x + .05, c, r * .8), .02, "mech") for x in (x0 + .3, x0 + L - .15)]
def f_housing(k, lo, hi, n):
    """Half of a pump's casing, set down on its cradle: pale plates outside, ribbed graphite within."""
    R = min(hi[0], (hi[1] - .1) / 2); D = hi[2]; c = R + .12; g = lambda z, r: [(p[0], c + p[2], z) for p in gon(r, 0, 12)]; k.clad([g(-D * .55, R * .84), g(-D * .3, R * .98), g(D * .3, R * .98), g(D * .55, R * .84)], "shell", .035, .012, .012, other={(1, 0): "slate", (1, 6): "slate", (1, 3): "slate", (1, 9): "slate"}, caps=(None, None), bolts=.014)
    for sg in (-1, 1):
        k.turned((0, c, sg * D * .55), (0, 0, sg), [(-.02, R * .86), (.06, R * .86), (.06, R * .58), (-.12, R * .56)], "mech", 24, False); [k.bolt((math.cos(a) * R * .72, c + math.sin(a) * R * .72, sg * (D * .55 + .06)), (0, 0, sg), .035) for a in np.arange(12) * math.tau / 12]; k.turned((0, c, sg * D * .55), (0, 0, sg), [(-.12, R * .56), (-.14, .2, "mud"), (.05, .2), (.05, 0)], "mech", 16, False)
    for x in (-1, 1): k.loft([[(x * .2, 0, z), (x * hi[0], 0, z), (x * hi[0], .55, z), (x * .75, .42, z)] for z in (-D * .8, D * .8)], "mech")
def f_rotor(k, lo, hi, n):
    """A pump's rotor lying on its hub: seven swept blades between two discs."""
    R = hi[0] * .97; k.drum((0, 0, 0), (0, .16, 0), R * .5, "mech", .03, 16); k.turned((0, .16, 0), (0, 1, 0), [(0, 0), (0, R - .02), (.05, R), (.12, R), (.16, R * .97), (.18, .5), (.5, .34)], "shell", 28, False); T = hi[1]
    for i in range(7):
        a = i * math.tau / 7; q = []
        for t in np.linspace(0, 1, 5): r = .36 + (R * .96 - .36) * t; b = a + .85 * t; q.append((V(r * math.cos(b), .33, r * math.sin(b)), V(r * math.cos(b + .06), .34 + (T - .5) * (1 - .35 * t), r * math.sin(b + .06))))
        for (p0, p1), (q0, q1) in zip(q, q[1:]): m_ = unit(np.cross(q0 - p0, p1 - p0)); k.poly([p0, q0, q1, p1], "steel", n=m_); k.poly([p0 - m_ * .03, q0 - m_ * .03, q1 - m_ * .03, p1 - m_ * .03], "mech", n=-m_)
    k.turned((0, T - .22, 0), (0, 1, 0), [(-.02, R * .42), (-.12, R * .92), (-.04, R * .94), (.08, R * .5), (.08, R * .42), (-.02, R * .42)], "shell", 28, False); k.drum((0, .3, 0), (0, T, 0), .24, "mech", .03, 14)
def f_winch(k, lo, hi, n):
    x0, x1, H = lo[0], hi[0], hi[1]; k.box((x0, 0, lo[2] + .1), (x1, .14, hi[2] - .1), .03, "mech"); a = .55
    for sg in (-1, 1): x = sg * a; q = [(x - .1, p[1], p[2]) for p in ((0, .14, -.62), (0, .9, -.5), (0, H - .1, -.18), (0, H - .1, .18), (0, .9, .5), (0, .14, .62))]; k.clad([q, [(p[0] + .2, p[1], p[2]) for p in q]], "shell", .02, .01, .008, caps=("slate", "slate"))
    k.drum((-a, .82, 0), (a, .82, 0), .3, "rubber", .01, 18); k.push((-1.05, 0, 0)); k.clad([rect(.7, .9, .14), rect(.7, .9, 1.0), rect(.5, .6, 1.16)], "shell", .03, .012, .01, other={(0, 2): "slate"}); light(k, (0, .85, -.48), .2, .02); k.pop(); k.drum((.66, .82, 0), (x1 - .04, .82, 0), .34, "mech", .04, 14); k.drum((x1 - .1, .82, 0), (x1, .82, 0), .2, "steel", .02, 10)
def f_plates(k, lo, hi, n):
    """Deck panels in a rack."""
    k.box((lo[0], 0, lo[2] + .05), (hi[0], .12, hi[2] - .05), .02, "mech"); c = 8; h = (hi[1] - .2) / c
    for i in range(c): e = .03 * math.sin(i * 2.3 + n); k.box((lo[0] + .06 + e, .12 + i * h + .01, lo[2] + .05), (hi[0] - .06 + e, .12 + (i + 1) * h - .015, hi[2] - .05), .015, "slate" if i in (2, 6) else "shell")
    for x in (lo[0] + .3, hi[0] - .3): k.box((x - .03, 0, lo[2] + .02), (x + .03, hi[1] - .05, hi[2] - .02), .008, "mech")
def f_rack(k, lo, hi, n): cabinet(k, (lo[0], 0, lo[2]), hi, 3, True)


FORMS = dict(cabinet=f_cabinet, desk=f_desk, canister=f_canister, canisters=f_canisters, cart=f_cart, bench=f_bench, lamp=f_lamp, manifold=f_manifold, pump=f_pump, housing=f_housing, rotor=f_rotor, winch=f_winch, plates=f_plates, rack=f_rack)
OLD = dict(hall_switch_cabinet_a="cabinet", hall_switch_cabinet_b="cabinet", hall_test_desk="desk", prop_barrel_a="canister", prop_barrel_b="canisters", trace_tool_cart="cart", trace_workbench="bench", trace_lamp_stand="lamp", hall_valve_block="manifold", hall_drain_pump="pump", prop_pump="pump", prop_valve="pump",
           site_pump_housing="housing", site_pump_impeller="rotor", hall_winch="winch", hall_duct_covers="plates", hall_oilskins="rack", prop_junction_box="cabinet", town_stool="canister", site_ponds_tank="canister")
GONE = "trace_waders trace_ladder trace_stakes trace_meal trace_plate_arrow trace_plate_tally trace_plate_water prop_net_heap prop_chain_pile town_radio town_kettle prop_tyres prop_grille prop_anchor".split()


def place(s, name, x, z, yaw=0.0, y=0.0, sink=.05, solid=True, drift=.24):
    """`pieces.stand`, in a site whose old things have been replaced: ours where there is one, nothing for the odds and ends."""
    if name in GONE: return
    stand(s, name, x, z, yaw, y, sink, solid, drift)
    if name in OLD: s.props.pop(); s.machines = getattr(s, "machines", []) + [(OLD[name], name, x, z, yaw, y, sink)]


def machines(s, m):
    for i, (f, name, x, z, yaw, y, sink) in enumerate(getattr(s, "machines", [])):
        b = boxes(name) or [(np.array((0, .23, 0)), np.array((.40, .46, .40)), 0)]; lo = np.min([q[0] - q[1] / 2 for q in b], 0);      # a stool has none: nobody is stopped by it
        hi = np.max([q[0] + q[1] / 2 for q in b], 0); lo[1] = 0
        dry = any(r["lo"][0] < x < r["hi"][0] and r["lo"][2] < z < r["hi"][2] and r["lo"][1] - .5 < y < r["hi"][1] for r in s.rooms); low = y < -1
        with on(m, x, y - sink, z, yaw, 3 if y > .5 else 0 if low else .9 if dry else .15) as k: FORMS[f](k, lo, hi, i)


# --- Bigger things ------------------------------------------------------------------------------------------------------------
def great_pump(m, x, z, running=True, opened=False):
    """A pump as big as a hut, sealed: a graphite volute under plates, a waist with its bellows, the motor's shell with vents and a ring of
    light while it still turns. `opened`: the motor hangs in the crane, a side of the volute is off."""
    with on(m, x, 0, z, 0, 0) as k:
        N = 12; k.drum((0, .5, 0), (0, .66, 0), 1.7, "mech", .04, 28); off = {(1, 2), (1, 3)} if opened else set()
        k.clad([gon(1.48, .64, N), gon(1.72, .9, N), gon(1.74, 1.72, N), gon(1.42, 2.06, N), gon(1.06, 2.14, N)], "shell", .045, .018, .014, skip=off, other={(1, 0): "slate", (1, 6): "slate", (0, 3): "slate", (0, 9): "slate", (2, 0): "slate", (2, 6): "slate"}, caps=(None, "mech"), bolts=.016, ribs=.1)
        if opened: k.drum((0, .7, 0), (0, 2.0, 0), .62, "steel", .04, 18); [k.beam(V(.6 * math.cos(a), 1.3, .6 * math.sin(a)), V(1.45 * math.cos(a + .5), 1.3, 1.45 * math.sin(a + .5)), .05, .8, "steel") for a in np.arange(7) * math.tau / 7]
        k.bellows((0, 2.12, 0), (0, 2.62, 0), .86, 4, "mech"); [k.ram((1.12 * math.cos(a), 2.06, 1.12 * math.sin(a)), (1.0 * math.cos(a), 2.74, 1.0 * math.sin(a)), .055) for a in np.arange(8) * math.tau / 8 + .3]
        k.drum((0, 2.6, 0), (0, 2.78, 0), 1.16, "steel", .03, 24)
        if opened: k.drum((0, 2.78, 0), (0, 3.2, 0), .34, "mech", .03, 14); k.drum((0, 3.2, 0), (0, 3.5, 0), .18, "steel", .02, 12); [k.drum((1.02 * math.cos(a), 2.78, 1.02 * math.sin(a)), (1.02 * math.cos(a), 2.98, 1.02 * math.sin(a)), .03, "steel", .005, 6) for a in np.arange(12) * math.tau / 12]
    if opened: motor_shell(m, x + .1, 3.75, z - .12, -4, False, True); return
    motor_shell(m, x, 2.78, z, 0, running)


def motor_shell(m, x, y, z, yaw, running=False, slung=False):
    with on(m, x, y, z, yaw, 3) as k:
        N = 12; k.clad([gon(1.02, .02, N), gon(1.12, .16, N), gon(1.12, 1.18, N), gon(.8, 1.52, N), gon(.55, 1.6, N)], "shell", .04, .016, .012, other={(1, i): "slate" for i in (1, 4, 7, 10)}, caps=("mech", "slate"), bolts=.014)
        for i in (0, 3, 6, 9): a = math.pi / N + (i + .5) * math.tau / N; k.vent((1.125 * math.cos(a), .68, 1.125 * math.sin(a)), (math.cos(a), 0, math.sin(a)), (0, 1, 0), .34, .66, 7, .03, "slate")
        if running:
            for i in range(N): a = math.pi / N + i * math.tau / N; b = a + math.tau / N; r = 1.135; k.poly([(r * math.cos(a), .07, r * math.sin(a)), (r * math.cos(b), .07, r * math.sin(b)), (r * math.cos(b), .105, r * math.sin(b)), (r * math.cos(a), .105, r * math.sin(a))], "lamp", n=(math.cos(a + b - a), 0, math.sin(a)) if False else (math.cos((a + b) / 2), 0, math.sin((a + b) / 2)))
        for a in (.785, 2.356, 3.927, 5.498): k.eyelet((.68 * math.cos(a), 1.55, .68 * math.sin(a)), (0, 1, 0), (math.cos(a), 0, math.sin(a)), .07)
        if slung: k.drum((0, -.2, 0), (0, .02, 0), .5, "steel", .03, 16); [k.tube([(.68 * math.cos(a), 1.62, .68 * math.sin(a)), (0, 2.35, 0)], .02, "rubber", 5) for a in (.785, 2.356, 3.927, 5.498)]


def clad_wall(m, x, z, yaw, wide, y0, y1, seed=0, out=.09, lit=False, lift=None):
    """Service modules on a wall: a graphite frame with pale panels, a hatch, louvres, a row of couplings. (x, z) is the middle on the wall's
    face; it looks along yaw; nothing stands out more than 0.15 m."""
    g = np.random.default_rng(seed + 11); W = wide / 2; H = y1 - y0
    with on(m, x, 0, z, yaw, 0 if lift is None else lift) as k:
        k.box((-W, y0, -.05), (W, y1, 0), .012, "mech", skip="z+"); u = -W + .04; i = 0
        while u < W - .25:
            w = min(float(g.choice([.7, .95, 1.25])), W - .04 - u); w = W - .04 - u if W - .04 - u - w < .5 else w; a, b = u + .012, u + w - .012; kind = int(g.integers(5)); n = (0, 0, -1); f = -.05; c = (a + b) / 2; P = lambda p, q, y, v: [(p, y, f), (q, y, f), (q, v, f), (p, v, f)]; ym = y0 + H * float(g.choice([.34, .5, .62]))
            if kind == 0 and H > .9: k.plate(P(a, b, y0 + .04, y1 - .04), n, .03, .012, "shell"); k.hatch((c, y0 + H * .55, f - .03), n, (0, 1, 0), min(.62, w * .66), min(.9, H * .5), "slate", .02)
            elif kind == 1: k.plate(P(a, b, ym + .012, y1 - .04), n, .03, .012, "shell", .012); k.plate(P(a, b, y0 + .04, ym - .012), n, .03, .012, "shell"); k.vent((c, (y0 + ym) / 2, f - .03), n, (0, 1, 0), w * .6, (ym - y0) * .5, 5, .025, "slate")
            elif kind == 2:                                            # open: pipes behind
                for q in np.linspace(a + .08, b - .08, max(2, int(w / .2))): k.tube([(q, y0 + .03, f - .035), (q, y1 - .03, f - .035)], .032, "steel" if g.uniform() < .4 else "mech", 7)
                k.box((a, y0 + H * .3, f - .07), (b, y0 + H * .3 + .07, f), .01, "mech"); k.box((a, y0 + H * .72, f - .07), (b, y0 + H * .72 + .07, f), .01, "mech")
            elif kind == 3: k.plate(P(a, b, y0 + .04, ym - .012), n, .03, .012, "slate"); k.plate(P(a, b, ym + .012, y1 - .04), n, .03, .012, "shell"); [k.drum((q, ym - .16, f - .03), (q, ym - .16, f - .07), .05, "mech", .008, 10) for q in np.arange(a + .12, b - .05, .17)]
            else: k.plate(P(a, b, y0 + .04, y1 - .04), n, .03, .012, "shell", .012)
            if lit and i % 3 == 1: light(k, (c, y1 - .15, f - .03), w * .4, .02)
            u += w; i += 1


def pipe_rack(m, a, b, side, y, n=4, r=.07, lift=3):
    """Modular pipes on brackets along a wall from a to b (x, z), high up: graphite and pale lines side by side, couplings at the joints."""
    a, b = np.array(a, float), np.array(b, float); L = np.linalg.norm(b - a); yaw = math.degrees(math.atan2(-(b - a)[1], (b - a)[0])); s = 1 if side > 0 else -1
    with on(m, a[0], y, a[1], yaw, lift) as k:
        for i in range(n):
            z = s * (.14 + i * (2 * r + .06)); q = r * (1 if i % 3 else 1.15); k.tube([(0, 0, z), (L, 0, z)], q, ("shell", "mech", "steel", "mech")[i % 4], 9)
            for u in np.arange(1.5 + .3 * (i % 2), L, 3.0): k.drum((u - .06, 0, z), (u + .06, 0, z), q * 1.4, "mech", .015, 9)
        for u in np.arange(.4, L, 2.4): k.beam((u, -r - .06, 0), (u, -r - .06, s * (.14 + n * (2 * r + .06))), .06, .05, "mech"); k.beam((u, -r - .5, 0), (u, -r - .08, s * n * (2 * r + .06) * .8), .04, .04, "mech")


def lid(m, x, y, z, yaw, r, open_=0):
    """A round outlet with its lid: a pale dished cover in a graphite collar, a hinge above."""
    with on(m, x, y, z, yaw, max(0, min(1.2, y + 4))) as k:
        k.turned((0, 0, 0), (0, 0, -1), [(0, r * 1.18), (.05, r * 1.18), (.06, r * 1.0), (.05, r * .96)], "mech", 18, False); k.turned((0, 0, 0), (0, 0, -1), [(.05, r * .97), (.085, r * .9), (.10, r * .45), (.10, 0)], "shell", 18); k.box((-r * .5, r * 1.0, -.11), (r * .5, r * 1.14, 0), .015, "slate"); k.grip((-.07, -r * .55, -.095), (.07, -r * .55, -.095), (0, 0, -1), .011, .035)


def deck(m, x, y, z, yaw, L=2.8, w=.74):
    """A walk panel on two runners in place of duckboards: a graphite rim, bars across."""
    a = L / 2; m.push(x, y, z, yaw)
    for sg in (-1, 1): m.box((-a, .02, sg * w / 2 - .025), (a, .09, sg * w / 2 + .025), 0, "steel", skip="b")
    for u in np.linspace(-a, a, max(3, round(L / .7)) + 1): m.box((u - .025, .02, -w / 2 + .025), (u + .025, .082, w / 2 - .025), 0, "steel", skip="b")
    for u in np.arange(-a + .08, a, .085): m.face([(u - .017, .078, -w / 2 + .02), (u + .017, .078, -w / 2 + .02), (u + .017, .078, w / 2 - .02), (u - .017, .078, w / 2 - .02)], (0, 1, 0), "steel", near=True)
    m.pop()


# --- What grows and lies about ---------------------------------------------------------------------------------------------------
def tussock(m, x, z, y=0.0, h=.5, r=.28, n=22, mat="weed"):
    """Cord grass on mud: stiff blades that lean out from one foot."""
    g = kit.at_random(x, y, z); P, N, U, I = [], [], [], []
    for _ in range(n):
        a = g.uniform(0, math.tau); q = r * math.sqrt(g.uniform()) * .55; o = np.array([x + q * math.cos(a), y - .02, z + q * math.sin(a)]); e = a + g.normal(0, .5); l = h * g.uniform(.5, 1.1); lean = g.uniform(.12, .5) * l; d = np.array([math.cos(e), 0, math.sin(e)]); t = np.array([-d[2], 0, d[0]]) * g.uniform(.011, .019); mid = o + d * lean * .35 + (0, l * .6, 0); tip = o + d * lean + (0, l * .95, 0); j = len(P); u = g.uniform()
        nn = unit(d * .5 + (0, 1, 0))
        P += [o - t * 1.3, o + t * 1.3, tip]; N += [nn] * 3; U += [(u, 0), (u + .05, 0), (u + .02, 1)]; I += [j, j + 1, j + 2] if g.random() < .5 else [j, j + 2, j + 1]
    m._own(np.array(P), np.array(N), np.array(U), I, mat, True)


def marsh(s, m, spots, seed=5, keep=1.5, sand=()):
    """Patches of cord grass, stones and torn wrack on the open mud. spots: (x, z, rx, rz, tussocks, height). Not where feet and machines go."""
    g = np.random.default_rng(seed); solid = [(q["lo"], q["hi"]) for q in s.solids if q["lo"][1] < .3 and q["hi"][1] > -.2 and "ramp" not in q] ; T = [(np.array(a, float), np.array(b, float)) for a, b in m.traffic]
    def free(x, z):
        if not (s.x0 + .5 < x < s.x1 - .5 and s.z0 + .5 < z < s.z1 - .5): return False
        q = m.ground_at(x, z)
        if q is None or abs(q[0]) > .1 or q[1] not in ("silt", "sand"): return False
        if any(a[0] - .35 < x < b[0] + .35 and a[2] - .35 < z < b[2] + .35 for a, b in solid): return False
        p = np.array([x, z])
        for a, b in T:
            d = b - a; f = np.clip((p - a) @ d / max(d @ d, 1e-9), 0, 1)
            if np.linalg.norm(p - a - d * f) < keep: return False
        return True
    for x, z, rx, rz, n, h in spots:
        c = [(g.normal(0, .55), g.normal(0, .55)) for _ in range(max(2, n // 9))]
        for i in range(n):
            u, v = c[int(g.integers(len(c)))]; px, pz = x + rx * np.clip(u + g.normal(0, .22), -1.3, 1.3), z + rz * np.clip(v + g.normal(0, .22), -1.3, 1.3)
            if free(px, pz): tussock(m, px, pz, 0, h * g.uniform(.6, 1.15), .3 * g.uniform(.7, 1.3), int(15 + 9 * g.uniform()))
        for u, v in c[::2]:
            px, pz = x + rx * u, z + rz * v
            if free(px, pz) and not any(((px - a) / (c_ + 2)) ** 2 + ((pz - b) / (d_ + 2)) ** 2 < 1 for a, b, c_, d_ in sand): m.heap(px, pz, g.uniform(1.2, 2.2), g.uniform(.8, 1.5), g.uniform(.10, .2), 0, "silt", g.uniform(0, 180), 16, 3)


def prune(m, far=5.0):
    """Weed that was asked for where no route comes near is left out, so that there is enough for the places people walk past."""
    A = np.array([a for a, _ in m.traffic], float); d = np.array([b for _, b in m.traffic], float) - A
    def near(p, q):
        L = np.linalg.norm(q - p)
        for f in np.linspace(0, 1, max(2, int(L / 4) + 1)):
            c = p + (q - p) * f; c = np.array([c[0], c[2]]); t = np.clip(((c - A) * d).sum(1) / np.maximum((d * d).sum(1), 1e-9), 0, 1)
            if np.hypot(*(A + d * t[:, None] - c).T).min() < far: return True
        return False
    m.growth = [g for g in m.growth if near(g[0], g[1])]
