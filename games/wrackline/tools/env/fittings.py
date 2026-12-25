"""Fittings at human size: rails, caged ladders, lamps on arms, shuttered windows, pipes with couplings, a hoist, a tide signal, a toll
boom, bunks, lockers. Everything looks to its own -Z (like the props), so `yaw` is the way it looks. Below 2.5 m nothing stands out
more than 0.15 m unless the layout gives it a solid."""
import math
import numpy as np
import hulks as K
import kit
from kit import unit


def rail(m, pts, h=1.05, gap=1.7, r=.022, closed=False, mid=True, foot=True, mat="steel"):
    """A handrail along points: posts on small plates, a top rail, one at half height, a toe board."""
    P = [np.asarray(p, float) for p in pts] + ([np.asarray(pts[0], float)] if closed else []); up = np.array([0, h, 0]); top = [p + up for p in P]
    m.tube(top, r * 1.15, 6, mat); mid and m.tube([p + up * .52 for p in P], r * .8, 5, mat)
    for a, b in zip(P, P[1:]):
        L = np.linalg.norm(b - a); n = max(1, round(L / gap)); t = (b - a) / max(L, 1e-6); yaw = math.degrees(math.atan2(-t[2], t[0]))
        for i in range(n + (1 if b is P[-1] and not closed else 0)):
            p = a + (b - a) * i / n; m.tube([p, p + up], r, 5, mat); m.push(*p, yaw); m.box((-.07, -.005, -.05), (.07, .014, .05), 0, mat, near=True); m.pop()
        if foot: c = (a + b) / 2; m.push(*c, yaw); m.box((-L / 2, .01, -.008), (L / 2, .13, .008), 0, mat, near=True, skip=""); m.pop()


def ladder(m, x, y0, z, y1, yaw=0, cage=True, wide=.24, out=.13, over=1.0):
    """Rungs between two flats on a wall that lies behind it (at +Z of its frame); hoops from 2.6 m over the ground, its rails go on over the edge."""
    m.push(x, 0, z, yaw); d = -out
    for sg in (-1, 1): m.box((sg * wide - .028, y0, d - .006), (sg * wide + .028, y1 + over, d + .006), 0, "steel", skip=""); [m.box((sg * wide - .02, y, d), (sg * wide + .02, y + .05, .01), 0, "steel", near=True) for y in np.arange(y0 + .5, y1, 1.8)]
    for y in np.arange(y0 + .3, y1 + .05, .3): m.tube([(-wide, y, d), (wide, y, d)], .014, 4, "steel", True)
    if cage and y1 - y0 > 4:
        ring = lambda y: [(math.cos(a) * .36, y, d - .02 - .70 * math.sin(a) ** .8) for a in np.linspace(0, math.pi, 8)]; ys = np.arange(y0 + 2.7, y1 + over, .95)
        for y in ys: K.flat_bar(m, ring(y), (0, 1, 0), .05, .012)
        for a in (.55, 1.25, 1.9, 2.6): q = (math.cos(a) * .36, 0, d - .02 - .70 * math.sin(a) ** .8); m.tube([(q[0], ys[0], q[2]), (q[0], ys[-1], q[2])], .012, 4, "steel")
    m.pop()


def arm_lamp(m, x, y, z, yaw=0, r=.75, size=.2, lit=True):
    """A bell lamp at the end of a bent pipe, on a plate."""
    m.push(x, y, z, yaw); m.box((-.1, -.16, -.03), (.1, .16, .01), .01, "steel", skip=""); m.tube([(0, .05, 0), (0, .16, -r * .3), (0, .2, -r * .7), (0, .12, -r), (0, 0, -r)], .025, 6, "steel")
    m.lathe((0, 0, -r), "y", [(.02, 0), (.02, size * .35), (-.06, size * .5), (-.17, size), (-.19, size), (-.10, size * .45), (-.09, 0)], 14, "steel")
    if lit: m.lathe((0, 0, -r), "y", [(-.17, 0), (-.165, size * .5), (-.11, size * .55)], 10, "lamp")
    m.tube([(0, -.12, -.01), (.06, -.4, -.02), (.06, -1.2, -.02)], .014, 4, "cable", True); m.pop()


def window(m, x, y, z, yaw=0, w=1.6, h=.7, shut=0.0, lit=False, bars=0, sill=True, deep=.0, glass="seal"):
    """A window in a thick wall: cast surround with a sloping sill, a steel frame, dark panes, a shutter that hangs `shut` of the way down."""
    m.push(x, y, z, yaw); a = w / 2
    m.face([(-a, 0, -.012), (a, 0, -.012), (a, h, -.012), (-a, h, -.012)], (0, 0, -1), glass)
    if lit: q = h * (1 - shut) * .62; m.lathe((-a * .36, q, -.03), "z", [(-.02, 0), (-.018, .05), (0, .075), (.012, .08)], 10, "lamp"); m.lathe((-a * .36, q + .02, -.03), "z", [(-.03, .08), (-.03, .12), (.014, .13)], 10, "steel")      # a round lamp deep in the room, not a strip: strips cut by the frame read as letters
    for x0, x1, y0, y1, o in ((-a - .16, a + .16, h, h + .18, .14), (-a - .16, -a, 0, h, .10), (a, a + .16, 0, h, .10)): m.box((x0, y0, -o), (x1, y1, .02), .03, style="clean", skip="s")
    if sill: m.prism([(-.15, -.10), (-.15, -.04), (-.01, .03), (.02, .03), (.02, -.16)], "x", -a - .2, a + .2, style="clean"); streaks(m, 0, -.16, -.004, 0, a, 1.3, 6)
    for q in np.linspace(-a, a, max(2, round(w / .55)) + 1): m.box((q - .022, 0, -.05), (q + .022, h, -.012), 0, "steel", skip="s")
    for q in (0, h - .04): m.box((-a, q, -.052), (a, q + .04, -.012), 0, "steel", skip="s")
    for q in np.linspace(-a, a, bars + 2)[1:-1] if bars else (): m.tube([(q, -.02, -.08), (q, h + .02, -.08)], .014, 5, "steel")
    if shut:
        t = h * shut; m.box((-a + .01, h - t, -.075), (a - .01, h, -.055), 0, "steel", skip="s")
        for q in np.arange(h - t + .06, h, .11): m.box((-a + .01, q, -.092), (a - .01, q + .035, -.07), .008, "steel", near=True, skip="s")
    m.pop()


