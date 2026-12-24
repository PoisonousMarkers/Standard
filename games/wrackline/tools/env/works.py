"""Waterworks: what a place is made of that holds, moves and cleans water. For Outfall, Pumphouse Nine and Settling Ponds.

Three sorts: pieces that stand in the layout (their solid comes with them), looks for those, and shapes for `extras` that hang on
walls or high up. Whatever has no solid stays within 0.15 m of its wall below 2.5 m; ladders begin at 3 m, their lower end is gone.
On a wall, x y z is the point on its face and `yaw` the way it looks (0 = -Z, 90 = -X), as with `dress.junction`.
"""
import math
import numpy as np
import dress as D
import kit
from kit import unit
from causeway import bend, flange as bolted, hollow, loft, octagon
from marigold import bar, rivets
from pieces import bars, frame, links, ragged

def flange(m, at, axis, r, w=.16, out=1.14, bolts=True, mat="steel"):
    """A ring round a pipe; without bolts a simple one, for the many that nobody looks at from near."""
    if bolts and not NEW[0]: return bolted(m, at, axis, r, w, out, bolts, mat)
    m.lathe(at, axis, [(-w / 2, r * .98), (-w / 2, r * out), (w / 2, r * out), (w / 2, r * .98)], (14 if r > .35 else 9) if NEW[0] else 18 if r > .35 else 12, mat)


NEW = [False]                                             # True while Pumphouse Nine or the Ponds are built: machines of the robots' make instead of hand wheels and boards. Outfall keeps its own


ring = lambda r, n, a0=0.0: [(r * math.cos(a0 + k * math.tau / n), r * math.sin(a0 + k * math.tau / n)) for k in range(n)]


# --- Small parts ----------------------------------------------------------------------------------------------------------
def wheel(m, c, axis="y", r=.3, t=.022, near=True, n=11):
    """A hand wheel: rim, three spokes, hub."""
    if NEW[0]: import shells; return shells.drive(m, c, axis, r)
    e = np.eye(3); i = "xyz".index(axis); A, U, V = e[i], e[(i + 1) % 3], e[(i + 2) % 3]; c = np.asarray(c, float)
    m.tube([c + U * a + V * b for a, b in ring(r, n)], t, 4, "steel", near, closed=True)
    for a, b in ring(r, 3, .5): m.tube([c, c + U * a + V * b], t * .75, 4, "steel", near)
    m.lathe(c, axis, [(-.05, 0), (-.05, t * 2.4), (.05, t * 2.4), (.05, 0)], 8, "steel", near)


def headstock(m, x, y, z, up=1.3, h=.75, side=0, r=.32, s=1.0):
    """What lifts a penstock: a cast pillar, its gearbox with a crank wheel, the threaded spindle standing out above."""
    if NEW[0]: import shells; return shells.actuator(m, x, y, z, up, h, side, r, s)
    m.lathe((x, y, z), "y", [(0, .26 * s), (.05, .26 * s), (.05, .2 * s), (.12, .15 * s), (h - .1, .12 * s), (h, .2 * s)], 10); m.box((x - .19 * s, y + h, z - .19 * s), (x + .19 * s, y + h + .3 * s, z + .19 * s), .06, "steel", skip="")
    m.lathe((x, y, z), "y", [(h + .3 * s, .1), (h + .38 * s, .1), (h + .38 * s, .035), (h + up, .035), (h + up, .06), (h + up + .06, .06), (h + up + .06, 0)], 8)
    if side is not None: a = math.radians(side); m.push(x, y + h + .15 * s, z, side); m.tube([(0, 0, -.15 * s), (0, 0, -.3 * s)], .03, 6, "steel", True); wheel(m, (0, 0, -.3 * s), "z", r); m.pop()


def ladder(m, x, y0, z, yaw, h, cage=True, near=False):
    """Steel ladder on a wall from y0 up h, in its cage. y0 no lower than 3 m over what you stand on; a bent stub hangs below."""
    m.push(x, y0, z, yaw)
    for sx in (-.22, .22): bar(m, [(sx, -.35 if sx > 0 else -.1, -.14), (sx, h + .9, -.14)], .012, .06, side=(1, 0, 0))
    for y in np.arange(.1, h + .1, .3): m.tube([(-.22, y, -.14), (.22, y, -.14)], .014, 4, "steel", True)
    for y in np.arange(.2, h, 2.0): [bar(m, [(sx, y, 0), (sx, y, -.14)], .05, .01, near=True) for sx in (-.22, .22)]
    if cage:
        a = np.linspace(-.2, math.pi + .2, 9); C = [(-.36 * math.cos(t), -.2 - .5 * max(0, math.sin(t)) ** .8) for t in a]
        for y in np.arange(.4, h + .8, 1.0): bar(m, [(p, y, q) for p, q in C], .05, .008, side=(0, 1, 0))
        for i in (1, 3, 4, 5, 7): bar(m, [(C[i][0], .4, C[i][1]), (C[i][0], .4 + math.floor(h + .39), C[i][1])], .035, .006, side=(1, 0, 0) if 2 < i < 6 else (0, 0, 1))
    m.pop()


def louvre(m, x, y, z, yaw, w, h, gone=.12, deep=.13):
    """A cooling louvre: a steel surround standing out of the wall, sloping blades, black behind. (x, y) is its middle. Some blades hang."""
    m.push(x, y, z, yaw); W, H = w / 2, h / 2; m.face([(-W, -H, -.012), (W, -H, -.012), (W, H, -.012), (-W, H, -.012)], (0, 0, -1), "seal")
    for a, b in (((-W - .1, -H - .1), (W + .1, -H)), ((-W - .1, H), (W + .1, H + .1)), ((-W - .1, -H), (-W, H)), ((W, -H), (W + .1, H))): m.box((a[0], a[1], -deep), (b[0], b[1], 0), .02, "steel", skip="s", base=-1)
    k = max(1, round(w / 1.5)); cols = [-W + w * i / k for i in range(k + 1)]; n = max(2, round(h / (.34 if NEW[0] else .24)))
    for c in cols[1:-1]: m.box((c - .03, -H, -deep + .01), (c + .03, H, 0), .0, "steel", skip="s", base=-1)
    for a, b in zip(cols, cols[1:]):
        for i in range(n):
            y0 = -H + h * i / n; u = m.rng.uniform(); d = h / n
            if u < gone * .5: continue
            t = m.rng.uniform(-.7, .7) * d * .12 if u < gone else 0; P = [(a + .02, y0 + .02 + t, -deep + .015), (b - .02, y0 + .02 - t, -deep + .015), (b - .02, y0 + d * .85 - t, -.03), (a + .02, y0 + d * .85 + t, -.03)]
            m.face(P, (0, .7, -1), "steel", base=-1); m.face([(p[0], p[1] - .02, p[2]) for p in P], (0, -.7, 1), "steel", base=-1); m.face([P[0], P[1], (P[1][0], P[1][1] - .03, P[1][2]), (P[0][0], P[0][1] - .03, P[0][2])], (0, 0, -1), "steel", base=-1)
    m.pop()


def downpipe(m, x, z, yaw, y1, y0=.25, r=.07, hopper=True, broken=False):
    """Rainwater pipe with its hopper head; `broken`: a length of it has fallen out."""
    m.push(x, 0, z, yaw); c = -r - .012; e = [(y0, y1)] if not broken else [(y0, y0 + (y1 - y0) * .3), (y0 + (y1 - y0) * .52, y1)]
    for a, b in e: m.tube([(0, a, c), (0, b, c)], r, 7, "steel")
    for a, b in e:
        for y in np.arange(a + .6, b, 1.9): m.box((-r - .05, y - .035, c - r * .5), (r + .05, y + .035, 0), .01, "steel", skip="s", near=True); m.lathe((0, y, c), "y", [(-.05, r), (-.05, r * 1.25), (.05, r * 1.25), (.05, r)], 7, "steel", True)
    if broken: m.tube([(0, e[1][0], c), (.05, e[1][0] - .12, c - .02)], r * .9, 7, "steel")
    if hopper: m.prism([(-.24, y1 + .42), (.24, y1 + .42), (.24, y1 + .2), (.09, y1 - .04), (-.09, y1 - .04), (-.24, y1 + .2)], "z", -.3, 0, "steel", base=y1 - 1)
    m.tube([(0, y0 + .02, c), (0, y0 - .1, c - .05)], r, 7, "steel"); m.pop()


def pipe_run(m, path, r=.16, out=(0, -1), step=3.0, sides=12, rings=True, near=False):
    """A pipe along a wall on brackets; `out` (x, z) points away from the wall."""
    P = [np.asarray(p, float) for p in path]; m.tube(bend(P, r * 2.2, 4) if len(P) > 2 else P, r, sides, "steel", near)
    for a, b in zip(P, P[1:]):
        L = np.linalg.norm(b - a); t = (b - a) / L
        if abs(t[1]) > .5: continue
        n = max(1, int(L / step)); o = np.array([out[0], 0, out[1]], float)
        for i in range(n):
            c = a + t * L * (i + .5) / n; w = c - o * (r + .06)
            bar(m, [w - (0, r + .02, 0), c + o * (r + .05) - (0, r + .02, 0)], .07, .05, side=t); bar(m, [w - (0, r + .5, 0), c + o * r * .8 - (0, r + .03, 0)], .05, .04, side=t)
            if rings: flange(m, c + t * L / n * .45, "x" if abs(t[0]) > .7 else "z", r, .1, 1.35, False)


def flap(m, x, y, z, yaw, r=.55, open_=8.0, collar=.1):
    """A round outlet with its flap valve: a flanged collar, a dished iron lid hung on a pin, weed where it weeps. The lid is one
    smooth dish with a bolted rim: rings of another colour on it would read as a target, straps as a face."""
    from pieces import spin
    if NEW[0]:
        import shells; shells.lid(m, x, y, z, yaw, r); m.push(x, y, z, yaw)
        for _ in range(3): hang(m, m.rng.uniform(-r * .6, r * .6), -r * .9, -.05, (0, -1), m.rng.uniform(.08, .25), m.rng.uniform(.3, .8))
        m.pop(); return
    m.push(x, y, z, yaw); m.lathe((0, 0, 0), "z", [(-collar, 0), (-collar, r * .86), (-collar - .02, r * .86), (-collar - .02, r * 1.04), (-collar + .025, r * 1.04), (-collar + .025, r * 1.18), (0, r * 1.18)], 20, "steel"); m.face([(a, b, -collar - .004) for a, b in ring(r * .85, 14)], (0, 0, -1), "seal")
    for a, b in ring(r * 1.11, 12, .26): m.box((a - .018, b - .018, -collar + .002), (a + .018, b + .018, -collar + .03), 0, "steel", near=True, skip="s")
    t = .16 * r; spin(m, 0, r * 1.05, -collar - .03, 0, open_); c = (0, -r * 1.05, 0)
    m.lathe(c, "z", [(-t, 0), (-t * .95, r * .30), (-t * .70, r * .57), (-.022, r * .83), (-.026, r * .87), (-.026, r * .985), (.022, r)], 20, "steel")
    m.lathe(c, "z", [(-t - .035, 0), (-t - .035, .045), (-t - .02, .055), (-t + .01, .055)], 6, "steel", True)                    # the eye it is lifted by
    m.tube([(-.045, -r * 1.05, -t - .02), (-.03, -r * 1.05 - .05, -t - .055), (.03, -r * 1.05 - .05, -t - .055), (.045, -r * 1.05, -t - .02)], .011, 4, "steel", True)
    for sx in (-.3, .3): m.box((sx * r - .035, -r * .34, -.05), (sx * r + .035, .03, .01), .01, "steel", skip="")
    m.pop()
    for sx in (-.3, .3): m.box((sx * r - .05, r * 1.02, -collar - .06), (sx * r + .05, r * 1.24, -collar + .02), .012, "steel", skip="")
    m.tube([(-r * .5, r * 1.12, -collar - .03), (r * .5, r * 1.12, -collar - .03)], .024, 6, "steel")
    for _ in range(5):
        u = m.rng.uniform(-r * .6, r * .6); hang(m, u, -r * .8, -.03, (0, -1), m.rng.uniform(.08, .25), m.rng.uniform(.3, .8))
    m.pop()


def penstock(m, x, y, z, yaw, w, h, top, open_=.0, head=True):
    """A sluice plate in guides on a wall, foot at y: ribs, a spindle up to `top` with its headstock on a bracket."""
    m.push(x, 0, z, yaw); W = w / 2; y0 = y + open_
    m.face([(-W, y, -.01), (W, y, -.01), (W, y + h, -.01), (-W, y + h, -.01)], (0, 0, -1), "seal")
    for sx in (-1, 1): m.box((sx * W - .09, y - .1, -.13), (sx * W + .09, min(top - .2, y + 2 * h), 0), .015, "steel", skip="s", base=y - 1)
    m.box((-W, y0, -.085), (W, y0 + h, -.05), .008, "hull", base=y - 2.5)
    for i in range(3): v = y0 + h * (.12 + .38 * i); m.box((-W + .06, v - .05, -.125), (W - .06, v + .05, -.085), .012, "steel", skip="s", base=y - 1)
    m.box((-.05, y0 + .1, -.115), (.05, y0 + h, -.085), .0, "steel", skip="s", base=y - 1); m.tube([(0, y0 + h * .9, -.1), (0, top, -.1)], .028, 6, "steel")
    for v in np.arange(y0 + h + .8, top - .4, 1.6): m.box((-.12, v - .05, -.14), (.12, v + .05, 0), .01, "steel", skip="s", near=True)
    if head: m.box((-.35, top - .16, -.42), (.35, top, .02), .04, "steel", skip="s"); headstock(m, 0, top, -.1, .9, .35, 0, .3, .8)
    m.pop()