def pipe(m, path, r=.06, joints=2.4, mat="steel", sides=8, clip=True):
    """A pipe with thicker sleeves at its joints and clips to the wall."""
    P = [np.asarray(p, float) for p in path]; m.tube(P, r, sides, mat)
    for a, b in zip(P, P[1:]):
        L = np.linalg.norm(b - a); t = (b - a) / max(L, 1e-6)
        for u in np.arange(joints * .5, L - .05, joints): c = a + t * u; m.tube([c - t * r * 1.3, c + t * r * 1.3], r * 1.35, sides, mat, near=r < .05)
    for q in P[1:-1]: m.tube([q - (0, r * .2, 0), q + (0, r * .2, 0)], r * 1.3, sides, mat, True) if clip else None


def bundle(m, paths, r=.05, clamps=(), mat="cable"):
    """Several lines side by side; clamps: (point, half size) of the bars that hold them."""
    for p in paths: m.tube(p, r, 6, mat)
    for (x, y, z), (a, b, c) in clamps: m.box((x - a, y - b, z - c), (x + a, y + b, z + c), .012, "steel", skip="")


def ties(m, axis, at, side, u0, u1, y0, y1, du=1.3, dy=1.25):
    """The marks of the shutter's ties: small dark holes in rows, seen from near."""
    for u in np.arange(u0 + du / 2, u1, du):
        for y in np.arange(y0 + dy / 2, y1, dy):
            p = [(u + a, y + b, at + side * .006) if axis == "z" else (at + side * .006, y + b, u + a) for a, b in ((-.028, 0), (0, -.028), (.028, 0), (0, .028))]; m.face(p, (0, 0, side) if axis == "z" else (side, 0, 0), "seal", near=True)


def hoist(m, x, y, z, yaw=0, w=1.3):
    """An electric hoist: bed, grooved drum with rope, gear case, motor with fins, hand wheel."""
    m.push(x, y, z, yaw); a = w / 2
    for q in (-.36, .36): m.box((-a - .5, 0, q - .07), (a + .7, .16, q + .07), .02, "steel", skip="")
    for sg in (-1, 1): m.prism([(-.34, .14), (.34, .14), (.13, .86), (-.13, .86)], "x", sg * a - .05, sg * a + .05, "steel")
    g = [(-a + .06, 0), (-a + .06, .42), (-a + .12, .42), (-a + .12, .27)] + [q for i in range(7) for q in ((-a + .14 + (w - .28) * i / 7, .27), (-a + .14 + (w - .28) * (i + .5) / 7, .31))] + [(a - .12, .27), (a - .12, .42), (a - .06, .42), (a - .06, 0)]; m.lathe((0, .62, 0), "x", g, 16, "steel")
    m.box((a + .08, .12, -.34), (a + .46, .98, .34), .1, "hull", base=-3, skip=""); m.lathe((a + .27, .62, -.34), "z", [(-.08, 0), (-.08, .2), (.02, .24)], 12, "steel"); m.lathe((-a - .1, .56, 0), "x", [(-.62, 0), (-.62, .16), (-.55, .21), (-.08, .21), (-.02, .1)], 12, "hull", base=-3)
    for k in range(8): t = k * math.tau / 8; m.box((-a - .62, .56 + .2 * math.sin(t) - .012, .2 * math.cos(t) - .012), (-a - .22, .56 + .25 * math.sin(t) + .012, .25 * math.cos(t) + .012), 0, "steel", near=True, skip="")
    m.tube([(a + .52, .62 + .3 * math.sin(t), .3 * math.cos(t)) for t in np.linspace(0, math.tau, 13)[:-1]], .018, 5, "steel", closed=True); m.tube([(a + .4, .62, 0), (a + .54, .62, 0)], .03, 6, "steel"); m.pop()


def tide_signal(m, x, y, z, h=6.0, yaw=0, balls=(0.62, .8), lit=True):
    """The mast that tells the road how the tide runs, as harbours did it: a yard with two baskets hung from it, a lamp at the head, stays."""
    m.push(x, y, z, yaw); m.box((-.28, 0, -.28), (.28, .12, .28), .03, "steel"); m.tube([(0, .1, 0), (0, h * .55, 0)], .075, 8, "steel"); m.tube([(0, h * .53, 0), (0, h, 0)], .05, 7, "steel"); a = 1.15; yy = h * .86; m.tube([(-a, yy, 0), (a, yy, 0)], .035, 6, "steel")
    for sg in (-1, 1): m.tube([(sg * a * .9, yy, 0), (0, h * .97, 0)], .012, 4, "steel"); m.tube([(0, h * .8, 0), (sg * 1.3, .05, 1.1)], .012, 4, "steel"); m.tube([(0, h * .8, 0), (sg * 1.3, .05, -1.1)], .012, 4, "steel")
    for sg, f in zip((-1, 1), balls):
        c = np.array([sg * a * .82, yy - .2 - (h * .6) * (1 - f), 0]); m.tube([(c[0], yy, 0), tuple(c + (0, .3, 0))], .008, 4, "cable"); r = .30
        for k in range(4): t = k * math.pi / 4; m.tube([c + (r * math.cos(t) * math.cos(u), r * math.sin(u), r * math.sin(t) * math.cos(u)) for u in np.linspace(0, math.tau, 11)[:-1]], .014, 4, "steel", closed=True)
        for e in (-.5, 0, .5): m.lathe(tuple(c), "y", [(e * r - .012, math.sqrt(1 - e * e) * r), (e * r + .012, math.sqrt(1 - e * e) * r + .006), (e * r + .012, math.sqrt(1 - e * e) * r - .02)], 12, "steel")
    m.lathe((0, h, 0), "y", [(0, .1), (.03, .13), (.05, .1), (.26, .1), (.28, .15), (.36, .03), (.37, 0)], 10, "steel"); lit and m.lathe((0, h + .06, 0), "y", [(0, .105), (.18, .105)], 10, "lamp"); m.pop()