def lattice(m, a, b, h, w=.09, bays=None, posts=True, mat="steel"):
    """A girder between a and b (its bottom chord), h high: flat chords, posts and crossing diagonals."""
    a, b = np.asarray(a, float), np.asarray(b, float); L = np.linalg.norm(b - a); n = bays or max(1, round(L / max(1.2, h * (1.9 if NEW[0] else 1.1)))); t = (b - a) / L; s = unit(np.cross(t, (0, 1, 0))); up = np.array([0, h, 0]); P = [a + (b - a) * i / n for i in range(n + 1)]
    for o in (np.zeros(3), up): bar(m, [a + o, b + o], w * 1.6, w, mat, side=s)
    for i in range(n):
        p, q = (P[i], P[i + 1] + up) if i < n / 2 else (P[i] + up, P[i + 1]); bar(m, [p, q], w * .7, w * .5, mat, side=s)
        if posts and i: bar(m, [P[i], P[i] + up], w * .8, w * .8, mat, side=s)
    for p in (a, b): bar(m, [p, p + up], w * 1.4, w * 1.4, mat, side=s)


def bow(m, a, b, rise, y0=1.0, w=.12, n=8):
    """A bowstring girder: a curved top chord over the deck's edge from a to b, hangers and diagonals."""
    a, b = np.asarray(a, float), np.asarray(b, float); s = unit(np.cross(b - a, (0, 1, 0))); f = np.linspace(0, 1, n + 1); T = [a + (b - a) * u + (0, y0 + (rise - y0) * (1 - (2 * u - 1) ** 2) ** .8 if 0 < u < 1 else y0, 0) for u in f]; B = [a + (b - a) * u for u in f]
    bar(m, T, w * 1.7, w, side=s); bar(m, [a, b], w * 1.5, w, side=s); [bar(m, [p, q], w * .8, w * .8, side=s) for p, q in zip(B, T)]
    for i in range(1, n - 1): bar(m, [B[i], T[i + 1]] if i < n / 2 else [T[i], B[i + 1]], w * .55, w * .4, side=s)


def crest(m, w, out=.16, high=.7, broken=(), rail_=False):
    """A wall's thicker rim (as `dress.coping`), with stretches where it broke off: `broken` are (from, to) along the wall. The
    wall under them stays; a ragged stump and its bars stand there."""
    i = 0 if w["axis"] == "x" else 2; a0, a1 = w["a0"] - out, w["a1"] + out; cut = sorted(broken); runs, a = [], a0
    for u, v in cut: runs.append((a, u)); a = v
    runs.append((a, a1)); T = w["t"] / 2 + out; y0, y1 = w["y1"] - high, w["y1"] + .02
    for a, b in runs:
        if b - a < .1: continue
        for p, q in D.segments(a, b, 5.0):
            lo, hi = np.zeros(3), np.zeros(3); lo[i], hi[i] = p + .01, q - .01; lo[2 - i], hi[2 - i] = w["at"] - T, w["at"] + T; lo[1], hi[1] = y0, y1; m.box(lo, hi, .08, style="clean", skip="")
    for a, b in cut:
        n = max(4, round((b - a) / .4)); tops = y1 - high * np.clip(m.rng.uniform(.35, 1.0, n + 1), 0, .98); tops[0], tops[-1] = y1 - .1, y1 - .08; m.push(*((0, 0, w["at"], 0) if i == 0 else (w["at"], 0, 0, -90)))   # local x runs along the wall
        ragged(m, a, b, -T + .06, T - .06, y0 + .02, tops, "clean"); bars(m, (a + b) / 2, float(tops.min()), 0, max(4, round((b - a) * 3)), .7, (b - a) * .4); m.pop()


def buttresses(m, w, us, side, wide=.8, deep=1.2, head=.72):
    """Draws what `buttress` made solid: raking piers against a wall."""
    P = "x" if w["axis"] == "x" else "z"; f = w["at"] + side * w["t"] / 2; H = w["y1"]
    for u in us: rake(m, P, u, f, side, wide, deep, H * head, w["base"])


def rake(m, axis, u, f, side, wide, deep, h, base=0.0):
    """One raking pier: upright to 2.6 m, then falling back to the wall. (along `axis` at u, from the wall's face f toward side)"""
    y = 2.6; g = f + side * deep; e = f + side * .22; o = [(f, 0), (g, 0), (g, y), (e, h), (f, h)]
    m.prism(o, axis, u - wide / 2, u + wide / 2, base=base); k = lambda t: np.array([0, 0, 0], float) + t
    cap = [(g + side * .05, y - .02), (g + side * .05, y + .12), (e + side * .05, h + .12), (e + side * .05, h - .02)]; m.prism(cap, axis, u - wide / 2 - .05, u + wide / 2 + .05, style="clean")
    q = [(g + side * .1, 0), (g + side * .1, .4), (g, .55), (f, .55), (f, 0)]; m.prism(q, axis, u - wide / 2 - .08, u + wide / 2 + .08, base=base, style="block")
    a, b = ((u - wide / 2, g), (u + wide / 2, g)); a, b = (a, b) if axis == "x" else (a[::-1], b[::-1]); m.weed(a, b, (0, side) if axis == "x" else (side, 0), 0, .5, 4)


def panels(m, w, us, side, y0, y1, wide, kind="blind"):
    """Bays in a big wall: a raised cast surround with cut corners round a darker, set-back field; kind "louvre" fills it."""
    f = w["at"] + side * w["t"] / 2; yaw = (0 if side < 0 else 180) if w["axis"] == "x" else (90 if side < 0 else -90)
    for i, u in enumerate(us):
        x, z = (u, f) if w["axis"] == "x" else (f, u); k = kind if isinstance(kind, str) else kind[i % len(kind)]; m.push(x, 0, z, yaw); W = wide / 2; c, t, d = .4, .22, .14
        O = [(-W, y0), (W, y0), (W, y1 - c), (W - c, y1), (-W + c, y1), (-W, y1 - c)]; s = 1 - 2 * t / wide; my = (y0 + y1) / 2; I = [(p[0] * s, my + (p[1] - my) * (1 - 2 * t / (y1 - y0))) for p in O]
        for j in range(6):
            p, q, a, b = O[j], O[(j + 1) % 6], I[j], I[(j + 1) % 6]; n = (q[1] - p[1], p[0] - q[0]); m.face([(*p, -d), (*q, -d), (*b, -d), (*a, -d)], (0, 0, -1), base=w["base"]); m.face([(*p, 0), (*q, 0), (*q, -d), (*p, -d)], (*n, 0), base=w["base"], style="clean"); m.face([(*a, 0), (*b, 0), (*b, -d), (*a, -d)], (-n[0], -n[1], 0), base=w["base"], style="clean")
        m.pop()
        if k == "louvre": louvre(m, x, my, z, yaw, wide - 2 * t - .24, (y1 - y0) - 2 * t - .24)


def goose(m, x, y, z, h, r, yaw=0, turn=1.1):
    """A swan-necked vent: up, over and down again, with its mouth open and a grid in it."""
    m.push(x, y, z, yaw); m.lathe((0, 0, 0), "y", [(0, r + .45), (.35, r + .45), (.5, r + .2), (.5, r)], 16, "cast"); P = bend([(0, .4, 0), (0, h, 0), (0, h, -turn * 2), (0, h - turn * 1.3, -turn * 2)], turn * .98, 4); n = 11 if r > .6 else 8; m.tube(P, r, n, "steel"); flange(m, (0, .75, 0), "y", r, bolts=False); flange(m, (0, h - turn, 0), "y", r, bolts=False)
    c = np.array([0, h - turn * 1.3, -turn * 2]); m.lathe(c, "y", [(.22, r), (.22, r * 1.12), (-.02, r * 1.12), (-.02, r * .96), (.12, r * .96)], 14); m.face([(c[0] + a, c[1] + .1, c[2] + b) for a, b in ring(r * .96, 14)], (0, -1, 0), "seal")
    for u in (-.5, 0, .5): m.tube([(u * r * 1.6, c[1] + .02, c[2] - r * .8), (u * r * 1.6, c[1] + .02, c[2] + r * .8)], .025, 4, "steel")
    m.pop()


def stack(m, x, z, y, r, h, stays=False, ladder_=None):
    """An exhaust stack on a roof: cast collar, plates with bands, a wider head with slots."""
    m.box((x - r - .5, y - .05, z - r - .5), (x + r + .5, y + .55, z + r + .5), .15, style="clean"); m.lathe((x, y, z), "y", [(.5, r + .22), (.8, r + .22), (.95, r), (h - 1.5, r), (h - 1.5, r * 1.08), (h - 1.35, r * 1.08), (h - 1.35, r)], 20, "steel", base=y)
    for v in np.arange(2.4, h - 2.2, 1.7): m.lathe((x, y, z), "y", [(v, r), (v, r + .05), (v + .14, r + .05), (v + .14, r)], 20, "steel")
    m.lathe((x, y, z), "y", [(h - 1.35, r * .8), (h - .45, r * .8)], 18, "seal"); m.lathe((x, y, z), "y", [(h - .5, r * .7), (h - .45, r * 1.42), (h - .28, r * 1.42), (h, r * .5), (h, 0)], 20, "steel")
    for a, b in ring(r * .98, 10): m.box((x + a - .04, y + h - 1.4, z + b - .04), (x + a + .04, y + h - .4, z + b + .04), 0, "steel", skip="tb")
    if stays: [m.tube([(x + a * .9, y + h * .66, z + b * .9), (x + a * 3.4, y + .1, z + b * 3.4)], .02, 4, "cable") for a, b in ring(r, 4, .785)]
    if ladder_ is not None: a = math.radians(ladder_); ladder(m, x - math.sin(a) * r, y + 1.2, z - math.cos(a) * r, ladder_, h - 3.2, False)


# --- Pieces that stand in the layout ----------------------------------------------------------------------------------------
def stoplogs(s, x, z, along="x", n=3.6, y=0.0, high=True): s.at("stoplogs", "concrete", x, z, n if along == "x" else 1.0, 1.0 if along == "x" else n, 2.5 if high else 1.2, y)
@D.look("stoplogs")
def stoplogs_look(m, lo, hi, q):
    """Beams that close a gate for repairs, laid on each other between four posts; the top one never went back straight."""
    L, d, h = frame(m, lo, hi); H = .36; n = int((h - .14) / H); m.box((-L, 0, -d), (-L + .7, .14, d), .03, style="block"); m.box((L - .7, 0, -d), (L, .14, d), .03, style="block")
    for i in range(n):
        y = .14 + i * H; last = i == n - 1; m.push(m.rng.uniform(-.05, .05) * (3 if last else 1), y, m.rng.uniform(-.03, .03), m.rng.uniform(-.6, .6) * (4 if last else 1)); mat = "concrete" if (i * 7 + int(abs(lo[0]))) % 3 else "hull"; m.box((-L + .06, .012, -d + .2), (L - .06, H - .012, d - .2), .045, mat, base=-y, skip="")
        for u in (-L * .62, L * .62): m.box((u - .16, .06, -d + .17), (u + .16, H - .06, d - .17), .01, "steel", skip="", base=-y, near=True)
        m.box((-L + .1, .005, -d + .28), (L - .1, .016, d - .28), 0, "rubber", skip="tb"); m.pop()
    for sx in (-1, 1):
        for sz in (-1, 1): x = sx * (L - .32); m.box((x - .09, .1, sz * (d - .08) - .07), (x + .09, h, sz * (d - .08) + .07), .012, "steel", skip="")
        m.tube([(sx * (L - .32), h - .06, -d + .08), (sx * (L - .32), h - .06, d - .08)], .04, 5, "steel") if sx < 0 else None
    for u in (-L * .4, L * .4): m.tube([(u - .09, .14 + n * H - .02, 0), (u - .06, .14 + n * H + .1, 0), (u + .06, .14 + n * H + .1, 0), (u + .09, .14 + n * H - .02, 0)], .02, 5, "steel", True)
    m.pop(); D.fringe(m, lo, hi, .4, 3)


def valve_pit(s, x, z, along="x", n=2.6, y=0.0, heads=2): s.at("valve_pit", "concrete", x, z, n if along == "x" else 1.5, 1.5 if along == "x" else n, 1.2, y, heads=heads)
@D.look("valve_pit")
def valve_pit_look(m, lo, hi, q):
    """A cast pit over buried valves: a rim, steel covers with one slid aside, the headstocks of its spindles."""
    L, d, h = frame(m, lo, hi); m.box((-L, 0, -d), (L, .22, d), .06); m.box((-L + .1, .2, -d + .1), (L - .1, h - .18, d - .1), .03, base=0, skip="bt"); m.box((-L, h - .22, -d), (L, h - .04, d), .06, style="clean", skip="b")
    for u in np.arange(-L + .5, L - .2, .9): m.box((u - .07, .2, -d + .02), (u + .07, h - .2, d - .02), .03, base=0, skip="bt")
    n = max(2, round(L * 2 / .9)); w = (2 * L - .24) / n
    for i in range(n):
        if i == 1: m.face([(-L + .12 + w, h - .035, -d + .14), (-L + .12 + 2 * w, h - .035, -d + .14), (-L + .12 + 2 * w, h - .035, d - .14), (-L + .12 + w, h - .035, d - .14)], (0, 1, 0), "seal"); m.push(-L + .12 + 1.75 * w, h - .02, .06, 7)
        else: m.push(-L + .12 + (i + .5) * w, h - .05, 0)
        m.box((-w / 2 + .01, 0, -d + .13), (w / 2 - .01, .05, d - .13), .01, "steel"); m.tube([(-.1, .05, 0), (-.08, .09, 0), (.08, .09, 0), (.1, .05, 0)], .012, 4, "steel", True); m.pop()
    k = q["heads"]
    for i in range(k): u = 0 if k == 1 else -L + .5 + (2 * L - 1.0) * i / (k - 1); headstock(m, u, h - .04, 0, .5 + .5 * m.rng.uniform(), .5, m.rng.choice([0, 180]), .26, .75)
    m.pop(); D.fringe(m, lo, hi, .45, 3.5)


def standpipes(s, x, z, along="x", n=3, y=0.0): s.at("standpipes", "hull", x, z, n * 1.1 if along == "x" else 1.1, 1.1 if along == "x" else n * 1.1, 2.5, y, n=n)
@D.look("standpipes")
def standpipes_look(m, lo, hi, q):
    """Pipes as thick as a man that come out of the ground, a gate valve in each, and go back down: a manifold."""
    L, d, h = frame(m, lo, hi); m.box((-L, 0, -d), (L, .3, d), .08); n = q["n"]
    for i in range(n):
        x = -L + (i + .5) * 2 * L / n; m.tube(bend([(x, .2, d - .32), (x, h - .28, d - .32), (x, h - .28, -d + .32), (x, .2, -d + .32)], .33, 5), .24, 14, "steel")
        for z in (-d + .32, d - .32): flange(m, (x, .4, z), "y", .24, .1, 1.35, False)
        flange(m, (x, 1.7, -d + .32), "y", .24, .1, 1.35, False); m.lathe((x, 0, -d + .32), "y", [(.95, .24), (.95, .34), (1.03, .34), (1.05, .28), (1.35, .28), (1.37, .34), (1.45, .34), (1.45, .24)], 14); m.tube([(x, 1.2, -d + .3), (x, 1.2, -d - .02)], .05, 6, "steel"); wheel(m, (x, 1.2, -d - .02), "z", .24)
    m.box((-L + .05, h - .75, -.05), (L - .05, h - .65, .05), .01, "steel", skip=""); m.pop(); D.fringe(m, lo, hi, .4, 3)


def wheel_row(s, x, z, along="x", n=4, y=0.0, face=0): s.at("wheel_row", "thin", x, z, n * .8 if along == "x" else .7, .7 if along == "x" else n * .8, 1.2, y, n=n, face=face)
@D.look("wheel_row")
def wheel_row_look(m, lo, hi, q):
    """Floor stands in a row, one for each valve below, on a kerb: the wheels stand upright toward -z (or -x), or the other way if `face` is 1."""
    L, d, h = frame(m, lo, hi); n = q["n"]; m.push(0, 0, 0, 180 if q["face"] else 0); m.box((-L, 0, -d), (L, .16, d), .04)
    for i in range(n):
        x = -L + (i + .5) * 2 * L / n; m.lathe((x, 0, .05), "y", [(.15, .2), (.22, .2), (.22, .13), (.7, .1), (.8, .16), (1.02, .16), (1.02, 0)], 10, "steel"); m.tube([(x, .9, .05), (x, .9, -d + .06)], .035, 6, "steel"); wheel(m, (x, .9, -d + .06), "z", .26, .024, False)
        m.lathe((x, 0, .05), "y", [(1.02, .05), (1.2 + .5 * m.rng.uniform(), .028)], 6)
    m.pop(); m.pop(); D.fringe(m, lo, hi, .25, 1.5)


def gauges(s, x, z, along="x", y=0.0): s.at("gauges", "thin", x, z, 2.0 if along == "x" else .34, .34 if along == "x" else 2.0, 2.0, y, back=0)
@D.look("gauges")
def gauges_look(m, lo, hi, q):
    """A gauge board: a steel plate on two legs, six level tubes side by side at six heights, a cock under each."""
    if NEW[0]:
        import shells; L, d, h = frame(m, lo, hi)
        for u, v in ((-.68, 1.5), (0, 1.62), (.68, 1.5)):
            with shells.on(m, u, 0, 0, 0, 0 if lo[1] < .5 else 3) as k: shells.pillar(k, v, .5, u > -.5)
        m.box((-L, 0, -.14), (L, .05, .14), .01, "steel", skip="b"); m.pop(); return
    L, d, h = frame(m, lo, hi); [m.box((sx * (L - .12) - .05, 0, -.05), (sx * (L - .12) + .05, h, .05), .01, "steel", skip="") for sx in (-1, 1)]; m.box((-L, .55, -.03), (L, h - .02, .03), .02, "hull", skip="", base=-2); m.box((-L - .02, h - .08, -d), (L + .02, h, d), .02, "steel", skip="")
    for i in range(6):
        x = -L + .24 + (2 * L - .48) * i / 5; v = .95 + .75 * abs(math.sin(i * 2.1 + lo[0]))
        for z in (-.05, .05): m.box((x - .05, .85, z - .012), (x + .05, h - .16, z + .012), .004, "seal", skip="", near=True)
        for z in (-.07, .07): m.tube([(x, .8, z), (x, h - .14, z)], .018, 5, "steel"); m.tube([(x - .07, v, z), (x + .07, v, z)], .016, 4, "steel", True); m.tube([(x, .82, z), (x, .82, z * 2.0)], .014, 4, "steel", True); m.tube([(x - .06, .82, z * 2.0), (x + .06, .82, z * 2.0)], .012, 4, "steel", True)
    m.tube([(-L + .2, .7, 0), (L - .2, .7, 0)], .045, 7, "steel"); m.tube([(L - .2, .7, 0), (L - .2, .02, 0)], .045, 7, "steel"); m.pop()


def transformer(s, x, z, along="x", y=0.0): s.at("transformer", "hull", x, z, 3.4 if along == "x" else 2.2, 2.2 if along == "x" else 3.4, 2.7, y)
@D.look("transformer")
def transformer_look(m, lo, hi, q):
    """A transformer on its plinth: ribbed coolers on both sides, the oil drum above, three stacks of insulators."""
    if NEW[0]:                                               # sealed: four modules, coolers between them, three bushings
        import shells; L, d, h = frame(m, lo, hi); m.box((-L, 0, -d), (L, .35, d), .1)
        with shells.on(m, 0, .35, 0, 0, .35) as k:
            H = h - .75; k.box((-L + .2, 0, -d + .2), (L - .2, H, d - .2), .04, "mech"); w = (2 * L - .5) / 4
            for i in range(4):
                a = -L + .25 + i * w
                for sg in (-1, 1):
                    f = sg * (d - .2); n = (0, 0, sg); P = [(a + .015, .06, f), (a + w - .015, .06, f), (a + w - .015, H - .05, f), (a + .015, H - .05, f)]; k.plate(P, n, .05, .014, "slate" if i == 1 else "shell", .014)
                    if i in (0, 3): k.vent((a + w / 2, H * .5, f + sg * .05), n, (0, 1, 0), w * .62, H * .6, 8, .03, "slate")
                    elif i == 2: k.hatch((a + w / 2, H * .5, f + sg * .05), n, (0, 1, 0), w * .6, H * .5, "slate", .02)
            shells.light(k, (-L + .25 + 1.5 * w, H - .3, -d + .15), w * .6, .025); k.box((-L + .12, H, -d + .12), (L - .12, H + .1, d - .12), .03, "slate")
            for i in range(3): x = -.8 + .75 * i; k.turned((x, H + .1, -.25), (0, 1, 0), [q for j in range(4) for q in ((.02 + .12 * j, .1), (.05 + .12 * j, .16), (.12 + .12 * j, .1))] + [(.56, .05), (.66, .05), (.66, 0)], "shell", 12)
        m.pop(); D.fringe(m, lo, hi, .4, 3); return
    L, d, h = frame(m, lo, hi); m.box((-L, 0, -d), (L, .35, d), .1); m.box((-L + .45, .35, -d + .5), (L - .45, h - .55, d - .5), .06, "hull", base=-2, skip="b"); m.box((-L + .35, h - .57, -d + .4), (L - .35, h - .45, d - .4), .02, "steel", skip="")
    for sz in (-1, 1):
        for i in range(12): x = -L + .6 + (2 * L - 1.2) * i / 11; a, b = sorted((sz * (d - .52), sz * (d - .1))); m.box((x - .022, .62, a), (x + .022, h - .75, b), .0, "steel", skip="")
        for y in (.7, h - .85): m.tube([(-L + .55, y, sz * (d - .3)), (L - .55, y, sz * (d - .3))], .05, 6, "steel")
    m.lathe((0, h + .12, d - .75), "x", [(-L + .75, 0), (-L + .75, .28), (L - .9, .28), (L - .9, 0)], 14, "steel"); [m.box((u - .05, h - .5, d - .85), (u + .05, h - .1, d - .65), .01, "steel") for u in (-.7, .6)]
    for i in range(3):
        x = -.8 + .75 * i; p = [(0, .1)]; [p.extend([(.06 + .11 * k, .1), (.08 + .11 * k, .17), (.13 + .11 * k, .1)]) for k in range(5)]; m.lathe((x, h - .46, -.25), "y", p + [(.72, .05), (.9, .05), (.9, 0)], 10, "cast")
    m.box((L - .47, .8, -.4), (L - .15, 1.7, .4), .04, "steel", skip=""); m.tube([(L - .3, .8, .2), (L - .3, .3, .2)], .05, 6, "cable"); m.pop(); D.fringe(m, lo, hi, .4, 3)


def hopper(s, x, z, r, foot, legs, h):
    """A dosing hopper: an eight-sided base (as solid as the tank it stands in for), four legs, the hopper high above, its spout
    coming down to the base. foot: height of the base, legs: where the body begins, h: its top."""
    n = 2 * r * math.tan(math.pi / 8); s.at("hopper", "concrete", x, z, 2 * r, n, foot, 0, r=r, legs=legs, top=h); s.at("tank_side", "concrete", x, z, n, 2 * r, foot, 0, draw=False)
    for a in (45, 135): s.turn("tank_side", "concrete", x, z, 2 * r, n, foot, a, 0, draw=False)
    s.at("hopper_body", "hull", x, z, 1.7 * r, 1.7 * r, h - legs - 2.5, legs + 2.5, draw=False)
@D.look("hopper")
def hopper_look(m, lo, hi, q):
    r, y0, y1 = q["r"], q["legs"], q["top"]; c = (lo + hi) / 2; x, z = c[0], c[2]; f = hi[1]; a, b = np.array([x - r, 0, z - r]), np.array([x + r, f, z + r]); k = r * .5858; o = lambda d: octagon(a, b, k, d)
    loft(m, [(o(.12), 0), (o(.12), .5), (o(0), .7), (o(0), f - .5), (o(.14), f - .36), (o(.14), f)], 0)
    for i in range(8): p, n = np.array(o(.13)[i]), np.array(o(.13)[(i + 1) % 8]); e = (p + n) / 2 - (x, z); m.weed(tuple(p), tuple(n), tuple(e), 0, .5, 3); g = np.array(o(-.02)[i]); m.push(g[0], 0, g[1], 0); m.prism([(-.16, .5), (.16, .5), (.16, f - .4), (-.16, f - .4)], "z", -.16, .16, base=0, style="wall"); m.pop()
    R = r * .84; G = R * .80; h1 = y1 - 1.0; cone = y0 + (h1 - y0) * .42
    for sx in (-1, 1):
        for sz in (-1, 1):
            u, v = x + sx * G * .74, z + sz * G * .74; m.box((u - .24, f - .05, v - .24), (u + .24, f + .4, v + .24), .08, style="clean"); m.box((u - .15, f + .35, v - .15), (u + .15, cone + .8, v + .15), .03, "steel", base=f)
    for i in range(4):
        P = [(-1, -1), (1, -1), (1, 1), (-1, 1)]; p, n = P[i], P[(i + 1) % 4]; A = lambda t, y: (x + t[0] * G * .74, y, z + t[1] * G * .74); ym = (f + .5 + cone) / 2
        bar(m, [A(p, ym), A(n, ym)], .14, .1, side=(0, 1, 0)); [m.tube([A(p, ya), A(n, yb)], .035, 5, "steel") for ya, yb in ((f + .6, ym), (ym, f + .6), (ym, cone + .4), (cone + .4, ym))]
    if NEW[0]:
        import shells; m.lathe((x, 0, z), "y", [(y0 - .4, 0), (y0 - .4, .42), (y0, .42)], 16, "steel")
        with shells.on(m, x, y0, z, 0, 3) as k: h_ = cone - y0; H_ = h1 - y0; k.clad([shells.gon(q, v, 16) for q, v in ((.44, 0), (R * .55, h_ * .5), (R, h_), (R, (h_ + H_) / 2), (R, H_), (R * .32, y1 - y0))], "shell", .06, .03, .02, other={(i, j): "slate" for i in (2, 3) for j in (0, 5, 10)})
        m.lathe((x, 0, z), "y", [(cone - .12, R + .05), (cone - .12, R + .16), (cone + .2, R + .16), (cone + .2, R + .05)], 28, "steel")
    else: m.lathe((x, 0, z), "y", [(y0 - .4, 0), (y0 - .4, .42), (y0, .42), (cone, R), (cone + .02, R + .1), (cone + .3, R + .1), (cone + .32, R), (h1, R), (h1, R + .14), (h1 + .2, R + .14), (h1 + .2, R - .05), (y1, R * .3), (y1, 0)], 28, "hull", base=cone - 2)
    for v in () if NEW[0] else np.arange(cone + 1.5, h1 - .5, 1.5): m.lathe((x, 0, z), "y", [(v, R), (v, R + .05), (v + .12, R + .05), (v + .12, R)], 28, "steel")
    for t in () if NEW[0] else np.arange(0, math.tau, math.tau / 14): bar(m, [(x + .46 * math.cos(t), y0 + .05, z + .46 * math.sin(t)), (x + (R + .03) * math.cos(t), cone, z + (R + .03) * math.sin(t))], .07, .05, side=(-math.sin(t), 0, math.cos(t)))
    m.tube([(x, y0 - .3, z), (x, f + .2, z)], .24, 12, "steel"); flange(m, (x, y0 - .5, z), "y", .24, bolts=False); m.box((x - .4, f + 1.2, z - .4), (x + .4, f + 1.8, z + .4), .1, "steel", skip=""); m.tube([(x - .4, f + 1.5, z), (x - .75, f + 1.5, z)], .04, 5, "steel"); wheel(m, (x - .75, f + 1.5, z), "x", .3, near=False)
    m.box((x - .5, y1 - .05, z - .5), (x + .5, y1 + .6, z + .5), .12, "steel"); D.fringe(m, lo, hi, .3, 1)
    rr = R + .02; P = [(x + rr * math.cos(t), h1 + 1.15, z + rr * math.sin(t)) for t in np.arange(0, math.tau, math.tau / 18)]; m.tube(P, .03, 5, "steel", closed=True); [m.tube([(p[0], h1 + .1, p[2]), p], .025, 4, "steel") for p in P]