def boom(m, x, y, z, yaw=0, L=7.0, up=58):
    """A toll boom that stands open: a lattice arm on a cast post, its weight box at the short end. The arm lies along +X of its frame."""
    m.push(x, y, z, yaw); m.box((-.3, 0, -.3), (.3, 1.2, .3), .06, base=0); m.box((-.2, 1.15, -.17), (.2, 1.3, .17), .02, "steel")
    for sg in (-1, 1): m.box((-.16, 1.25, sg * .2 - .025), (.16, 1.85, sg * .2 + .025), .02, "steel", skip="")
    a = math.radians(up); d, n = np.array([math.cos(a), math.sin(a), 0]), np.array([-math.sin(a), math.cos(a), 0]); o = np.array([0, 1.68, 0]); q = lambda u, v, w=0.0: o + d * u + n * v + np.array([0, 0, w]); m.tube([q(0, 0, -.27), q(0, 0, .27)], .05, 8, "steel"); s = lambda u: .16 * (1 - .55 * max(u, 0) / L)
    for v in (-1, 1): m.tube([q(-1.1, v * .16), q(0, v * .16), q(L, v * s(L))], .032, 6, "steel")
    n_ = 12
    for i in range(n_): u0, u1 = L * i / n_, L * (i + 1) / n_; v = 1 if i % 2 else -1; m.tube([q(u0, v * s(u0)), q(u1, -v * s(u1))], .014, 4, "steel")
    P = [q(-1.45, -.34), q(-.75, -.34), q(-.75, .34), q(-1.45, .34)]; S = K.Pile()
    for w in (-1, 1): S.add([p + (0, 0, w * .2) for p in P], (0, 0, w), [(0, .1), (.2, .1), (.2, .3), (0, .3)])
    for i in range(4): e = unit((P[i] + P[(i + 1) % 4]) / 2 - sum(P) / 4); S.add([P[i] + (0, 0, -.2), P[(i + 1) % 4] + (0, 0, -.2), P[(i + 1) % 4] + (0, 0, .2), P[i] + (0, 0, .2)], e, [(0, .1), (.2, .1), (.2, .2), (0, .2)])
    S.put(m, "steel"); m.tube([q(L, 0), q(L, 0) + (.02, -1.4, 0)], .008, 4, "cable"); m.pop()


# --- Rooms -----------------------------------------------------------------------------------------------------------------------
def bunk(m, x, y, z, yaw=0, L=1.95, w=.72, tiers=2, made=(1, 0)):
    """A steel bunk along X with its back at +Z: posts, lee boards, a thin mattress, a blanket thrown back."""
    m.push(x, y, z, yaw); a = L / 2; H = .45 + (tiers - 1) * .95 + .55
    for sx in (-1, 1):
        for sz in (-w, 0): m.tube([(sx * a, 0, sz), (sx * a, H, sz)], .022, 6, "steel")
        for k in range(tiers): m.tube([(sx * a, .45 + k * .95 + .28, -w), (sx * a, .45 + k * .95 + .28, 0)], .016, 5, "steel")
    for k in range(tiers):
        t = .40 + k * .95; m.box((-a, t - .04, -w), (a, t + .02, 0), .01, "steel", skip="")
        for sz in (-w - .012, 0): m.box((-a, t - .03, sz), (a, t + .16, sz + .014), .004, "steel", skip="")
        g = np.random.default_rng(int(abs(x * 97 + k * 13)) + 3); xs = np.linspace(-a + .05, a - .05, 9); zs = np.linspace(-w + .04, -.04, 5); Y = t + .10 + g.uniform(-.012, .012, (9, 5)); Y[:, [0, -1]] -= .035
        if made[k % len(made)]: Y[3:] += .03 + g.uniform(0, .045, (6, 5)); Y[:2] += .07
        cloth(m, xs, zs, Y, "rubber")
    m.pop()


def cloth(m, xs, zs, Y, mat="rubber"):
    """A soft sheet over a grid of heights."""
    P = np.stack(np.broadcast_arrays(np.asarray(xs)[:, None], Y, np.asarray(zs)[None, :]), -1); N = K.norm(np.cross(np.gradient(P, axis=1), np.gradient(P, axis=0))); N *= np.sign(N[..., 1:2] + 1e-9); a = K.Pile(); ni, nj = Y.shape
    for i in range(ni - 1):
        for j in range(nj - 1): c = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]; a.add([P[q] for q in c], np.stack([N[q] for q in c]), [(P[q][0] / 2, P[q][2] / 2) for q in c])
    a.put(m, mat)


def shelf(m, x, y, z, yaw=0, w=1.4, d=.14, n=2, gap=.34, seed=1):
    """Wall shelves with a lip, on brackets, and what is left on them: books on their side, tins, a coil of line. No deeper than a hand."""
    g = np.random.default_rng(seed); m.push(x, y, z, yaw); a = w / 2
    for k in range(n):
        t = k * gap; m.box((-a, t, -d), (a, t + .022, 0), .004, "steel", skip=""); m.box((-a, t + .02, -d), (a, t + .05, -d + .01), 0, "steel", skip="", near=True)
        for q in (-a + .12, a - .12): m.prism([(0, t), (-d + .02, t), (0, t - .12)], "x", q - .012, q + .012, "steel")
        u = -a + .06
        while u < a - .15:
            c = g.uniform()
            if c < .3: u += g.uniform(.1, .4); continue
            if c < .62:                                              # ledgers and pilot books, some leaning
                for _ in range(int(g.integers(2, 7))):
                    b, h = g.uniform(.022, .05), g.uniform(.16, .24)
                    if u + b > a - .03: break
                    m.box((u, t + .022, -d + .015), (u + b, t + .022 + h, -.012), .003, ("hull", "rubber", "weed", "cast")[int(g.integers(4))], base=-3, skip="", near=True); u += b + .003
                u += .05
            elif c < .85: r, h = g.uniform(.035, .055), g.uniform(.08, .16); m.lathe((u + r, t + .022, -d / 2), "y", [(0, r), (h, r), (h, r * .9), (h - .008, 0)], 10, "steel", True); u += 2 * r + g.uniform(.01, .1)
            else: r = .055; [m.tube([(u + r + r * math.cos(e), t + .035 + .022 * i, -d / 2 + r * math.sin(e)) for e in np.linspace(0, math.tau, 9)[:-1]], .011, 4, "cable", True, closed=True) for i in range(3)]; u += .16
    m.pop()