def roof_silo(s, m, x, z, y, r, h):
    """A small hopper through a roof: a cast collar, four short legs, a cone, a body with bands, a lid with its hatch and rail."""
    m.box((x - r - .3, y - .05, z - r - .3), (x + r + .3, y + .5, z + r + .3), .14, style="clean"); g = r * .72; c = y + h * .36
    for sx in (-1, 1):
        for sz in (-1, 1): m.box((x + sx * g - .11, y + .4, z + sz * g - .11), (x + sx * g + .11, c + .4, z + sz * g + .11), .02, "steel", base=y)
    for a, b in (((-1, -1), (1, -1)), ((1, -1), (1, 1)), ((1, 1), (-1, 1)), ((-1, 1), (-1, -1))): [m.tube([(x + p[0] * g, ya, z + p[1] * g), (x + q[0] * g, yb, z + q[1] * g)], .035, 5, "steel") for p, q, ya, yb in ((a, b, y + .6, c), (b, a, y + .6, c))]
    if NEW[0]:
        import shells; m.lathe((x, 0, z), "y", [(y + .3, .3), (y + .95, .3)], 12, "steel")
        with shells.on(m, x, y, z, 0, 3) as k: k.clad([shells.gon(q, v, 12) for q, v in ((.32, .9), (r, c - y), (r, h - .6), (r * .32, h))], "shell", .05, .025, .015, other={(1, 1): "slate", (1, 7): "slate"})
    else: m.lathe((x, 0, z), "y", [(y + .3, .3), (y + .9, .3), (c, r), (c + .02, r + .08), (c + .24, r + .08), (c + .26, r), (y + h - .7, r), (y + h - .7, r + .1), (y + h - .54, r + .1), (y + h - .54, r - .05), (y + h, r * .3), (y + h, 0)], 24, "hull", base=y - 3)
    for v in () if NEW[0] else np.arange(c + 1.3, y + h - 1.0, 1.3): m.lathe((x, 0, z), "y", [(v, r), (v, r + .04), (v + .1, r + .04), (v + .1, r)], 24, "steel")
    m.lathe((x, y + h - .05, z), "y", [(0, .3), (.5, .3), (.5, .42), (.62, .42), (.7, 0)], 12, "steel"); P = [(x + r * math.cos(t), y + h + .5, z + r * math.sin(t)) for t in np.arange(0, math.tau, math.tau / 12)]; m.tube(P, .028, 5, "steel", closed=True); [m.tube([(p[0], y + h - .55, p[2]), p], .022, 4, "steel") for p in P]


def spare_valve(s, x, z, axis="x", y=0.0): s.at("spare_valve", "hull", x, z, 1.2 if axis == "x" else 2.4, 2.4 if axis == "x" else 1.2, 2.5, y, axis=axis)
@D.look("spare_valve")
def spare_valve_look(m, lo, hi, q):
    """A butterfly valve taken out for its seat: the ring stands in a timbered cradle, its leaf turned halfway, gear and wheel at the side."""
    c = (lo + hi) / 2; m.push(c[0], lo[1], c[2], 0 if q["axis"] == "z" else 90); Y, R = 1.36, 1.12                    # local: the pipe runs along z
    m.lathe((0, Y, 0), "z", [(-.5, R - .16), (-.5, R), (-.36, R), (-.3, R - .07), (.3, R - .07), (.36, R), (.5, R), (.5, R - .16), (-.5, R - .16)], 30, "hull", base=0)
    a = [k * math.tau / 20 for k in range(20)]; [rivets(m, [(math.cos(t) * (R - .07), Y + math.sin(t) * (R - .07), sg * .5) for t in a], (0, 0, sg), .032) for sg in (-1, 1)]
    t = math.radians(28); n = 22; ct, st = math.cos(t), math.sin(t)                                       # the leaf on its upright shaft, thick in the middle
    for sg in (-1, 1):
        w = lambda u, v, d: (u * ct + sg * d * st, Y + v, -u * st + sg * d * ct); K_ = [(math.cos(k * math.tau / n) * (R - .19), math.sin(k * math.tau / n) * (R - .19)) for k in range(n)]
        for k in range(n):
            p, r = K_[k], K_[(k + 1) % n]; m.face([w(0, 0, .15), w(*p, .035), w(*r, .035)], (sg * st, 0, sg * ct), "steel")
        for v in (-.45, 0, .45): h = math.sqrt((R - .24) ** 2 - v * v); bar(m, [w(-h, v, .07), w(0, v, .19), w(h, v, .07)], .07, .1, side=(0, 1, 0))
    m.lathe((0, Y, 0), "y", [(-R, .11), (R - .1, .11), (R - .1, .2), (R + .04, .2), (R + .04, 0)], 12, "steel"); m.box((R - .1, Y - .28, -.24), (R + .08, Y + .28, .24), .05, "steel", skip="")
    for sx in (-1, 1): m.prism([(sx * .25, 0), (sx * 1.18, 0), (sx * 1.18, .62), (sx * 1.0, .62), (sx * .62, .34), (sx * .25, .24)], "z", -.42, .42, base=0)
    m.box((-1.2, 0, -.56), (1.2, .16, .56), .04, base=0); m.pop(); D.fringe(m, lo, hi, .35, 2)


def gauntry(m, pts, y, r=.42, legs=(), h=.9, w=.55, second=.2):
    """A pipe bridge along points (x, z) at height y (the pipes' middle): two lattice girders with a main and a thin pipe between."""
    for a, b in zip(pts, pts[1:]):
        a, b = np.array(a, float), np.array(b, float); t = (b - a) / np.linalg.norm(b - a); s = np.array([-t[1], t[0]])
        for sg in (-1, 1): p, q = a + s * sg * (w + .25), b + s * sg * (w + .25); lattice(m, (p[0], y - r - .12, p[1]), (q[0], y - r - .12, q[1]), h, .09)
        n = max(1, round(np.linalg.norm(b - a) / 2.4))
        for i in range(n + 1): c = a + (b - a) * i / n; u, v = c - s * (w + .25), c + s * (w + .25); bar(m, [(u[0], y - r - .1, u[1]), (v[0], y - r - .1, v[1])], .1, .08, side=(t[0], 0, t[1]))
    P = [(x, y, z) for x, z in pts]; o = 0
    if len(P) > 2: m.tube(bend(P, r * 2.4, 5), r, 16, "steel")
    else: m.tube(P, r, 16, "steel")
    for a, b in zip(P, P[1:]):
        a, b = np.array(a), np.array(b); L = np.linalg.norm(b - a); n = max(1, int(L / 5))
        for i in range(1, n + 1): flange(m, a + (b - a) * (i - .5) / n, "x" if abs((b - a)[0]) > abs((b - a)[2]) else "z", r, .16, 1.2, False)


def trestle(s, x, z, h, axis="x", wide=1.0, w=.7): [s.at("trestle", "concrete", x + (0 if axis == "x" else sg * wide), z + (sg * wide if axis == "x" else 0), w, w, h, 0, sg=sg, axis=axis, wide=wide) for sg in (-1, 1)]
@D.look("trestle")
def trestle_look(m, lo, hi, q):
    """Half of a frame that carries a pipe bridge: a cast leg on a foot; the first of the two brings the head beam."""
    m.box(lo - (0, 0, 0), (hi[0], .5, hi[2]), .08); loft(m, [(octagon(lo + (.08, 0, .08), hi - (.08, 0, .08), .1, 0), .45), (octagon(lo + (.08, 0, .08), hi - (.08, 0, .08), .1, 0), hi[1])], 0, top=None); D.fringe(m, lo, hi, .45, 3.5)
    if q["sg"] > 0: return
    c = (lo + hi) / 2; h = hi[1]; W = q["wide"]; i = 2 if q["axis"] == "x" else 0; a, b = lo.copy(), hi.copy(); a[1], b[1] = h - .1, h + .4; a[i] -= .1; b[i] += 2 * W + .1; m.box(a, b, .1, style="clean", skip=""); j = 2 - i
    for ya, yb in ((1.4, h - .5),):
        p, r = c.copy(), c.copy(); p[1], r[1] = 2.6, h - .2; r[i] += 2 * W; m.tube([p, r], .035, 5, "steel"); p[1], r[1] = h - .2, 2.6; m.tube([p, r], .035, 5, "steel")


def clarifier(m, x, z, R, floor, top, arm=0.0, reach=None, deck=True):
    """A round settling tank's works, in a basin: circular kerb and rail on the floor, a drive on its pillar, one arm reaching to the
    rim with its scraper blades hanging in a line. (The pillar is a solid of its own: `drive`.)"""
    m.lathe((x, floor, z), "y", [(-.1, R - .22), (.12, R - .22), (.12, R + .22), (-.1, R + .22)], 56, "cast"); m.lathe((x, floor, z), "y", [(.12, R - .04), (.17, R - .04), (.17, R + .04), (.12, R + .04)], 56, "steel")
    for r in (3.2,): m.lathe((x, floor, z), "y", [(-.05, r - .15), (.06, r - .15), (.06, r + .15), (-.05, r + .15)], 32, "cast")
    m.push(x, 0, z, arm); L = reach or R
    for sg in (-1, 1): lattice(m, (.9, top - .28, sg * .62), (L, top - .28, sg * .62), 1.35, .08)
    for u in np.arange(1.2, L, 1.5): bar(m, [(u, top - .3, -.62), (u, top - .3, .62)], .09, .07, side=(1, 0, 0))
    m.box((.8, top - .2, -.56), (L, top - .15, .56), .01, "steel", skip="", base=top - 2)
    for k, u in enumerate(np.arange(2.2, min(L, R) - .6, 1.75)):                   # blades set like a shutter, each on two rods
        m.push(u, floor, 0, 28); m.box((-.85, .06, -.03), (.85, .4, .03), .01, "hull", skip="", base=-2); m.pop(); [m.tube([(u + e, floor + .35, -e * .5), (u + e * .6, top - .3, sg * .3)], .03, 5, "steel") for e, sg in ((-.6, 1), (.6, -1))]
    m.pop()


def lid(m, x, t, z):
    if not NEW[0]: m.lathe((x, t, z), "y", [(.2, .62), (1.0, .62), (1.25, .45), (1.3, .2), (1.3, 0)], 16, "hull", base=t - 1); return
    import shells
    with shells.on(m, x, t, z, 0, 2) as k: k.clad([shells.gon(q, v, 8) for q, v in ((.66, .24), (.7, .4), (.66, .95), (.36, 1.24))], "shell", .035, .014, .01, other={(1, 2): "slate", (1, 6): "slate"}); shells.light(k, (0, .8, -.70), .3, .03)


def drive(s, x, z, floor, top): s.at("drive", "concrete", x, z, 2.0, 2.0, top - floor, floor)
@D.look("drive")
def drive_look(m, lo, hi, q):
    """The pillar in the middle of a round tank: a cast stem, slots where the water came in, the turntable, a motor and its hood."""
    c = (lo + hi) / 2; x, z = c[0], c[2]; y, t = lo[1], hi[1]; m.lathe((x, y, z), "y", [(0, 1.0), (.3, 1.0), (.42, .86), (t - y - .55, .86), (t - y - .35, 1.0), (t - y, 1.0)], 22, "cast")
    for a in range(6): u = a * math.tau / 6; m.push(x, y, z, math.degrees(u)); m.box((-.17, .55, -.88), (.17, t - y - .8, -.8), .02, "seal", skip="s"); m.pop()
    m.lathe((x, t, z), "y", [(-.02, 1.12), (.16, 1.12), (.16, .95), (.24, .95), (.24, .8), (.24, 0)], 26); lid(m, x, t, z); m.box((x - .95, t + .24, z - .25), (x - .5, t + .75, z + .25), .05, "steel"); m.lathe((x, t, z), "y", [(1.3, .05), (2.1, .05), (2.1, 0)], 6); m.lathe((x, t + 1.9, z), "y", [(0, 0), (0, .3), (.12, .24), (.12, 0)], 10)
    for k in range(5): m.weed((x + 1.02 * math.cos(k * 1.256), z + 1.02 * math.sin(k * 1.256)), (x + 1.02 * math.cos((k + 1) * 1.256), z + 1.02 * math.sin((k + 1) * 1.256)), (math.cos((k + .5) * 1.256), math.sin((k + .5) * 1.256)), y, .5, 5)


def stair_tower(s, x, z, w, d, h, y=0.0): s.at("stair_tower", "concrete", x, z, w, d, h, y)
@D.look("stair_tower")
def stair_tower_look(m, lo, hi, q):
    """A closed stair shaft: cut corners, slits that climb round it, a head with a hood and a mast."""
    from causeway import cast_tower
    cast_tower(m, lo, hi, .5, 3.6, base=lo[1], head=(.3, 1.3, .3)); c = (lo + hi) / 2; k = 0
    for y in np.arange(lo[1] + 3.0, hi[1] - 2.4, 1.5):
        yaw = (0, 90, 180, -90)[k % 4]; k += 1; f = {0: (c[0], lo[2]), 90: (lo[0], c[2]), 180: (c[0], hi[2]), -90: (hi[0], c[2])}[yaw]; m.push(f[0], y, f[1], yaw); m.box((-.14, 0, -.02), (.14, 1.2, .02), .0, "seal", skip="s"); m.box((-.28, 1.2, -.14), (.28, 1.34, 0), .03, style="clean", skip="s"); m.pop()


# --- Rooms ------------------------------------------------------------------------------------------------------------------
def ceiling_plug(m, x0, x1, z0, z1, y): m.face([(x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z1)], (0, -1, 0), "seal")


def leak(m, x, y, z, floor, r=.5, long=.8):
    """Where water comes through a ceiling: strands of weed round the crack, a dark wet place and a little silt below it."""
    for _ in range(3 if NEW[0] else 5): a = m.rng.uniform(0, 6.28); d = r * m.rng.uniform(.1, .8); hang(m, x + d * math.cos(a), y, z + d * math.sin(a), (math.cos(a * 2.3), math.sin(a * 2.3)), m.rng.uniform(.1, .3), long * m.rng.uniform(.35, 1)); hang(m, x + d * math.cos(a), y, z + d * math.sin(a), (-math.cos(a * 2.3), -math.sin(a * 2.3)), .2, long * m.rng.uniform(.35, 1))
    m.heap(x, z, 1.5, 1.2, .02, floor, "deep", 20, sides=22); m.heap(x + .2, z, .5, .4, .06, floor, "silt")


def crane_bridge(m, axis, at, a0, a1, y, w=1.5, crab=None, drop=None, hook=True):
    """A travelling crane under a roof: two box girders from a0 to a1, end trucks, the crab at `crab` with its rope down to y=drop."""
    P = (lambda u, v, c: (u, v, at + c)) if axis == "x" else (lambda u, v, c: (at + c, v, u)); B = lambda p, q, *k, **o: m.box(np.minimum(p, q), np.maximum(p, q), *k, **o)
    for sg in (-1, 1): B(P(a0, y, sg * w / 2 - .16), P(a1, y + .75, sg * w / 2 + .16), .03, "hull", skip="", base=y - 3); [B(P(u - .03, y + .05, sg * w / 2 - .19), P(u + .03, y + .7, sg * w / 2 + .19), 0, "steel", skip="") for u in np.arange(a0 + 1, a1, 2.4 if NEW[0] else 1.6)]; B(P(a0, y + .75, sg * w / 2 - .04), P(a1, y + .82, sg * w / 2 + .04), 0, "steel")
    for u in (a0, a1): B(P(u - .2, y - .2, -w / 2 - .7), P(u + .2, y + .35, w / 2 + .7), .05, "steel", skip="")
    c = (a0 + a1) / 2 if crab is None else crab; B(P(c - .8, y + .8, -w / 2 - .15), P(c + .8, y + 1.0, w / 2 + .15), .03, "steel", skip=""); m.lathe(P(c, y + 1.25, 0), "x" if axis == "x" else "z", [(-.55, 0), (-.55, .36), (-.48, .36), (-.46, .27), (.46, .27), (.48, .36), (.55, .36), (.55, 0)], 14); B(P(c + .55, y + 1.0, -.3), P(c + .95, y + 1.5, .3), .05, "steel")
    if drop is None: return
    for e in (-.14, .14): m.tube([P(c + e, y + 1.1, 0), P(c + e, drop + .55, 0)], .018, 4, "cable")
    B(P(c - .22, drop + .3, -.1), P(c + .22, drop + .7, .1), .05, "steel", skip="")
    if hook: m.tube([P(c, drop + .3, 0), P(c, drop + .12, 0), P(c + .1, drop, 0), P(c + .02, drop - .1, 0), P(c - .1, drop - .04, 0)], .035, 6, "steel")


# --- Second part: things that need the site to remember them ------------------------------------------------------------------
def rakes(s, axis, f, side, us, h, wide=.8, deep=1.2, base=0.0):
    """Raking piers against the outer face f of a wall along `axis`: solid to 2.6 m here, drawn by `finish`."""
    for u in us:
        a, b = sorted((f, f + side * deep)); s.box("rake", "concrete", *((u - wide / 2, u + wide / 2, a, b) if axis == "x" else (a, b, u - wide / 2, u + wide / 2)), 0, 2.6, draw=False)
        s.rakes = getattr(s, "rakes", []) + [(axis, u, f, side, wide, deep, h, base)]


def finish(s, m):
    for r in getattr(s, "rakes", []): rake(m, *r)
    for r in getattr(s, "roofs_down", []): roof_ruin(m, *r)


def launder_ring(s, x, z, R, y0, y1, w=.5, n=20):
    """The round trough the clean water ran over into. Solid piece by piece, so that whoever jumps on it stands on it."""
    a = 2 * (R + w / 2) * math.tan(math.pi / n) + .02
    for k in range(n): t = 360 * k / n; s.turn("launder", "walk", x + R * math.cos(math.radians(t)), z - R * math.sin(math.radians(t)), w, a, y1 - y0, t, y0, draw=False)
    s.launders = getattr(s, "launders", []) + [(x, z, R, y0, y1, w)]


def launders(s, m):
    for x, z, R, y0, y1, w in getattr(s, "launders", []):
        a, b, t = R - w / 2, R + w / 2, .09; e = .018 if NEW[0] else 0; m.lathe((x, 0, z), "y", [(y0, a), (y0, b), (y1, b), (y1, b - t), (y0 + t, b - t), (y0 + t, a + t), (y1 - .04, a + t), (y1 - .04, a), (y0, a)], 56, "cast"); m.lathe((x, 0, z), "y", [(y1 - .2, a - .012 - e), (y1 + .05, a - .012 - e), (y1 + .05, a + .01), (y1 - .2, a + .01)], 56, "steel")
        for k in range(0, 56, 2 if NEW[0] else 1):                                  # the teeth of the weir, and weed that hangs from the rim
            u = (k + .5) * math.tau / 56; m.push(x + (a - .014 - e) * math.cos(u), 0, z - (a - .014 - e) * math.sin(u), math.degrees(u)); m.box((-.006, y1 - .07, -.12), (.0, y1 + .055, .12), 0, "seal", near=True, skip=""); m.pop()
            if m.rng.uniform() < .55: hang(m, x + (b + .012) * math.cos(u), y1 - .08, z - (b + .012) * math.sin(u), (math.cos(u), -math.sin(u)), m.rng.uniform(.12, .34), m.rng.uniform(.2, .7), near=False)


def hang(m, x, y, z, out, w, l, near=True, mat="weed"):
    """Weed hanging down a face that looks toward `out` (x, z): strands side by side, long in the middle."""
    o = unit((out[0], 0, out[1])); t = np.array([o[2], 0, -o[0]]); c = np.array([x, y, z], float); n = max(2, int(w / (.13 if NEW[0] else .062))); P, N, U, I = [], [], [], []
    for i in range(n):
        f = (i + .5) / n * 2 - 1 + m.rng.uniform(-.08, .08); e = l * (1 - .6 * f * f) * m.rng.uniform(.45, 1.0); b = m.rng.uniform(.012, .036) * (1.6 if NEW[0] else 1); a = c + t * f * w / 2 + o * m.rng.uniform(.004, .03); s = t * m.rng.uniform(-.05, .05); k = len(P); u = m.rng.uniform()
        P += [a - t * b, a + t * b, a + t * b * .8 + s - (0, e * .6, 0) + o * .02, a - t * b * .8 + s - (0, e * .6, 0) + o * .02, a + s * 1.6 - (0, e, 0) + o * .008]; N += [o] * 5; U += [(u, 0), (u + b * 2, 0), (u + b * 1.8, e * .6), (u, e * .6), (u + b, e)]; I += [k, k + 2, k + 1, k, k + 3, k + 2, k + 3, k + 4, k + 2]
    e = np.cross(P[2] - P[0], P[1] - P[0]) @ o; m.raw(P, N, U, I if e > 0 else [q for i in range(0, len(I), 3) for q in I[i:i + 3][::-1]], mat, near)


def slab_piece(m, w, d, t, seed=0, rebar=5):
    """One broken piece of a cast roof, its middle at the origin: crooked outline, a skin on top, bars out of two sides."""
    g = np.random.default_rng(seed); W, V = w / 2, d / 2; e = np.linspace(-V, V, 5)[1:-1]; f = np.linspace(-W, W, 6)[1:-1]      # two sides are cast edges or joints, two are breaks
    pts = [(-W, -V), (W * .9, -V)] + [(W * g.uniform(.72, 1.0), v) for v in e] + [(W * g.uniform(.7, .9), V * .9)] + [(-v, V * g.uniform(.74, 1.0)) for v in f] + [(-W, V * g.uniform(.6, .9))]; n = len(pts)
    for i in range(n):
        a, b = pts[i], pts[(i + 1) % n]; o = (a[0] + b[0], 0, a[1] + b[1]); mid = ((a[0] + b[0]) / 2 * .97, g.uniform(-.1, .1) * t, (a[1] + b[1]) / 2 * .97)
        for tri in (((a[0], -t / 2, a[1]), (b[0], -t / 2, b[1]), mid), ((b[0], -t / 2, b[1]), (b[0], t / 2, b[1]), mid), ((b[0], t / 2, b[1]), (a[0], t / 2, a[1]), mid), ((a[0], t / 2, a[1]), (a[0], -t / 2, a[1]), mid)): m.face(tri, o, style="clean")
        m.face([(a[0], t / 2, a[1]), (b[0], t / 2, b[1]), (0, t / 2, 0)], (0, 1, 0), "floor"); m.face([(a[0], -t / 2, a[1]), (b[0], -t / 2, b[1]), (0, -t / 2, 0)], (0, -1, 0), "cast")
        if i % 3 == 0 and rebar: m.rebar(mid[0], 0, mid[2], rebar, ("x" if abs(o[2]) > abs(o[0]) else "z", .8), (o[0], .1, o[2]), .7, .013)


def roof_down(s, x, z, w, d, h, y=0.0, seed=1):
    """A heap of fallen roof, w by d by h: solid as a block, drawn as slabs that lie across each other."""
    s.at("ruin", "concrete", x, z, w, d, h, y, draw=False); s.roofs_down = getattr(s, "roofs_down", []) + [(x, z, w, d, h, y, seed)]


def roof_ruin(m, x, z, w, d, h, y, seed):
    from pieces import spin
    g = np.random.default_rng(seed); L, W, yaw = (w, d, 0) if w >= d else (d, w, 90); m.push(x, y, z, yaw)
    if h > 1.6:                                                  # stands on its edge, leaning on a smaller one
        spin(m, 0, h * .48, -W * .12, g.uniform(-4, 4), 72, g.uniform(-5, 5)); slab_piece(m, L * 1.05, h * 1.02, .42, seed); m.pop(); spin(m, L * .1, h * .28, W * .26, g.uniform(-8, 8), -48, 6); slab_piece(m, L * .8, h * .75, .36, seed + 1); m.pop()
    else:
        t = min(.42, h * .4); spin(m, -L * .1, h * .28, 0, g.uniform(-5, 5), g.uniform(-3, 3), -4.5); slab_piece(m, L * .86, W * .98, t, seed); m.pop(); spin(m, L * .16, h * .66, W * .05, g.uniform(-16, 16), g.uniform(-5, 5), 8.5); slab_piece(m, L * .66, W * .78, t, seed + 1); m.pop()
        m.box((-L * .42, 0, -W * .34), (L * .42, h * .3, W * .34), .1, skip="b")
    m.rubble(0, 0, max(L, W) * .62, 26, 0, (.12, .42)); m.pop(); m.heap(x, z, w * .62, d * .66, .2, y, "silt", sides=18)