def locker(m, x, y, z, yaw=0, n=3, w=.42, h=1.85, d=.42, ajar=()):
    """A row of steel lockers with louvres and legs; some doors stand open. Needs a solid: it is as deep as `d`."""
    m.push(x, y, z, yaw); a = n * w / 2; m.box((-a, .12, -d), (a, h, 0), .012, "steel", skip=""); m.box((-a, 0, -d + .05), (a, .12, -.03), 0, "seal")
    for i in range(n):
        u0, u1 = -a + i * w + .012, -a + (i + 1) * w - .012
        if i in ajar:
            m.face([(u0 + .02, .16, -d - .002), (u1 - .02, .16, -d - .002), (u1 - .02, h - .04, -d - .002), (u0 + .02, h - .04, -d - .002)], (0, 0, -1), "seal"); m.push(u0, 0, -d, 70); m.box((0, .15, -.02), (w - .03, h - .03, .0), .004, "steel", skip=""); m.pop(); m.box((u0 + .04, h * .74, -d - .004), (u1 - .04, h * .74 + .02, -d + .01), 0, "steel", near=True); continue
        m.box((u0, .15, -d - .018), (u1, h - .03, -d + .002), .006, "steel", skip="s"); [m.box((u0 + .08, y_, -d - .022), (u1 - .08, y_ + .014, -d - .016), 0, "seal", near=True) for y_ in (h - .22, h - .27, h - .32, .30, .35)]; m.box((u1 - .07, h * .52, -d - .04), (u1 - .045, h * .52 + .13, -d - .015), .004, "steel", near=True, skip="")
    m.pop()


def stove(m, x, y, z, yaw=0, top=2.6, out=.45):
    """A small iron stove with a door, on three legs, its pipe up and out through the wall behind (+Z)."""
    m.push(x, y, z, yaw)
    for t in (.6, 2.7, 4.7): m.tube([(.16 * math.cos(t), .2, .16 * math.sin(t)), (.22 * math.cos(t), 0, .22 * math.sin(t))], .02, 5, "steel")
    m.lathe((0, 0, 0), "y", [(.18, 0), (.18, .19), (.24, .23), (.62, .21), (.66, .25), (.69, .25), (.70, 0)], 16, "steel"); m.box((-.1, .32, -.25), (.1, .5, -.2), .02, "steel", skip=""); m.box((-.05, .36, -.256), (.05, .38, -.248), 0, "seal"); m.tube([(0, .68, 0), (0, top, 0), (0, top + .1, out)], .06, 8, "steel"); m.lathe((0, .70, 0), "y", [(0, 0), (.02, .1), (.14, .09), (.17, .05), (.19, 0)], 12, "steel", True); m.pop()


def dial(m, x, y, z, yaw=0, r=.24, a=2.1):
    """A tide clock: one hand, twelve marks, no figures."""
    m.push(x, y, z, yaw); m.lathe((0, 0, 0), "z", [(-.10, r * .92), (-.12, r), (-.02, r * 1.08), (0, r * 1.08)], 22, "steel"); m.lathe((0, 0, 0), "z", [(-.085, 0), (-.085, r * .94)], 22, "cast")
    for k in range(12): t = k * math.tau / 12; c, s = math.cos(t), math.sin(t); m.face([(c * r * f - s * .006 * e, s * r * f + c * .006 * e, -.088) for f, e in ((.74, -1), (.88, -1), (.88, 1), (.74, 1))], (0, 0, -1), "seal")
    c, s = math.cos(a), math.sin(a); m.face([(-s * .012 - c * .05, c * .012 - s * .05, -.092), (s * .012 - c * .05, -c * .012 - s * .05, -.092), (c * r * .8, s * r * .8, -.092)], (0, 0, -1), "seal"); m.lathe((0, 0, 0), "z", [(-.1, 0), (-.1, .018), (-.085, .018)], 8, "steel"); m.pop()


def hooks(m, x, y, z, yaw=0, w=1.2, n=7, seed=2):
    """A board of hooks, some with keys, a line or a net on them."""
    g = np.random.default_rng(seed); m.push(x, y, z, yaw); m.box((-w / 2, -.05, -.025), (w / 2, .06, 0), .006, "steel", skip="")
    for q in np.linspace(-w / 2 + .08, w / 2 - .08, n):
        m.tube([(q, .02, -.02), (q, -.03, -.05), (q, -.04, -.07), (q, .0, -.085)], .006, 4, "steel", True); k = g.uniform()
        if k < .3: m.tube([(q + .03 * math.cos(t), -.07 + .03 * math.sin(t), -.065) for t in np.linspace(0, math.tau, 8)[:-1]], .004, 3, "steel", True, closed=True); [m.box((q - .02 + i * .016, -.17, -.07 + i * .004), (q - .008 + i * .016, -.09, -.066 + i * .004), 0, "steel", near=True, skip="") for i in range(3)]
        elif k < .65: r = g.uniform(.13, .2); [m.tube([(q + r * .55 * math.cos(t) + .01 * i, -.04 - r + r * math.sin(t), -.055 - .016 * (i % 2)) for t in np.linspace(0, math.tau, 13)[:-1]], .011, 4, "cable", True, closed=True) for i in range(4)]
    m.pop()