def grating(m, a, b, w=.8, y=0.0, gone=.08):
    """A covered channel in a floor from a to b (x, z): a steel frame, bars across it, some gratings missing."""
    a, b = np.asarray(a, float), np.asarray(b, float); L = np.linalg.norm(b - a); m.push(a[0], y, a[1], math.degrees(math.atan2(-(b - a)[1], (b - a)[0]))); W = w / 2; e = .008 if NEW[0] else 0
    m.face([(0, .006 + e, -W), (L, .006 + e, -W), (L, .006 + e, W), (0, .006 + e, W)], (0, 1, 0), "seal")
    for sg in (-1, 1): m.box((0, -.01, sg * W - .05), (L, .022 + e, sg * W + .05), .006, "steel")
    n = max(1, round(L / 1.2))
    for i in range(n):
        u0, u1 = L * i / n, L * (i + 1) / n; m.box((u0 - .02, -.01, -W), (u0 + .02, .018 + e, W), 0, "steel")
        if m.rng.uniform() < gone: continue
        for u in np.linspace(u0, u1, 15)[1:-1]: m.face([(u - .014, .018 + e, -W), (u + .014, .018 + e, -W), (u + .014, .018 + e, W), (u - .014, .018 + e, W)], (0, 1, 0), "steel", near=True)
        for v in (-W * .4, W * .4): m.face([(u0, .02 + e, v - .012), (u1, .02 + e, v - .012), (u1, .02 + e, v + .012), (u0, .02 + e, v + .012)], (0, 1, 0), "steel", near=True)
    m.pop()


def monitor(s, x0, x1, z0, z1, y, h=1.7): s.box("monitor", "roof", x0, x1, z0, z1, y, y + h)
@D.look("monitor")
def monitor_look(m, lo, hi, q):
    """A raised lantern along a roof, louvres down both sides, a lid that stands over."""
    c = (lo + hi) / 2; ax = 0 if hi[0] - lo[0] > hi[2] - lo[2] else 2; m.box(lo - (0, .05, 0), (hi[0], lo[1] + .4, hi[2]), .06, style="clean", skip="b"); a, b = lo.copy(), hi.copy(); a[1], b[1] = hi[1] - .35, hi[1]; m.box(a - (.3, 0, .3), b + (.3, 0, .3), .12, style="clean", skip="")
    p, r = lo.copy(), hi.copy(); p += (.14, .3, .14); r -= (.14, .3, .14); m.box(p, r, 0, "seal", skip="bt"); n = max(1, round((hi[ax] - lo[ax]) / 2.2)); h = hi[1] - lo[1] - .75
    for i in range(n + 1): v = lo[ax] + .12 + (hi[ax] - lo[ax] - .24) * i / n; p, r = lo.copy(), hi.copy(); p[ax], r[ax] = v - .12, v + .12; p[1] += .38; r[1] -= .33; m.box(p, r, .03, style="clean", skip="bt")
    for i in range(n):
        v = lo[ax] + .12 + (hi[ax] - lo[ax] - .24) * (i + .5) / n; w = (hi[ax] - lo[ax] - .24) / n - .5
        for sd in (0, 1):
            f = hi[2 - ax] - .12 if sd else lo[2 - ax] + .12; yaw = (180 if sd else 0) if ax == 0 else (-90 if sd else 90); louvre(m, *((v, c[1] + .02, f) if ax == 0 else (f, c[1] + .02, v)), yaw, w, h - .22, .14)


def monitor_draw(m, lo, hi): monitor_look(m, np.array(lo, float), np.array(hi, float), {})


def services(m, L, d, h, side, g):
    """What a shelter's outer wall carries: a pipe on brackets with a valve, or a louvre with its leads, or a row of cast ribs."""
    z = side * d; yaw = 0 if side < 0 else 180; k = int(g.integers(3))
    if k == 0:
        pipe_run(m, [(-L + .2, h - .3, z + side * .2), (L - .3, h - .3, z + side * .2), (L - .3, h - .3, z + side * .02)], .11, (0, side), 1.8, 9, False); u = g.uniform(-.4, .4) * L; m.lathe((u, h - .3, z + side * .2), "x", [(-.16, .11), (-.16, .18), (.16, .18), (.16, .11)], 10); wheel(m, (u, h - .3, z + side * .46), "z", .17, .018); D.conduit(m, [(-L + .5, h - .5, z + side * .04), (-L + .5, .2, z + side * .04)], .035)
    elif k == 1:
        louvre(m, g.uniform(-.2, .2) * L, h - .62, z, yaw, min(1.6, L), .6, .3, .12); D.junction(m, L * .55, 1.45, z, yaw, .5, .7); [D.conduit(m, [(L * .55 + e, 1.8, z + side * .04), (L * .55 + e, h - .05, z + side * .04)], .025) for e in (-.1, .1)]
    else:
        n = max(2, round(L * 1.1))
        for i in range(n): x = -L + .3 + (2 * L - .6) * i / (n - 1); m.box((x - .14, 0, min(z, z + side * .13)), (x + .14, h - .25, max(z, z + side * .13)), .05, base=0, skip="bn" if side > 0 else "bs")
        m.box((-L + .02, h - .3, min(z, z + side * .13)), (L - .02, h - .06, max(z, z + side * .13)), .04, style="clean")
    for _ in range(int(L * 1.3)): hang(m, g.uniform(-L + .1, L - .1), h - .02, z + side * .012, (0, side), g.uniform(.1, .3), g.uniform(.2, .7))


def roof_gear(m, lo, hi, g):
    """And on its roof: spindles of the valves below, a vent, or a hatch with its wheel."""
    c = (lo + hi) / 2; y = hi[1] - .02; w, d = hi[0] - lo[0], hi[2] - lo[2]; k = int(g.integers(3)); u, v = g.uniform(-.2, .2) * w, g.uniform(-.2, .2) * d
    if k == 0: [headstock(m, c[0] + (e if w > d else u), y, c[2] + (v if w > d else e), .9 + .5 * g.uniform(), .5, int(g.choice([0, 90, 180])), .28, .85) for e in (-.8, .6)]
    elif k == 1: goose(m, c[0] + u, y - .2, c[2] + v, 1.7, .26, float(g.choice([0, 90, 180, 270])), .45)
    else: m.box((c[0] + u - .5, y, c[2] + v - .5), (c[0] + u + .5, y + .3, c[2] + v + .5), .06, style="clean"); m.lathe((c[0] + u, y + .3, c[2] + v), "y", [(0, .42), (.06, .42), (.12, .3), (.12, 0)], 14); wheel(m, (c[0] + u, y + .52, c[2] + v), "y", .24)
    x = lo[0] + .4 if g.uniform() < .5 else hi[0] - .4; z = lo[2] + .4 if g.uniform() < .5 else hi[2] - .4; m.tube([(x, y, z), (x + g.uniform(-.1, .1), y + g.uniform(1.4, 2.6), z)], .025, 5, "steel")


def tread_stair(m, x0, x1, z0, z1, y0, y1, gone=.2):
    """What is left of a stair round the inside of a shaft: steel treads held by the wall alone, a string of rail, gaps where they fell."""
    P = [(x0, z0), (x1, z0), (x1, z1), (x0, z1)]; y = y0; i = 0; W = .85
    while y < y1:
        a, b = np.array(P[i % 4]), np.array(P[(i + 1) % 4]); L = np.linalg.norm(b - a); t = (b - a) / L; n = np.array([-t[1], t[0]]); k = int((L - 2 * W) / .27); posts = []
        m.push(a[0], y, a[1], 0); q = n * W + t * W; m.face([(0, 0, 0), (t[0] * W, 0, t[1] * W), (q[0], 0, q[1]), (n[0] * W, 0, n[1] * W)], (0, 1, 0), "steel"); m.face([(0, -.05, 0), (t[0] * W, -.05, t[1] * W), (q[0], -.05, q[1]), (n[0] * W, -.05, n[1] * W)], (0, -1, 0), "steel"); m.pop()
        for j in range(k):
            y += .2
            if m.rng.uniform() < gone: continue
            p = a + t * (W + .27 * j); o = [(p[0], p[1]), (p[0] + t[0] * .25, p[1] + t[1] * .25), (p[0] + t[0] * .25 + n[0] * W, p[1] + t[1] * .25 + n[1] * W), (p[0] + n[0] * W, p[1] + n[1] * W)]
            m.face([(u, y, v) for u, v in o], (0, 1, 0), "steel"); m.face([(u, y - .045, v) for u, v in o], (0, -1, 0), "steel"); m.face([(o[0][0], y - .045, o[0][1]), (o[3][0], y - .045, o[3][1]), (o[3][0], y, o[3][1]), (o[0][0], y, o[0][1])], (-t[0], 0, -t[1]), "steel"); m.face([(o[2][0], y - .045, o[2][1]), (o[3][0], y - .045, o[3][1]), (o[3][0], y, o[3][1]), (o[2][0], y, o[2][1])], (n[0], 0, n[1]), "steel")
            if j % 4 == 1: e = p + n * (W - .04); posts.append((e[0], y + .95, e[1])); m.tube([(e[0], y, e[1]), posts[-1]], .018, 4, "steel")
        if len(posts) > 1: m.tube(posts, .022, 5, "steel")
        i += 1


def thickener(s, x, z, r, h):
    n = 2 * r * math.tan(math.pi / 8); s.at("thickener", "concrete", x, z, 2 * r, n, h, 0, r=r); s.at("tank_side", "concrete", x, z, n, 2 * r, h, 0, draw=False)
    for a in (45, 135): s.turn("tank_side", "concrete", x, z, 2 * r, n, h, a, 0, draw=False)
@D.look("thickener")
def thickener_look(m, lo, hi, q):
    """A round tank above ground: hoops, an overhanging gutter, a truss across it with the stirrer's drive in the middle."""
    r = q["r"]; c = (lo + hi) / 2; x, z = c[0], c[2]; h = hi[1]; k = 40; P = ring(r, k)
    for i in range(k):
        a, b = P[i], P[(i + 1) % k]; o = (a[0] + b[0], 0, a[1] + b[1]); m.face([(x + a[0], 0, z + a[1]), (x + b[0], 0, z + b[1]), (x + b[0], h - .6, z + b[1]), (x + a[0], h - .6, z + a[1])], o, style="wall")
        if i % 2 == 0: m.weed((x + a[0], z + a[1]), (x + b[0], z + b[1]), (o[0], o[2]), 0, .5, 4)
        if i % 5 == 0: m.push(x + a[0], 0, z + a[1], math.degrees(math.atan2(-a[0], -a[1]))); m.prism([(-.2, 0), (.2, 0), (.2, h - .55), (-.2, h - .55)], "z", -.13, .1, base=0, style="wall"); m.pop()
        if m.rng.uniform() < .5: hang(m, x + (r + .5) * a[0] / r, h - .1, z + (r + .5) * a[1] / r, a, .28, m.rng.uniform(.3, .8), False)
    m.lathe((x, 0, z), "y", [(h - .62, r), (h - .3, r + .48), (h, r + .48), (h, r + .38), (h - .22, r + .38), (h - .22, r + .05), (h - .06, r + .05), (h - .06, r - .2), (h - 1.0, r - .2)], 40, "cast"); m.face([(x + a, h - .7, z + b) for a, b in ring(r - .2, 24)], (0, 1, 0), "deep")
    for v in (1.1, 2.3):
        if v < h - .9: m.lathe((x, 0, z), "y", [(v, r), (v, r + .05), (v + .16, r + .05), (v + .16, r)], 40, "steel")
    m.push(x, 0, z, 35)
    for sg in (-1, 1): bow(m, (-r - .3, h + .25, sg * .6), (r + .3, h + .25, sg * .6), 1.9, .9, .1, 8)
    m.box((-r - .3, h + .17, -.55), (r + .3, h + .23, .55), .01, "steel", skip="", base=h); m.box((-.55, h + .2, -.5), (.55, h + .9, .5), .08, "steel"); m.lathe((0, 0, 0), "y", [(h + .9, .4), (h + 1.7, .4), (h + 1.9, .2), (h + 1.9, 0)], 14, "hull", base=h - 2); m.lathe((0, 0, 0), "y", [(h - .8, .16), (h + .2, .16)], 10); m.pop()


def flume(m, axis, at, a0, a1, y, t=.6, side=1):
    """A wall that carried a channel: buttons of a haunch under a trough, stop plates, a spout, seen from both sides."""
    P = lambda u, v, c: (u, v, at + c) if axis == "x" else (at + c, v, u); B = lambda p, q, *k, **o: m.box(np.minimum(p, q), np.maximum(p, q), *k, **o); T = t / 2
    for a, b in D.segments(a0, a1, 3.0):
        for sg in (-1, 1): B(P(a + .01, y - .55, sg * (T - .02)), P(b - .01, y + .02, sg * (T + .13)), .05, style="clean", skip="")
        B(P(a + .01, y - .02, -T), P(b - .01, y + .006, T), 0, "deep")
        for sg in (-1, 1): m.prism([(at + sg * (T - .02), y - 1.0), (at + sg * (T + .13), y - .56), (at + sg * (T - .02), y - .56)], axis, (a + b) / 2 - .14, (a + b) / 2 + .14, style="clean")