def streaks(m, x, y, z, yaw=0, half=1.0, l=1.5, n=6):
    """What the rain has carried down from an edge: narrow lines, close together in places, most of them short."""
    m.push(x, y, z, yaw); g = m.rng; mid = g.uniform(-half, half, 3); K.runs(m, [((min(half, max(-half, mid[i % 3] + g.normal(0, .07))), 0, 0), (0, 0, -1), l * g.uniform(.15, 1) ** 1.4, g.uniform(.012, .045)) for i in range(n)]); m.pop()


def leak(m, x, y, z, yaw=0, l=1.4, w=.2):
    """Rust that comes out of a seam and runs down a wall."""
    streaks(m, x, y, z, yaw, w, l, 9)


# --- What tells one room from the next, and what people put down ------------------------------------------------------------------
kit.MATERIALS.setdefault("timber", (2, 2)); kit.MATERIALS.setdefault("cabin", (4, 4)); kit.PLAIN.setdefault("sailcloth", dict(color=(.043, .040, .033), rough=.95))


def lining(m, x, y, z, yaw, w, h, mat="timber", cap=True, gone=(), t=.03, seam=1.2):
    """A wall's lining, standing boards or painted plates: `w` wide round x, from y up. gone: boards (0..1 along it) that were burnt or fell."""
    m.push(x, y, z, yaw); a = w / 2
    if mat == "timber":
        n = max(2, round(w / .25)); o = m.rng.uniform()
        for i in range(n):
            f = (i + .5) / n
            if any(abs(f - g) < .5 / n + 1e-6 for g in gone): continue
            u0, u1 = -a + w * i / n + .004, -a + w * (i + 1) / n - .004; e = t + m.rng.uniform(0, .008); y1 = h - m.rng.uniform(0, .012); k = m.rng.integers(8) / 8; P = [(u0, 0, -e), (u1, 0, -e), (u1, y1, -e), (u0, y1, -e)]
            m.raw(P, [(0, 0, -1)] * 4, [(o + f * 7, k + .008), (o + f * 7, k + .117), (o + f * 7 + h / 2, k + .117), (o + f * 7 + h / 2, k + .008)], [0, 2, 1, 0, 3, 2], "timber")
        m.face([(-a, 0, -.006), (a, 0, -.006), (a, h, -.006), (-a, h, -.006)], (0, 0, -1), "seal"); m.box((-a, .02, -t - .03), (a, .12, 0), .004, "timber", skip="s")
    else:
        for i in range(max(1, round(w / seam))): n = max(1, round(w / seam)); m.box((-a + w * i / n + .004, 0, -t), (-a + w * (i + 1) / n - .004, h, 0), .006, mat, skip="s", base=0 if mat == "cabin" else -3); [m.lathe((-a + w * (i + e) / n + (.05 if not e else -.05), q, -t), "z", [(-.012, 0), (-.010, .014), (0, .018)], 6, "steel", True) for e in (0, 1) for q in np.arange(.12, h, .32)]
    if cap: m.box((-a, h - .01, -t - .035), (a, h + .05, 0), .006, "timber" if mat == "timber" else "steel", skip="s")
    m.pop()


def boards(m, x0, x1, z0, z1, y, along="x", gap=.007, near=False, gone=.0):
    """Walking boards on the floor, each a little out of line."""
    n = max(1, round((z1 - z0 if along == "x" else x1 - x0) / .24)); w = (z1 - z0 if along == "x" else x1 - x0) / n
    for i in range(n):
        if m.rng.uniform() < gone: continue
        c = i * w + w / 2; e, f = m.rng.uniform(-.05, .05, 2); q = (lambda u, v, h_: (u, h_, v)) if along == "x" else (lambda u, v, h_: (v, h_, u)); a0, a1, b = (x0 + e, x1 + f, z0 + c) if along == "x" else (z0 + e, z1 + f, x0 + c); m.box(q(a0, b - w / 2 + gap, y), q(a1, b + w / 2 - gap, y + .045 + m.rng.uniform(0, .008)), 0, "timber", skip="b", near=near) if along == "x" else _plank(m, b, w - 2 * gap, a0, a1, y, y + .045 + m.rng.uniform(0, .008), near)
    return y + .05


def _plank(m, x, w, z0, z1, y0, y1, near):
    """A board along z: the grain of `timber` runs along u."""
    m.push(x, 0, (z0 + z1) / 2, 90); L = (z1 - z0) / 2; m.box((-L, y0, -w / 2), (L, y1, w / 2), 0, "timber", skip="b", near=near); m.pop()


def pendant(m, x, y, z, top, size=.24, cage=False):
    """A bell lamp that hangs from a slab at `top`; its light is a s.lamp with mount="none" at the same place."""
    m.tube([(x, top, z), (x, y + .2, z)], .012, 5, "cable"); m.lathe((x, top, z), "y", [(0, .09), (-.05, .07), (-.06, 0)], 10, "steel"); m.lathe((x, y, z), "y", [(.24, 0), (.24, .05), (.10, .07), (.05, size * .55), (-.05, size), (-.075, size), (.03, size * .5), (.05, 0)], 16, "steel"); m.lathe((x, y, z), "y", [(-.07, 0), (-.06, .04), (.02, .065), (.05, .05)], 10, "lamp")
    if cage: [m.tube([(x + math.cos(t) * size, y - .06, z + math.sin(t) * size), (x + math.cos(t) * size * .6, y - .17, z + math.sin(t) * size * .6), (x, y - .2, z)], .008, 4, "steel", True) for t in np.arange(0, 6.2, 1.05)]