# --- What the water did: marks on walls, wood and weed it left ---------------------------------------------------------------
kit.MATERIALS.setdefault("timber", (2, 2))


def band(m, a, b, out, y, h=.16, mat="weed", gaps=.25, step=.7, near=True, seed=0, slope=0.0, beard=0.0):
    """How high it stood: a line of algae ("weed"), crust ("shell"), dried mud ("drift") or damp ("deep") along a wall from a to b
    (x, z), its upper edge level, its lower one ragged, with gaps. y: the height of its upper edge. beard: strands per metre that hang from it."""
    a, b = np.array([a[0], a[1]], float), np.array([b[0], b[1]], float); L = np.linalg.norm(b - a); n = max(2, round(L / step)); t = (b - a) / L; o = unit((out[0], 0, out[1])); full = h; h = h * .4 if beard else h; g = kit.at_random(*(m.stack[-1][0] @ np.array([a[0], y, a[1]]) + m.stack[-1][1]), L, seed + h)
    u = np.linspace(0, L, n + 1); u[1:-1] += g.uniform(-.3, .3, n - 1) * L / n; ph = g.uniform(0, 6.28, 4); f = .56 + .24 * np.sin(u * .9 + ph[0]) + .16 * np.sin(u * 2.3 + ph[1]) + g.uniform(-.34, .30, n + 1); f = np.where(f < gaps, 0, np.clip(f, 0, 1.15))
    if mat == "weed":                                          # not a stripe: blades of wrack side by side, thick here and thin there, each of its own length
        s_ = np.arange(.05, L - .04, (.15 if NEW[0] else .092) if beard else .11); s_ = s_ + g.uniform(-.045, .045, len(s_)); k = np.interp(s_, u, f); k = np.clip(k * (.62 + .5 * np.sin(s_ * 2.9 + ph[2]) * np.sin(s_ * 1.3 + ph[3])) - .30, 0, 1) * 1.7; s_, k = s_[k > .03], k[k > .03]; P, N, U, I = [], [], [], []
        for q, w in zip(s_, k):
            c = np.array([a[0] + t[0] * q, y + slope * q / L + g.uniform(-.05, .02), a[1] + t[1] * q]) + o * g.uniform(.006, .02); T = np.array([t[0], 0, t[1]]); b = g.uniform(.024, .056); l = full * (.07 + (1.0 + .3 * beard) * w * g.uniform(.4, 1)); d = T * g.uniform(-.05, .05) * min(1, l * 3); j = len(P); v = g.uniform()
            P += [c - T * b, c + T * b, c + T * b * .85 + d - (0, l * .55, 0) + o * .012, c - T * b * .85 + d - (0, l * .55, 0) + o * .012, c + d * 1.7 - (0, l, 0)]; N += [o] * 5; U += [(v, 0), (v + b * 2, 0), (v + b * 1.8, l * .55), (v, l * .55), (v + b, l)]; I += [j, j + 2, j + 1, j, j + 3, j + 2, j + 3, j + 4, j + 2]
        if P: e = np.cross(P[2] - P[0], P[1] - P[0]) @ o; m.raw(P, N, U, I if e > 0 else [q for z in range(0, len(I), 3) for q in I[z:z + 3][::-1]], mat, near)
        return
    if mat == "shell":                                        # crusts of barnacles, thickest at the top of the line
        from halls_kit import barnacles
        for i in range(n):
            if f[i] > 0: barnacles(m, (a[0] + t[0] * u[i], y - h * 1.6, a[1] + t[1] * u[i]), (a[0] + t[0] * u[i + 1], y + h * .3, a[1] + t[1] * u[i + 1]), tuple(o), int((u[i + 1] - u[i]) * 15 * f[i]), (.010, .028), .10, near)
        return
    if mat == "drift":                                         # a line that dried on: flecks of mud, close together here, lost there. A strip would end in points and look like a blade
        s_ = np.arange(.05, L - .04, .5 if NEW[0] else .20); s_ = s_ + g.uniform(-.13, .13, len(s_)); k = np.interp(s_, u, f); keep = g.uniform(0, .75, len(s_)) < k; T = np.array([t[0], 0, t[1]]); P, N, U, I = [], [], [], []; W = kit.MATERIALS["drift"][0]
        for q, e in zip(s_[keep], k[keep]):
            c = np.array([a[0] + t[0] * q, y + slope * q / L + g.normal(0, .014) - .03 * g.random() ** 3, a[1] + t[1] * q]) + o * .006; w_ = g.uniform(.03, .15) * (.5 + e); v_ = h * g.uniform(.05, .15) * (.5 + e); q0 = len(P); b_ = np.arange(5) * math.tau / 5 + g.uniform(0, 1.2)
            for x_ in b_: p = c + T * w_ * math.cos(x_) * g.uniform(.7, 1.2) + (0, v_ * math.sin(x_) * g.uniform(.7, 1.2), 0); P.append(p); U.append(((p[0] * t[0] + p[2] * t[1]) / W, p[1] / W))
            N += [o] * 5; I += [q0, q0 + 1, q0 + 2, q0, q0 + 2, q0 + 3, q0, q0 + 3, q0 + 4]
        if P: e = np.cross(P[1] - P[0], P[2] - P[0]) @ o; m.raw(P, N, U, I if e > 0 else [q for z in range(0, len(I), 3) for q in I[z:z + 3][::-1]], mat, near)
        return
    P = lambda i, v, d: np.array([a[0] + t[0] * u[i], v + slope * u[i] / L, a[1] + t[1] * u[i]]) + o * d; run = []
    for i in range(n + 1):
        if f[i] > 0 or (i and f[i - 1] > 0) or (i < n and f[i + 1] > 0): run.append(i)
        if run and (i == n or run[-1] != i):
            if len(run) > 1:
                top = [P(i_, y + g.uniform(-.012, .012) - (h * .25 if f[i_] == 0 else 0), .007) for i_ in run]; low = [P(i_, y - h * max(.27, f[i_]), .009) for i_ in run]; k = len(run); Q = np.array(top + low); T = [q for i_ in range(k - 1) for q in ((i_, i_ + 1, k + i_ + 1), (i_, k + i_ + 1, k + i_))]
                for q in (g.uniform(u[run[0]], u[run[-1]], int((u[run[-1]] - u[run[0]]) * beard) + 1) if beard else ()): hang(m, a[0] + t[0] * q, y - h * .2 + slope * q / L, a[1] + t[1] * q, out, g.uniform(.04, .13), full * g.uniform(.3, 1.6) ** 1.4)
                e = np.cross(Q[T[0][1]] - Q[T[0][0]], Q[T[0][2]] - Q[T[0][0]]) @ o; w, v = kit.MATERIALS.get(mat, (1, 1)); m.raw(Q, [o] * len(Q), [((q[0] * t[0] + q[2] * t[1]) / w, q[1] / v) for q in Q], [c for q in T for c in (q if e > 0 else q[::-1])], mat, near)
            run = []


def scour(m, a, b, out, ys, n=2, thick=.02, mat="seal", near=True):
    """Scratches that sand in the stream cut into a wall: short, thin, nearly level, in loose rows. ys: the heights they lie at."""
    a, b = np.array(a, float), np.array(b, float); L = np.linalg.norm(b - a); t = (b - a) / L; o = np.array([out[0], out[1]], float); g = kit.at_random(*a, *b)
    for y in ys:
        for _ in range(max(1, int(L * n * .45))):
            u0 = g.uniform(0, L * .97); u1 = min(L, u0 + g.uniform(.12, .75)); h = min(.011, thick * .3) * g.uniform(.4, 1); p, q = a + t * u0 + o * .004, a + t * u1 + o * .004; v = y + g.normal(0, .06); e = g.uniform(-.015, .015); c = (p + q) / 2
            m.face([(p[0], v - e, p[1]), (c[0], v - h / 2, c[1]), (q[0], v + e, q[1]), (c[0], v + h / 2, c[1])], (o[0], 0, o[1]), mat, near=near)


def rib(m, axis, u, f, side, y0, y1, wide=.7, out=.14, base=None, foot=.5):
    """A flat pier on a wall's face f (it looks to `side`), its head sloped back, its foot a little wider: what gives a long wall its beat."""
    g = f + side * out; e = f + side * .012; base = y0 if base is None else base; m.prism([(f, y0), (g, y0), (g, y1 - .3), (e, y1), (f, y1)], axis, u - wide / 2, u + wide / 2, base=base)
    if foot: m.prism([(f, y0), (f + side * .148, y0), (f + side * .148, y0 + foot - .06), (g, y0 + foot), (f, y0 + foot)], axis, u - wide / 2 - .09, u + wide / 2 + .09, base=base, style="block")


def log(m, x, y, z, L, r, yaw=0.0, pitch=0.0, stubs=2, sides=6, mat="timber", near=False, crook=1.0):
    """A trunk the sea has peeled: crooked, thinner toward its top, stubs of branches, a splintered end. (x, y, z) is its thick end."""
    from pieces import spin
    g = m.rng; spin(m, x, y, z, yaw, 0, pitch); n = 6; u = np.linspace(0, L, n); c = np.c_[u, np.cumsum(g.normal(0, .035 * crook * L / n * 2, n)) * (u > 0), np.cumsum(g.normal(0, .05 * crook * L / n * 2, n)) * (u > 0)]; R = r * (1.12 - .62 * u / L) * g.uniform(.92, 1.08, n); P, N, U, I = [], [], [], []
    for i in range(n):
        for k in range(sides + 1): t = k * math.tau / sides; d = np.array([0, math.cos(t), math.sin(t)]); q = R[i] * (1 + .10 * math.sin(3 * t + i)); P.append(c[i] + d * q + (g.uniform(-.1, .12) if i in (0, n - 1) and k < sides else 0) * np.array([1, 0, 0]) * r * 4); N.append(d); U.append((u[i] / 2, k / sides * .25))
    for i in range(n - 1):
        for k in range(sides): a = i * (sides + 1) + k; b = a + sides + 1; I += [a, a + 1, b + 1, a, b + 1, b]
    for i, s_ in ((0, -1), (n - 1, 1)):
        k0 = len(P); P.append(c[i] + (s_ * r * .3, 0, 0)); N.append((s_, 0, 0)); U.append((0, .1)); o = i * (sides + 1)
        for k in range(sides): I += [k0, o + k + 1, o + k] if s_ < 0 else [k0, o + k, o + k + 1]
    P = np.array(P); I = np.array(I).reshape(-1, 3); e = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]]); mid = P[I].mean(1); w = np.c_[np.zeros(len(mid)), mid[:, 1:] - np.array([np.interp(mid[:, 0], u, c[:, 1]), np.interp(mid[:, 0], u, c[:, 2])]).T]; cap = np.abs(e[:, 0]) > np.linalg.norm(e[:, 1:], axis=1) * 2
    bad = (e * w).sum(1) < 0; bad[cap] = False; I[bad] = I[bad][:, ::-1]; m.raw(P, N, U, I, mat, near)
    for i in range(stubs): j = int(g.integers(1, n - 1)); t = g.uniform(0, 6.28); d = unit((.7, math.cos(t), math.sin(t))); m.tube([c[j], c[j] + d * (R[j] + L * g.uniform(.05, .16))], R[j] * .34, 4, mat, near)
    m.pop()


def plank(m, x, y, z, L, w=.22, t=.045, yaw=0.0, pitch=0.0, roll=0.0, near=False):
    from pieces import spin
    if NEW[0]: spin(m, x, y, z, yaw, roll, pitch); m.box((-L / 2, -.02, -w / 2), (L / 2, .02, w / 2), .008, "steel", skip="", near=near); m.pop(); return
    spin(m, x, y, z, yaw, roll, pitch); m.box((-L / 2, -t / 2, -w / 2), (L / 2, t / 2, w / 2), 0, "timber", skip="", near=near); m.pop()


def jam(m, x, y, z, yaw, w, h, n=4, weed=5):
    """What the stream pressed against something and left there: trunks across each other, a plank, torn wrack over it. The piece
    stands behind it (+Z of its frame); w wide, h high."""
    g = m.rng; m.push(x, y, z, yaw)
    for i in range(n): f = (i + .5) / n; L = w * g.uniform(.6, 1.05); a = g.uniform(-14, 14); log(m, -L / 2 * math.cos(math.radians(a)) + g.uniform(-.1, .1) * w, .07 + h * .8 * f, -.12 - .16 * (1 - f), L, g.uniform(.05, .11), a * .4, g.uniform(-16, 16), 2)
    plank(m, g.uniform(-.2, .2) * w, h * .55, -.2, w * .7, .2, .04, g.uniform(-10, 10), g.uniform(-24, 24), 70)
    for i in range(weed): hang(m, g.uniform(-.45, .45) * w, h * g.uniform(.35, .95), -.22, (0, -1), g.uniform(.2, .5), g.uniform(.25, .6) * h)
    m.heap(0, -.25, w * .55, .4, .07, 0, "weed", g.uniform(-8, 8), 10, 2, True); m.pop()