def lantern(m, x, y, z, hook=None, lit=True):
    """A storm lantern: a wire handle, a glass between two iron caps."""
    m.lathe((x, y, z), "y", [(0, 0), (0, .085), (.05, .09), (.07, .06), (.075, 0)], 10, "steel"); m.lathe((x, y, z), "y", [(.24, 0), (.24, .06), (.29, .05), (.33, .03), (.34, 0)], 10, "steel"); m.lathe((x, y, z), "y", [(.07, .045), (.13, .06), (.19, .055), (.245, .04)], 10, "lamp" if lit else "seal"); [m.tube([(x + sg * .075, y + .05, z), (x + sg * .09, y + .15, z), (x + sg * .06, y + .26, z)], .007, 4, "steel", True) for sg in (-1, 1)]; m.tube([(x - .08, y + .2, z), (x - .06, y + .4, z), (x, y + .45, z), (x + .06, y + .4, z), (x + .08, y + .2, z)], .005, 4, "steel", True)
    if hook: m.tube([(x, y + .43, z), (x, hook, z)], .006, 4, "steel")


def suitcase(m, x, y, z, yaw=0, w=.62, h=.42, d=.2, lie=False, mat="hull", straps=True, tip=0.0):
    """Somebody's case: edges bound, two straps, a handle."""
    from causeway import lean
    lean(m, x, y, z, yaw, 90 if lie else tip, 0); o = d / 2 if lie else 0
    if lie: m.push(0, 0, -o - .0, 0)
    a = w / 2; m.box((-a, 0, -d / 2), (a, h, d / 2), .022, mat, skip="", base=-3); m.box((-a - .004, h * .0, -.012), (a + .004, h + .004, .012), 0, "seal", skip="")
    if straps: [m.box((q - .02, -.004, -d / 2 - .006), (q + .02, h + .006, d / 2 + .006), 0, "rubber" if mat != "rubber" else "timber", skip="", near=True) for q in (-a * .55, a * .55)]
    m.tube([(-.07, h, 0), (-.06, h + .045, 0), (.06, h + .045, 0), (.07, h, 0)], .011, 5, "seal", True); [m.box((q - .03, h - .05, -d / 2 - .012), (q + .03, h - .01, -d / 2), 0, "steel", near=True, skip="s") for q in (-a * .3, a * .3)]
    if lie: m.pop()
    m.pop()


def sack(m, x, y, z, r=.26, h=.5, yaw=0.0, mat="sailcloth"):
    """A kit bag or a bundle, slumped, its neck tied: cloth, so nothing about it is round."""
    g = m.rng; m.push(x, y, z, yaw); prof = [(0, .55), (.04, .92), (.16, 1.08), (.36, 1.02), (.56, .86), (.72, .56), (.80, .20), (.86, .22), (.97, .40), (1.0, .10)]; n = 24; ph = g.uniform(0, 6.28, 4); lx, lz = g.uniform(-.25, .25, 2) * r; P = np.zeros((len(prof), n + 1, 3))
    for i, (v, q) in enumerate(prof):
        fold = (.045 + .30 * max(0, v - .35)) * (.35 + .65 * min(1, v * 5))
        for k in range(n + 1): t = (k % n) * math.tau / n; f = r * q * (1 + .13 * math.sin(2 * t + ph[0]) + .07 * math.sin(3 * t + ph[1] + v * 3) + fold * (abs(math.sin(3.5 * t + ph[2] + v * .9)) - .6) * 1.5 + .05 * math.sin(v * 17 + 2 * t + ph[3]) * (0 < i < 6)); P[i, k] = (f * math.cos(t) * 1.12 + lx * v * v * 2, max(0, h * v + (.03 * h * math.sin(3 * t + ph[1]) if 0 < i < 7 else 0)), f * math.sin(t) * .9 + lz * v * v * 2)
    N = K.norm(np.cross(np.gradient(P, axis=0), np.gradient(P, axis=1))); c = P.mean(1, keepdims=True); N *= np.where(((P - c) * N).sum(-1, keepdims=True) < 0, -1, 1); I = []; Q = P.reshape(-1, 3); M = N.reshape(-1, 3)
    for i in range(len(prof) - 1):
        for k in range(n):
            for q in ((i * (n + 1) + k, i * (n + 1) + k + 1, (i + 1) * (n + 1) + k + 1), (i * (n + 1) + k, (i + 1) * (n + 1) + k + 1, (i + 1) * (n + 1) + k)): I += q if np.cross(Q[q[1]] - Q[q[0]], Q[q[2]] - Q[q[0]]) @ M[q[0]] > 0 else q[::-1]
    m.raw(Q, M, np.c_[Q[:, 0] + Q[:, 2], Q[:, 1]] / 2, I, mat); m.tube([(lx * 1.35 + r * .25 * math.cos(t), h * .81, lz * 1.35 + r * .22 * math.sin(t)) for t in np.linspace(0, math.tau, 9)[:-1]], .012, 4, "cable", True, closed=True); m.pop()


def boots(m, x, y, z, yaw=0, fallen=False):
    """A pair of sea boots, one a little turned."""
    for i, (q, a) in enumerate(((-.09, 4), (.1, -13))):
        m.push(x, y, z, yaw); m.push(q, 0, i * .05, a); m.prism([(-.17, 0), (.1, 0), (.1, .1), (.06, .34 + .02 * i), (-.06, .36), (-.07, .11), (-.16, .08)] if not (fallen and i) else [(-.2, 0), (.2, 0), (.2, .1), (-.08, .12), (-.1, .24), (-.2, .24)], "x", -.05, .05, "rubber"); m.pop(); m.pop()


def handcart(m, x, z, yaw=0, y=0.0, load=True):
    """A two-wheeled cart, its shafts on the ground, what its owner would not leave still on it. Needs a solid: 1.0 x 2.2, 1.2 high."""
    from causeway import lean
    m.push(x, y, z, yaw); lean(m, 0, .56, 0, 0, -13, 0)                        # shafts toward -Z
    m.box((-.44, -.04, -.75), (.44, .02, .8), 0, "timber", skip="")
    for sg in (-1, 1): m.box((sg * .46 - .03, -.10, -1.55), (sg * .46 + .03, .0, .82), .01, "timber", skip=""); m.box((sg * .45 - .012, .02, -.75), (sg * .45 + .012, .26, .8), 0, "timber", skip="b"); [m.box((sg * .475 - .02, -.08, q - .025), (sg * .475 + .02, .30, q + .025), 0, "steel", skip="b") for q in (-.7, 0, .74)]
    m.tube([(-.46, -.05, -1.5), (.46, -.05, -1.5)], .02, 6, "steel"); m.box((-.44, .02, .77), (.44, .24, .8), 0, "timber", skip="b")
    if load:
        suitcase(m, -.12, .02, .45, 4, .7, .46, .24, mat="hull"); suitcase(m, .05, .02, .16, -5, .62, .4, .2, mat="timber", straps=False); suitcase(m, -.1, .02, -.12, 2, .56, .36, .18, mat="rubber", tip=-14); sack(m, .18, .02, -.42, .21, .46); m.tube([(-.47, .2, .3), (-.3, .52, .3), (.2, .5, .32), (.47, .2, .3)], .011, 4, "cable")
        P = np.array([[(-.42 + .84 * i / 5, .47 + .05 * math.sin(i * 1.7 + j) - (.20 if i in (0, 5) else 0) - (.10 if j in (0, 3) else 0), .2 + .56 * j / 3) for j in range(4)] for i in range(6)]); cloth(m, P[:, 0, 0], P[0, :, 2], P[..., 1], "sailcloth")
    m.pop()
    for sg in (-1, 1):                                                 # spoked wheels, iron tyres
        c = (sg * .57, .43, .12); m.lathe(c, "x", [(-.03, .39), (-.03, .43), (.03, .43), (.03, .39), (-.03, .39)], 20, "steel"); m.lathe(c, "x", [(-.07, 0), (-.07, .06), (.07, .06), (.07, 0)], 8, "steel"); [m.tube([(c[0], c[1], c[2]), (c[0], c[1] + .4 * math.sin(t), c[2] + .4 * math.cos(t))], .015, 4, "timber") for t in np.arange(.2, 6.3, math.tau / 10)]
    m.tube([(-.56, .43, .12), (.56, .43, .12)], .025, 6, "steel"); m.pop()


def bicycle(m, x, z, yaw=0, y=0.0, tip=7):
    """Leant against a wall behind it (+Z), its tyres gone flat, wrack in the spokes."""
    from causeway import lean
    lean(m, x, y, z, yaw, tip, 0); r = .33
    for u in (-.52, .52):
        m.tube([(u + r * math.cos(t), r + r * math.sin(t), 0) for t in np.linspace(0, math.tau, 19)[:-1]], .018, 5, "rubber", closed=True); [m.tube([(u, r, 0), (u + r * math.cos(t), r + r * math.sin(t), 0)], .004, 3, "steel", True) for t in np.arange(0, 6.2, .52)]
    A, B, C, D_, E = (-.52, r, 0), (-.08, .30, 0), (-.2, .80, 0), (.36, .82, 0), (.52, r, 0)
    for p, q in ((A, B), (A, C), (B, C), (C, D_), (B, D_), (D_, E)): m.tube([p, q], .015, 5, "steel")
    m.tube([(.36, .82, 0), (.33, .98, 0)], .014, 5, "steel"); m.tube([(.24, 1.0, -.24), (.36, .99, -.12), (.34, .98, 0), (.36, .99, .10), (.28, 1.0, .16)], .012, 5, "steel"); m.box((-.33, .90, -.06), (-.1, .95, .06), .02, "rubber", skip=""); m.tube([(-.2, .8, 0), (-.22, .92, 0)], .013, 4, "steel"); m.lathe((-.08, .30, 0), "z", [(-.03, 0), (-.03, .09), (-.02, .09), (-.02, 0)], 12, "steel"); m.box((-.75, .70, -.08), (-.36, .72, .08), 0, "steel", skip=""); m.pop()


def pigeonholes(m, x, y, z, yaw=0, w=1.8, h=1.1, d=.14, nx=9, ny=6, seed=5):
    """An office rack on a wall: small open boxes, papers and keys left in a few."""
    g = np.random.default_rng(seed); m.push(x, y, z, yaw); a = w / 2; m.box((-a, 0, -.012), (a, h, 0), 0, "seal", skip="s"); m.box((-a - .03, -.03, -d), (a + .03, 0, 0), .004, "timber", skip="s"); m.box((-a - .03, h, -d), (a + .03, h + .03, 0), .004, "timber", skip="s")
    for i in range(nx + 1): u = -a + w * i / nx; m.box((u - .009, 0, -d), (u + .009, h, 0), 0, "timber", skip="sbt")
    for j in range(1, ny): v = h * j / ny; m.box((-a, v - .008, -d + .005), (a, v + .008, 0), 0, "timber", skip="swe")
    for i in range(nx):
        for j in range(ny):
            if g.uniform() > .42: continue
            u, v = -a + w * (i + .5) / nx, h * j / ny + .008; q = g.uniform(.03, .11); m.box((u - w / nx * .36, v, -d + g.uniform(.01, .05)), (u + w / nx * .36, v + q, -.014), 0, ("cast", "cast", "hull", "rubber")[int(g.integers(4))], skip="sb", near=True, base=-3)
    m.pop()


def sheets(m, x, y, z, yaw=0, w=1.6, h=.8, n=5, seed=3):
    """Papers pinned to a board, curled and stained: nothing on them can be read any more."""
    g = np.random.default_rng(seed); m.push(x, y, z, yaw); m.box((-w / 2, 0, -.02), (w / 2, h, 0), .004, "timber", skip="s")
    for i in range(n):
        u = -w / 2 + w * (i + .5) / n + g.uniform(-.03, .03); a, b = w / n * g.uniform(.34, .46), h * g.uniform(.24, .42); v = h * g.uniform(.5, .55); m.push(u, v, -.024, 0); s_ = math.radians(g.uniform(-4, 4)); r = lambda p, q, o=0.0: (p * math.cos(s_) - q * math.sin(s_), p * math.sin(s_) + q * math.cos(s_), o); m.face([r(-a, -b * .6), r(a, -b * .6), r(a, b), r(-a, b)], (0, 0, -1), "cast", style="clean"); m.face([r(-a, -b, -.05), r(a, -b, -.03), r(a, -b * .6), r(-a, -b * .6)], (0, 0, -1), "cast", style="clean"); m.pop()
    m.pop()