def drape(m, p, q, r, n, l=(.3, .9)):
    """Wrack that stayed over a pipe from p to q when the water fell: on both sides of it, unequally long."""
    p, q = np.asarray(p, float), np.asarray(q, float); t = unit(q - p); o = np.array([-t[2], 0, t[0]])
    for _ in range(n):
        c = p + (q - p) * m.rng.uniform(.03, .97); w = m.rng.uniform(.12, .38); top = c + (0, r * .72, 0)
        for sg in (-1, 1): hang(m, *(top + o * sg * r * .74), (o[0] * sg, o[2] * sg), w, m.rng.uniform(*l))
        A = [c + o * math.sin(v) * (r + .012) + (0, math.cos(v) * (r + .012) + (.02 if abs(v) < .5 else 0), 0) for v in np.linspace(-.92, .92, 6)]
        for u, v in zip(A, A[1:]): m.face([u - t * w / 2, v - t * w / 2, v + t * w / 2, u + t * w / 2], tuple((u + v) / 2 - c), "weed", near=True)


def staff(m, x, y0, z, yaw, h, w=.2):
    """A tide staff on a wall: a pale plate, short and long marks, no figures."""
    m.push(x, y0, z, yaw); m.box((-w / 2, 0, -.035), (w / 2, h, 0), .006, "cast", skip="s", base=-3, style="clean")
    for i in range(1, int(h / .2)): l = w * (.78 if i % 5 == 0 else .36); m.face([(w / 2 - l, i * .2 - .014, -.037), (w / 2, i * .2 - .014, -.037), (w / 2, i * .2 + .014, -.037), (w / 2 - l, i * .2 + .014, -.037)], (0, 0, -1), "seal", near=True)
    m.pop()


# --- What makes a tank a settling tank ----------------------------------------------------------------------------------------
def flights(m, x0, x1, z0, z1, y, step=3.4, w=.12, h=.19, gone=.18, head=True):
    """A chain scraper on a tank's floor: boards across the tank on two chains and two steel strips, which pushed the mud to one end. Runs along z."""
    g = m.rng; us = (x0 + .5, x1 - .5)
    for u in us: m.box((u - .09, y - .02, z0), (u + .09, y + .022, z1), 0, "steel", skip="b"); m.tube([(u, y + .12, z0 + .3), (u, y + .10, (z0 + z1) / 2), (u, y + .12, z1 - .3)], .03, 4, "steel")
    for z in np.arange(z0 + .9, z1 - .4, step):
        k = g.uniform(); a = 0 if k > gone * 1.6 else g.uniform(-9, 9)
        if k < gone: continue
        m.push((x0 + x1) / 2, y + .02, z, a); L = (x1 - x0) / 2; m.box((-L, 0, -w / 2), (L * (1 if k > .3 else .55), h, w / 2), 0, "steel" if NEW[0] else "timber", skip="b"); [m.box((u - (x0 + x1) / 2 - .07, .01, w / 2), (u - (x0 + x1) / 2 + .07, h + .03, w / 2 + .08), 0, "steel", skip="b", near=True) for u in (() if NEW[0] else us)]; m.pop()
        if g.uniform() < .5: m.heap((x0 + x1) / 2 + g.uniform(-1, 1), z + .3, L * .7, .3, .07, y, "silt", 0, 9, 2, True)


def furrows(m, x0, x1, z0, z1, y, n=7, along="z"):
    """The lines a scraper drew in the mud."""
    g = m.rng
    for i in range(n):
        u = x0 + (x1 - x0) * (i + .5 + g.uniform(-.2, .2)) / n; a, b = z0 + g.uniform(0, .25) * (z1 - z0), z1 - g.uniform(0, .25) * (z1 - z0); w = g.uniform(.05, .16); c = (a + b) / 2; q = [(u, y + .012, a), (u + w, y + .012, c), (u + g.uniform(-.1, .1), y + .012, b), (u - w, y + .012, c)]
        m.face(q if along == "z" else [(p[2], p[1], p[0]) for p in q], (0, 1, 0), "deep")


def rings(m, x, z, y, rs, mat="deep", w=.2):
    """Stains in rings on the floor of a round tank: what was left each time the level fell."""
    g = m.rng
    for r in rs:
        a0 = g.uniform(0, 6.28); n = 30; f = lambda k: r * (1 + .012 * math.sin(3 * k * math.tau / n + a0))
        for k in range(n):
            h = w * (.55 + .45 * math.sin(2 * k * math.tau / n + a0)) * (.6 + .4 * math.sin(5 * k * math.tau / n + r));
            if h < .03: continue
            a, b = k * math.tau / n, (k + 1) * math.tau / n; m.face([(x + math.cos(a) * f(k), y, z + math.sin(a) * f(k)), (x + math.cos(b) * f(k + 1), y, z + math.sin(b) * f(k + 1)), (x + math.cos(b) * (f(k + 1) + h), y, z + math.sin(b) * (f(k + 1) + h)), (x + math.cos(a) * (f(k) + h), y, z + math.sin(a) * (f(k) + h))], (0, 1, 0), mat)


def launder(s, axis, f, side, a0, a1, y, w=.46, h=.5, spout=True):
    """A trough along a tank's wall that the clean water ran over into, f the wall's face, y its rim. Solid; drawn by `finish`."""
    lo, hi = sorted((f, f + side * w)); s.box("launder", "concrete", *((a0, a1, lo, hi) if axis == "x" else (lo, hi, a0, a1)), y - h, y, axis=axis, side=side, spout=spout)
@D.look("launder")
def launder_look(m, lo, hi, q):
    """Cast trough on brackets, a steel lip with teeth bolted to it, weed that hangs from every tooth's wet end, a stain below."""
    i = 0 if q["axis"] == "x" else 2; sg = q["side"]; w = hi[2 - i] - lo[2 - i]; L = hi[i] - lo[i]; h = hi[1] - lo[1]; yaw = (0 if sg < 0 else 180) if i == 0 else (90 if sg < 0 else -90); c = (lo + hi) / 2; f = lo[2 - i] if sg > 0 else hi[2 - i]      # in its frame the wall is z = 0, the tank toward -z
    m.push(*((c[0], lo[1], f) if i == 0 else (f, lo[1], c[2])), yaw); a = L / 2; m.prism([(0, 0), (-w * .55, 0), (-w, .16), (-w, h - .10), (0, h - .10)], "x", -a, a, base=-2, style="clean"); m.box((-a, h - .16, -w), (a, h - .02, -w + .1), .0, style="clean", skip="b"); m.face([(-a, h - .09, -w + .1), (a, h - .09, -w + .1), (a, h - .09, -.01), (-a, h - .09, -.01)], (0, 1, 0), "deep")
    n = max(3, round(L / .3)); m.box((-a, h - .20, -w - .022), (a, h - .05, -w - .006), 0, "steel", skip="b", base=-3)
    for k in range(n): u = -a + (k + .5) * L / n; m.face([(u - L / n * .5, h - .05, -w - .016), (u, h - .05, -w - .016), (u - L / n * .25, h + .0, -w - .016)], (0, 0, -1), "steel", near=True); m.face([(u - L / n * .5, h - .05, -w - .010), (u, h - .05, -w - .010), (u - L / n * .25, h + .0, -w - .010)], (0, 0, 1), "steel", near=True)
    for u in np.arange(-a + .7, a, 2.2): m.prism([(0, 0), (-w * .5, 0), (0, -.42)], "x", u - .09, u + .09, base=-2, style="clean")
    for _ in range(int(L * .6)): hang(m, m.rng.uniform(-a + .1, a - .1), h - .19, -w - .02, (0, -1), m.rng.uniform(.08, .3), m.rng.uniform(.15, .75))
    if q["spout"]: m.box((a - .02, .06, -w * .8), (a + .05, h - .05, -.06), .01, "steel", skip="w")
    m.pop()


@D.look("trash_rack")
def trash_rack(m, lo, hi, q):
    """The part of a screen that held: flat bars from floor to lid in a frame, two of them bent; stubs of the rest hang from the lid."""
    ax = 0 if hi[0] - lo[0] > hi[2] - lo[2] else 2; c = (lo + hi) / 2; L = hi[ax] - lo[ax]; m.push(c[0], lo[1], c[2], 0 if ax == 0 else 90); H = hi[1] - lo[1]; a = L / 2
    for y in (.1, H * .55, H - .1): m.box((-a, y - .05, -.06), (a, y + .05, .06), .008, "steel", skip="")
    for u in np.arange(-a + .06, a, .13): b = m.rng.uniform(-.14, .14) if m.rng.uniform() < .25 else 0; m.tube([(u, 0, 0), (u + b, H * .4, -abs(b)), (u, H, 0)], .018, 4, "steel")
    d = 1 if ax == 0 else 1
    for u in np.arange(a + .1, a + 2.3, .26): l = m.rng.uniform(.08, .5); m.tube([(d * u, H, 0), (d * u + m.rng.uniform(-.1, .1), H - l, m.rng.uniform(.05, .3))], .018, 4, "steel", True)
    for _ in range(6): hang(m, m.rng.uniform(-a, a), H * m.rng.uniform(.4, .9), -.07, (0, -1), .25, m.rng.uniform(.2, .6))
    m.pop()


def duckboards(m, x, y, z, yaw, L=2.8):
    """Three boards on two battens, laid down to keep feet out of the wet. (x, y, z): the middle, on the floor."""
    if NEW[0]: import shells; return shells.deck(m, x, y, z, yaw, L)
    m.push(x, y, z, yaw); L /= 2; [m.box((-L + m.rng.uniform(0, .1), .05, u - .11), (L - m.rng.uniform(0, .12), .09, u + .11), 0, "timber", skip="b") for u in (-.24, 0, .24)]; [m.box((u - .05, 0, -.36), (u + .05, .05, .36), 0, "timber", skip="b") for u in (-L * .7, L * .7)]; m.pop()


def collar(m, x, z, r, y, h, mat="weed", beard=0.0, seed=0):
    """A band round a square pier at (x, z) of half width r."""
    for k, (a, b, o) in enumerate((((-1, -1), (1, -1), (0, -1)), ((-1, 1), (1, 1), (0, 1)), ((-1, -1), (-1, 1), (-1, 0)), ((1, -1), (1, 1), (1, 0)))): band(m, (x + a[0] * r, z + a[1] * r), (x + b[0] * r, z + b[1] * r), o, y, h, mat, .05, .4, mat != "weed", seed + k, 0, beard)


# --- The ground ---------------------------------------------------------------------------------------------------------------
def mud(m, sunk=lambda x, z: "deep"):
    """What drifts on mud is the same mud, also at the bottom of a tank, a cellar or a channel and beyond the site's border: no pale
    piece with a hard rim. On a cast floor it stays the dry, pale kind.
    sunk: what the floors below the ground are covered with. Call it before anything is heaped."""
    def soft(x, z, y=0.0, mat="silt"):
        if mat not in ("silt", "sand"): return mat
        if y < -.5: return sunk(x, z)
        q = m.ground_at(x, z) if m.ground_at is not None else None; return mat if q is None or abs(q[0] - y) > .12 or q[1] in ("silt", "sand", "deep", "road") else "drift"
    m._soft = soft


def strew(s, m, x0, x1, z0, z1, n, stones=.3):
    """Torn wrack, shells and stones that the tide left on open ground, where nothing stands: in small lines and knots."""
    solid = [(q["lo"], q["hi"]) for q in s.solids if q["lo"][1] < .3 and q["hi"][1] > -.2 and "ramp" not in q]
    for _ in range(n):
        x, z = m.rng.uniform(x0, x1), m.rng.uniform(z0, z1); u = m.rng.uniform()
        if any(c[0] - .8 < x < c[1] + .8 and c[2] - .8 < z < c[3] + .8 for c in s.cuts) or any(a[0] - .6 < x < b[0] + .6 and a[2] - .6 < z < b[2] + .6 for a, b in solid): continue
        if any(r["lo"][0] < x < r["hi"][0] and r["lo"][2] < z < r["hi"][2] and abs(r["lo"][1]) < .5 for r in s.rooms): continue
        if u < stones: m.rubble(x, z, .7, 5, 0, (.06, .22))
        else: m.litter(x, z, m.rng.uniform(.5, 1.5), int(m.rng.integers(4, 10)), 0, "tide", 1.25, m.rng.uniform(.2, .7), m.rng.uniform(0, 180))


def shore(s, m, sides="ensw", step=8.5, rings=3):
    """The border of a site is a straight line between two grounds that hold their water differently: banks of mud lie across it."""
    g = np.random.default_rng(3); soft = lambda x, z: (lambda q: q is None or (abs(q[0]) < .05 and q[1] in ("silt", "sand", "road")))(m.ground_at(x, z))
    for k in sides:
        a0, a1 = (s.z0, s.z1) if k in "ew" else (s.x0, s.x1); u = a0
        while u < a1:
            u += step * g.uniform(.45, 1.0); d = g.uniform(-1.3, .9); rx, rz = g.uniform(4.0, 6.4), g.uniform(1.6, 3.4)
            x, z, i = dict(e=(s.x1 - d, u, (-1, 0)), w=(s.x0 + d, u, (1, 0)), s=(u, s.z1 - d, (0, -1)), n=(u, s.z0 + d, (0, 1)))[k]
            if not all(soft(x + i[0] * v + i[1] * w_, z + i[1] * v + i[0] * w_) for v in (.5, 3.5) for w_ in (-3, 0, 3)): continue
            m.heap(x, z, rx, rz, g.uniform(.05, .10), 0, "silt", (90 if k in "ew" else 0) + g.uniform(-24, 24), 18, 3)