def deposit_boxes(m, x, y, z, yaw=0, w=2.0, h=1.5, d=.14, nx=6, ny=6, seed=9):
    """A wall of small steel doors; some were forced and hang open, black inside."""
    g = np.random.default_rng(seed); m.push(x, y, z, yaw); a = w / 2; m.box((-a - .04, -.04, -d), (a + .04, h + .04, 0), .01, "steel", skip="s", base=-3)
    for i in range(nx):
        for j in range(ny):
            u0, u1, v0, v1 = -a + w * i / nx + .012, -a + w * (i + 1) / nx - .012, h * j / ny + .012, h * (j + 1) / ny - .012; k = g.uniform()
            if k < .2:
                m.face([(u0, v0, -d - .004), (u1, v0, -d - .004), (u1, v1, -d - .004), (u0, v1, -d - .004)], (0, 0, -1), "seal")
                if k < .13: m.push(u0, 0, -d - .004, g.uniform(25, 100)); m.box((0, v0, -.014), ((u1 - u0) * .98, v1, 0), 0, "steel", skip="", near=True); m.pop()
                continue
            m.box((u0, v0, -d - .012), (u1, v1, -d), .003, "steel", skip="s", base=-3); m.lathe((u1 - .05, (v0 + v1) / 2, -d - .012), "z", [(-.012, 0), (-.012, .016), (0, .02)], 7, "seal", True)
    m.pop()


def safe_door(m, x, y, z, yaw=0, w=1.2, h=2.2):
    """A vault door laid back against the wall beside its opening: thick rim, bolts out, a wheel with four spokes. Sticks out 0.15 m."""
    m.push(x, y, z, yaw); a = w / 2; m.box((-a, .03, -.12), (a, h, 0), .02, "hull", base=-3, skip="s"); m.box((-a + .07, .10, -.14), (a - .07, h - .07, -.1), .015, "steel", skip="s")
    for v in np.linspace(.35, h - .3, 5): m.tube([(a - .02, v, -.07), (a + .07, v, -.07)], .028, 8, "steel")
    c = (0, h * .52, -.14); m.tube([(c[0] + .2 * math.cos(t), c[1] + .2 * math.sin(t), -.148) for t in np.linspace(0, math.tau, 17)[:-1]], .014, 5, "steel", closed=True); [m.tube([(0, c[1], -.145), (.2 * math.cos(t), c[1] + .2 * math.sin(t), -.148)], .011, 4, "steel") for t in (.4, 1.97, 3.54, 5.11)]; m.lathe(c, "z", [(-.012, 0), (-.012, .05), (.03, .07)], 12, "steel")
    for v in (.3, h - .35): m.lathe((-a - .02, v, -.06), "y", [(-.12, 0), (-.12, .045), (.12, .045), (.12, 0)], 10, "steel")
    m.pop()


def grille(m, x0, x1, y0, y1, z, gap=.12, hole=None):
    """An iron grille across an opening, along x."""
    for u in np.arange(x0 + gap / 2, x1, gap):
        if hole and hole[0] < u < hole[1]: m.tube([(u, hole[3], z), (u, y1, z)], .010, 5, "steel"); continue
        m.tube([(u, y0, z), (u, y1, z)], .010, 5, "steel")
    for v in (y0 + .03, (y0 + y1) / 2 if not hole else hole[3], y1 - .03): m.box((x0, v - .018, z - .02), (x1, v + .018, z + .02), 0, "steel", skip="")


def line_with(m, a, b, things, sag=.12):
    """A clothes line with a blanket and oilskins hung over it. things: (where 0..1, width, length)."""
    a, b = np.asarray(a, float), np.asarray(b, float); f = lambda t: a + (b - a) * t - (0, sag * 4 * t * (1 - t), 0); m.tube([f(t) for t in np.linspace(0, 1, 7)], .006, 4, "cable"); L = np.linalg.norm(b - a); d = unit(b - a); n = np.array([-d[2], 0, d[0]])
    for t, w, l, mat in things:
        k = 7; us = np.linspace(-w / 2, w / 2, k); top = [f(t + u / L) for u in us]; ph = m.rng.uniform(0, 6)
        for sg, ll in ((1, l), (-1, l * .8)):
            P = np.array([[top[i] + n * sg * (.012 + (.03 + .016 * math.sin(i * 1.3 + ph)) * v) - (0, ll * v * (1 + .05 * math.sin(i + ph)), 0) for v in (0, .15, .55, 1.0)] for i in range(k)]); N = K.norm(np.cross(np.gradient(P, axis=1), np.gradient(P, axis=0))); N *= np.sign((N @ (n * sg))[..., None] + 1e-9)
            for s_ in (1, -1):
                I = []
                for i in range(k - 1):
                    for j in range(3): q = [i * 4 + j, i * 4 + j + 1, i * 4 + j + 5, i * 4 + j + 4]; e = np.cross(P.reshape(-1, 3)[q[1]] - P.reshape(-1, 3)[q[0]], P.reshape(-1, 3)[q[2]] - P.reshape(-1, 3)[q[0]]) @ (n * sg) * s_; q = q if e > 0 else q[::-1]; I += [q[0], q[1], q[2], q[0], q[2], q[3]]
                m.raw(P.reshape(-1, 3) + n * sg * s_ * .002, N.reshape(-1, 3) * s_, P.reshape(-1, 3)[:, [0, 1]] / 2, I, mat)
