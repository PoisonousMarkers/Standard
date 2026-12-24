"""Marigold: an old lightship aground on her sandbank, bow to the west, her stern broken open to the frames. Ground +3 m.

You walk in through the plates that were cut out of her, up to the deck and the house, or at low water under her bottom,
where the current has dug a pool, and up through the torn floor. She is older than the Barrage: riveted, round, no concrete.
"""
import math
import numpy as np
from place import Site
from kit import MATERIALS, PLAIN, unit
import dress as D
import fittings as F
import halls_kit as W_
import hulks as K
from props import put
from causeway import DRIFT, chains, cover, foot, lean, lengthwise, pipe_piles, settle, shelter, shelters, track

MATERIALS.setdefault("cabin", (4, 4)); MATERIALS.setdefault("lightship", (16, 8)); PLAIN.setdefault("pond", dict(color=(.016, .017, .014), rough=.05))      # painted plates from inside, and her side: ship_textures.py
BEAM, SHOULDER, BREAK = 4.65, -11.0, 9.0                    # half breadth, where the bow begins to narrow, where the stern broke off
FLOOR, DECK, RAIL, FORE, FORE_RAIL = .3, 3.9, 5.1, 5.1, 6.3  # heights: hold floor, deck, bulwark; the same two of the forecastle
# holes in her sides: side, x, x, foot, top
CUTS = [(-1, -6.5, -2.5, 0, 2.9), (1, -6.4, -4, 0, 2.6), (-1, -18, -16.6, 0, 2.5), (-1, -10, -8.4, DECK, 9), (1, -13, -11, DECK, 9)]
RIBS = [(10.6, 6.3, 5.9), (11.7, 0, 6.1), (12.8, 6.0, 5.7), (13.9, 0, 5.8), (15.0, 5.2, 5.6), (16.1, 0, 5.1), (17.2, 4.4, 4.9), (18.3, 0, 4.0), (19.4, 3.1, 4.3)]      # x, height on the bank side (0: gone) and on the other


# --- Earth: any height function as strips of ramps and level boxes ----------------------------------------------------
def strips(s, xs, zr, h, base, tol=.07, skip=0.0):
    """Collision for the ground y = h(x, z): strips along z, one for each step of `xs`, simplified to `tol` metres.
    zr(x) gives where the strip begins and ends. Pieces that are no higher than `skip` are left out if it is not None."""
    for x0, x1 in zip(xs, xs[1:]):
        x = (x0 + x1) / 2; z0, z1 = zr(x); n = max(2, int((z1 - z0) / .5)); zs = np.linspace(z0, z1, n + 1); hs = np.array([h(x, z) for z in zs]); keep = [0, n]
        def split(a, b):
            if b - a < 2: return
            line = hs[a] + (hs[b] - hs[a]) * (zs[a:b + 1] - zs[a]) / (zs[b] - zs[a]); e = np.abs(hs[a:b + 1] - line); k = int(e.argmax())
            if e[k] > tol: keep.append(a + k); split(a, a + k); split(a + k, b)
        split(0, n); keep.sort()
        for a, b in zip(keep, keep[1:]):
            ya, yb = float(hs[a]), float(hs[b])
            if skip is not None and max(ya, yb) <= skip + .02: continue
            if abs(ya - yb) < .03: s.box("earth", "ground", x0, x1, zs[a], zs[b], base, (ya + yb) / 2, draw=False)
            else: s.ramp("earth", x0, x1, float(zs[a]), float(zs[b]), ya, yb, "z", base=base); s.solids[-1]["draw"] = False


def patch(m, P, mat, uv=None, out=(0, 1, 0), near=False):
    """A smooth surface through a grid of points (a, b, 3), looking roughly to `out`."""
    P = np.asarray(P, float); a, b = P.shape[:2]; du, dv = np.gradient(P, axis=0), np.gradient(P, axis=1); N = np.cross(du, dv)
    N /= np.maximum(np.linalg.norm(N, axis=2, keepdims=True), 1e-9); O = np.broadcast_to(np.asarray(out, float), P.shape); turn = (N * O).sum() < 0
    if turn: N = -N
    N = np.where(np.linalg.norm(N, axis=2, keepdims=True) > .5, N, O)      # where points fall together, as in the middle of a bowl
    w, h = MATERIALS.get(mat, (1, 1)); uv = np.stack([P[..., 0] / w, -P[..., 2] / h], -1) if uv is None else np.asarray(uv, float)
    idx = []
    for i in range(a - 1):
        for j in range(b - 1):
            p, q, r, t = i * b + j, (i + 1) * b + j, (i + 1) * b + j + 1, i * b + j + 1; idx += [p, r, q, p, t, r] if turn else [p, q, r, p, r, t]
    m.raw(P.reshape(-1, 3), N.reshape(-1, 3), uv.reshape(-1, 2), idx, mat, near)


def bowl(m, h, cx, cz, rim, rect, bands, sides=52):
    """The skin of a pit: rings round (cx, cz) out to rim(angle), then on to the rectangle that was cut. bands: (share, material)."""
    x0, x1, z0, z1 = rect; an = sorted([i * math.tau / sides for i in range(sides)] + [math.atan2(z - cz, x - cx) % math.tau for x in (x0, x1) for z in (z0, z1)]); an.append(an[0] + math.tau)
    edge = lambda a: min((x1 - cx if math.cos(a) > 0 else x0 - cx) / math.cos(a) if abs(math.cos(a)) > 1e-6 else 1e9, (z1 - cz if math.sin(a) > 0 else z0 - cz) / math.sin(a) if abs(math.sin(a)) > 1e-6 else 1e9)
    at = 0.0
    for f, mat in bands:
        rs = np.linspace(at, f, max(2, int(round((f - at) / .09)) + 1)); at = f
        patch(m, [[(cx + r * rim(a) * math.cos(a), h(cx + r * rim(a) * math.cos(a), cz + r * rim(a) * math.sin(a)), cz + r * rim(a) * math.sin(a)) for a in an] for r in rs], mat)
    patch(m, [[(cx + d * math.cos(a), 0, cz + d * math.sin(a)) for a in an for d in [rim(a) * at if k == 0 else edge(a)]] for k in (0, 1)], bands[-1][1])


ease = lambda t: (lambda q: q * q * (3 - 2 * q))(min(1.0, max(0.0, t)))
POOL, PIT = (7, -5), (-6, 20, -19.5, 9.5)                   # the scour pool's middle, and the ground cut for it
WATER = -1.612                                              # what the ebb leaves standing in it
def pool_rim(a): return (1 + .10 * math.sin(2 * a + .6) + .07 * math.sin(3 * a + 2) + .03 * math.sin(5 * a)) / math.hypot(math.cos(a) / 10, math.sin(a) / 11)
def pool(x, z):
    d = math.hypot(x - POOL[0], z - POOL[1]); return 0.0 if d < 1e-6 and False else -1.6 * ease((1 - d / pool_rim(math.atan2(z - POOL[1], x - POOL[0]))) / .7)
def scour(m):
    """The skin of the pool as the ebb leaves it: a lip that slumps in lobes, small steps where the sand slid, rills that run down to the wet
    middle, a line of wrack and stones. It keeps to pool() within 7 cm, for that is what you walk on."""
    g = np.random.default_rng(11); ph = g.uniform(0, 6.28, 24); cx, cz = POOL; x0, x1, z0, z1 = PIT; n = 168; an = [i * math.tau / n for i in range(n)]
    wave = lambda a, ks, o: sum(math.sin(k * a + ph[o + i]) / (i + 1.5) for i, k in enumerate(ks))
    rill = [(g.uniform(0, math.tau), g.uniform(.05, .10), g.uniform(.6, 1)) for _ in range(17)]
    def y(a, f):
        r = f * pool_rim(a); x, z = cx + r * math.cos(a), cz + r * math.sin(a); h = pool(x, z)
        if f >= 1.0: return x, 0.0, z
        lip = math.exp(-((f - .93) / .045) ** 2); step = math.exp(-((f - .80 - .03 * wave(a, (5, 9, 14), 0)) / .022) ** 2); e = .055 * lip * wave(a, (7, 12, 19, 31), 4) - .045 * step + .022 * math.sin(38 * f + 4 * wave(a, (3, 6), 9)) * ease((f - .3) / .3) * ease((1 - f) / .2)
        for b, w, d in rill:
            q = (a - b - .10 * math.sin(9 * f + b * 7) + math.pi) % math.tau - math.pi; e -= .065 * d * math.exp(-(q / (w * (.45 + .4 * f))) ** 2) * ease((f - .38) / .2) * ease((.97 - f) / .12)
        if f < .66: q = math.hypot((x - 5.9) / 3.5, (z + 6.5) / 2.7) + .07 * wave(a, (3, 5, 8), 9) + .05 * math.sin(2.3 * x + 1.7 * z); w = ease((.66 - f) / .2); e = e * (1 - w) + w * (.055 - .125 * ease((1.25 - q) / .5) + .010 * math.sin(5 * x - 3 * z))      # a hollow at one side of the middle, which holds the water
        return x, min(h + float(np.clip(e, -.07, .06)), 0.0), z
    band = {"silt": lambda a: 0.0, "sand": lambda a: .86 + .05 * wave(a, (4, 9, 15, 27), 16) + .025 * math.sin(41 * a)}; names = list(band)
    for i, k in enumerate(names):
        lo = band[k]; hi = band[names[i + 1]] if i < 1 else (lambda a: 1.0); rows = (18, 5)[i]; dip = (-.004, 0)[i]
        patch(m, [[(lambda q: (q[0], q[1] + dip, q[2]))(y(a, lo(a) + (hi(a) + (.03 if i < 1 else 0) - lo(a)) * t)) for a in [*an, math.tau]] for t in np.linspace(0, 1, rows)], k)
    edge = lambda a: min((x1 - cx if math.cos(a) > 0 else x0 - cx) / math.cos(a) if abs(math.cos(a)) > 1e-6 else 1e9, (z1 - cz if math.sin(a) > 0 else z0 - cz) / math.sin(a) if abs(math.sin(a)) > 1e-6 else 1e9)
    al = sorted([*an, *[math.atan2(z - cz, x - cx) % math.tau for x in (x0, x1) for z in (z0, z1)]]); al.append(al[0] + math.tau)
    patch(m, [[(cx + d * math.cos(a), 0, cz + d * math.sin(a)) for a in al for d in [pool_rim(a) if k == 0 else edge(a)]] for k in (0, 1)], "sand")
    patch(m, [[(cx + f * .62 * pool_rim(a) * math.cos(a), WATER, cz + f * .62 * pool_rim(a) * math.sin(a)) for a in [*an[::7], math.tau]] for f in (0, .5, 1)], "pond")
    st = []                                                  # stones washed out on the lip and at the wet edge, in knots
    for k in ph[:9]:
        for _ in range(14): a = k + g.normal(0, .13); f = (.9 if _ % 3 else .5) + g.normal(0, .045); x, h, z = y(a, f); st.append((x, h, z, .07 + .30 * g.random() ** 3))
    W_.cobbles(m, st)
    spots = []
    for _ in range(420):                                     # the line of wrack that the last tide left half way up
        a = g.uniform(0, math.tau); f = .70 + .03 * wave(a, (3, 5, 8), 20) + g.normal(0, .012)
        if .5 + .5 * math.sin(3 * a + ph[3]) + .3 * math.sin(11 * a) > .45: x, h, z = y(a, f); spots.append(((x, h + .035, z), (.35 * math.cos(a) * -1 + g.normal(0, .3), 1, .35 * math.sin(a) * -1 + g.normal(0, .3)), g.uniform(.2, .9)))
    W_.tress(m, spots, (.12, .36), (.02, .05), 4)


def drift(x, z):
    """The sand piled up against her side, high enough to climb aboard from."""
    return 2.3 * ease((x + 24) / 9) * ease((-6.7 - x) / 5) * ease((18 - z) / 12.5) ** .85 * (ease((z + 2.5) / 3) if x < -20.2 else 1)


def fallen(x, y):
    """How far her side has fallen in where the deck no longer holds it apart, at x and at this height."""
    v = max(0.0, y - 1.5); return ease((x - BREAK) / 4) * (1 - ease((x - 15.6) / 2.2)) * (.10 * v + .070 * v * v)


# --- The hull -----------------------------------------------------------------------------------------------------------
def tip(y): return -21.6 - .30 * y - .012 * y * y
def half(x, y):
    """Half her breadth."""
    if x > 12: return BEAM * (1 - .5 * ((x - 12) / 10) ** 2)
    if x >= SHOULDER: return BEAM
    t = min(1.0, (SHOULDER - x) / (SHOULDER - tip(y))); return BEAM * (1 - t ** (1.7 + .12 * y)) + .05 * max(0, y - 2.5) * t * (1 - t)
def top(x): return RAIL if x > -12.6 else FORE_RAIL + .5 * (max(0, -14 - x) / 9.5) ** 2 if x < -14 else RAIL + (FORE_RAIL - RAIL) * ease((-12.6 - x) / 1.4)


def pierced(s, name, kind, x0, x1, z0, z1, y0, y1, holes, **k):
    """A level plate with rectangular holes (x0, x1, z0, z1)."""
    xs = sorted({x0, x1, *[min(max(v, x0), x1) for h in holes for v in h[:2]]})
    for a, b in zip(xs, xs[1:]):
        at = z0
        for h in sorted((h for h in holes if h[0] < (a + b) / 2 < h[1]), key=lambda h: h[2]):
            if h[2] > at: s.box(name, kind, a, b, at, h[2], y0, y1, **k)
            at = h[3]
        if z1 > at: s.box(name, kind, a, b, at, z1, y0, y1, **k)


def steel_wall(s, *a, **k):
    s.wall(*a, kind="hull", **k); s.steel.append(s.walls.pop())


WELL = (-3.2, 1.42, 2.85, 4.35)                              # the stair from the hold to the deck
TORN = (5, 8, -3, 0)                                         # the hole in the hold's floor over the pool


def ship(s):
    side = lambda sg, a, b, c, y0, y1, t=.3: y1 - y0 > .01 and s.box("hull_side", "hull", a, b, sg * (c - t), sg * c, y0, y1, draw=False)
    bow = [round(-22 + .75 * i, 3) for i in range(15)] + [SHOULDER]
    for sg in (-1, 1):
        cuts = [c for c in CUTS if c[0] == sg]; xs = sorted({SHOULDER, BREAK, *[x for x in bow if x > -19.5], *[v for c in cuts for v in c[1:3]]})
        for a, b in zip(xs, xs[1:]):
            c = half((a + b) / 2, 1.4); mid = (a + b) / 2; at = 0
            for q in sorted((q for q in cuts if q[1] < mid < q[2]), key=lambda q: q[3]): side(sg, a, b, c, at, q[3]); at = q[4]
            if at < 5: side(sg, a, b, c, at, FORE_RAIL if mid < -13.3 else RAIL)
    for a, b in zip(bow, bow[1:]):                           # the stem is closed: a chain locker
        c = half((a + b) / 2, 1.4)
        if b <= -18.9: s.box("stem", "hull", a, b, -c, c, 0, FORE, draw=False); [s.box("stem", "hull", a, b, sg * (c - .3), sg * c, FORE, FORE_RAIL, draw=False) for sg in (-1, 1)]
        else:
            s.box("hold_floor", "hull", a, b, -c, c, 0, FLOOR, draw=False)
            if b <= -13.9: s.box("fore_deck", "hull", a, b, -c, c, DECK - .3, FORE, draw=False)
            else: s.box("fore_deck", "hull", a, b, -c, c, DECK - .3, DECK, draw=False)
    pierced(s, "hold_floor", "hull", SHOULDER, BREAK, -BEAM, BEAM, 0, FLOOR, [TORN])
    pierced(s, "ship_deck", "hull", SHOULDER, BREAK, -BEAM, BEAM, DECK - .3, DECK, [WELL])
    steel_wall(s, "bulkhead", -13, -13, -4.1, 4.1, DECK - .3 - FLOOR, [(-1.6, 1.4, 2.3)], t=.2, y=FLOOR)
    steel_wall(s, "bulkhead", 2.6, 2.6, -4.35, 4.35, DECK - .3 - FLOOR, [(-2.6, 2.0, 2.5), (3.3, 1.4, 2.3)], t=.2, y=FLOOR)
    for i in range(12): s.box("ship_step", "hull", WELL[0] + .385 * i, WELL[1] if i == 11 else WELL[0] + .385 * (i + 1), WELL[2], WELL[3], FLOOR, FLOOR + .3 * (i + 1), n=i)
    s.box("ship_rail", "thin", WELL[0] - .05, WELL[1] - .6, WELL[2] - .06, WELL[2], DECK, DECK + 1.0); s.box("ship_rail", "thin", WELL[0] - .06, WELL[0], WELL[2], WELL[3], DECK, DECK + 1.0)
    # the house on her deck, the closed wheelhouse on that, a funnel; lockers to climb up by
    steel_wall(s, "house", -4.5, 6, -2.7, -2.7, 3.1, [(-2.4, 1.2, 2.2)], t=.24, y=DECK); steel_wall(s, "house", -4.5, 6, 2.7, 2.7, 3.1, [(2.8, 1.2, 2.2)], t=.24, y=DECK)
    steel_wall(s, "house", -4.5, -4.5, -2.7, 2.7, 3.1, [], t=.24, y=DECK); steel_wall(s, "house", 6, 6, -2.7, 2.7, 3.1, [(-.6, 1.2, 2.2)], t=.24, y=DECK)
    s.box("house_roof", "hull", -4.9, 6.4, -3.1, 3.1, DECK + 3.1, DECK + 3.3); s.box("wheelhouse", "hull", -2.6, 1.4, -2.0, 2.0, DECK + 3.3, DECK + 5.9)
    s.box("funnel", "hull", 3.0, 4.6, -.7, .7, DECK + 3.3, DECK + 6.6); s.box("deck_locker", "hull", -6.3, -4.75, -1.0, 1.0, DECK, DECK + 1.4)
    s.box("windlass", "hull", -17.6, -16.4, -1.3, 1.3, FORE, FORE + 1.2)
    # the lantern mast goes down to her keel; it leans, so its body does too
    for i in range(7): x, z = mast(i * 3 + 1.5); s.box("mast", "hull", x - .42, x + .42, z - .42, z + .42, max(FLOOR, i * 3), i * 3 + 3, draw=False)
    x, z = mast(18); s.box("lantern", "hull", x - 1.3, x + 1.3, z - 1.3, z + 1.3, 16.4, 20, draw=False)
    s.box("davit_boat", "hull", -1.6, 4.8, -6.6, -4.75, 5.3, 6.3)
    # in the hold
    s.box("engine", "hull", 3.6, 7.4, 1.0, 2.5, FLOOR, 2.2); s.box("engine_foot", "hull", 5.4, 6.8, -2.9, -1.7, -1.7, -.8)
    s.box("ship_crate", "hull", -12.2, -10.2, 1.6, 3.6, FLOOR, FLOOR + 2.5); s.box("ship_crate", "hull", -9.8, -8.4, 2.4, 3.8, FLOOR, FLOOR + 1.2)
    s.box("ship_crate", "hull", -2.4, -1.2, .2, 1.4, FLOOR, FLOOR + 1.2)
    s.box("locker_row", "hull", -12.8, -12.2, -4.0, -2.7, FLOOR, FLOOR + 1.9, face=(1, 0)); s.box("hold_shelf", "thin", -1.3, 2.3, 3.0 - 6.9, 3.6 - 6.9, FLOOR, FLOOR + 2.1)
    s.box("chart_table", "hull", -4.3, -3.4, -2.5, -.6, DECK, DECK + .95); s.box("bunk", "thin", -1.6, .5, 1.55, 2.5, DECK, DECK + 1.75); s.box("stove", "hull", 5.0, 5.7, 1.7, 2.4, DECK, DECK + .9); s.box("locker_row", "hull", .8, 2.0, 2.05, 2.55, DECK, DECK + 1.9, face=(0, -1))
    # frames that still stand where the stern broke off, a few plates on them, sternpost and rudder
    for x, a, b in RIBS:                                     # upright to shoulder height, then falling in like ribs; over the pool they end at the turn of her bilge
        for sg, top_ in ((-1, a), (1, b)):
            if not top_: continue
            c = half(x, 0); foot_ = 0.0 if pool(x, sg * (c - .6)) < -1.2 else -1.7 if x < 16 else -.5; box = lambda i, o, y0, y1: s.box("rib", "hull", x - .15, x + .15, *sorted((sg * (c - i), sg * (c - o))), y0, y1, draw=False)
            box(.4, 0, foot_, min(2.6, top_))
            for y0, y1 in ((2.6, 3.9), (3.9, 5.2), (5.2, 7.0)):
                if top_ > y0 + .15: y1 = min(y1, top_); box(fallen(x, y1) + .25, fallen(x, y0), y0, y1)
    for x0, x1, sg in ((10.6, 12.8, 1), (12.8, 15, 1), (15.15, 17.05, -1)): c = half((x0 + x1) / 2, 0); s.box("rib_plate", "hull", x0, x1, sg * (c - .3), sg * c, -1.0, 2.5, draw=False)
    s.box("sternpost", "hull", 21.2, 21.7, -.25, .25, 0, 5.0, draw=False); s.box("rudder", "hull", 21.7, 23.6, -.2, .2, 0, 3.6, draw=False)


LEAN = (-.040, -.055)                                        # of the lantern mast: metres of x and z for each metre up
def mast(y): return -8 + LEAN[0] * (y - DECK), LEAN[1] * (y - DECK)


def layout():
    s = Site("marigold", "Marigold lightship", 3, -45, 45, -40, 40, floor=-2.6); s.steel = []; DRIFT[0] = "sand"
    s.surface(-45, 45, -40, 40, "sand"); s.surface(13, 25, 17.5, 26, "silt")
    s.cut(*PIT, -1.75); strips(s, [PIT[0] + i for i in range(27)], lambda x: PIT[2:], pool, -2.6, skip=None)
    strips(s, [-24 + i for i in range(13)] + [-11.5 + .5 * i for i in range(10)], lambda x: (half(x, 1) if x < SHOULDER else BEAM, 18.0), drift, -.4)
    ship(s)
    s.ramp("sill", -6.7, -2.3, -6.3, -BEAM, 0, FLOOR, "z", base=-.2); s.ramp("sill", -6.6, -3.8, BEAM, 6.3, FLOOR, 0, "z", base=-.2)
    box = lambda x, z, along="x", y=0: s.at("sealed_box", "hull", x, z, 6.1 if along == "x" else 2.5, 2.5 if along == "x" else 6.1, 2.5, y, along=along)
    # aboard from the bank side: a chest, a box, the gap in the bulwark
    s.box("sealed_box", "hull", -13.9, -7.8, -7.35, -4.85, 0, 2.5, along="x"); s.box("chest", "hull", -15.4, -14.0, -7.3, -5.5, 0, 1.2)
    # the salvage yard on the bank side: a roof over two boxes, and sheerlegs that lift what is cut out of her
    box(-9, -25.4); box(-9, -19.6); s.box("shelter_roof", "roof", -12.4, -5.6, -26.3, -18.7, 3.1, 3.3)
    for x in (-11.8, -6.2):
        for z in (-25.4, -19.6): s.at("shelter_post", "hull", x, z, .3, .3, .6, 2.5)
    s.at("plate_stack", "hull", 3, -26.6, 3.4, 1.8, 1.2); s.legs = (3.0, -26.8)
    for x in (.3, 5.7): s.at("leg_foot", "hull", x, -30, .7, .7, .35)
    put(s, "prop_boiler", -2.6, -33.4, 14); put(s, "prop_sinker_c", 3.2, -36.4, 4); put(s, "prop_ship_engine", 21.4, -18.2, -24); put(s, "prop_sinker_a", -1.2, -14.8, 22)
    put(s, "prop_container_open", -25.6, -12.6, 78, 1.0); box(17, -24.4); box(26.5, -13.5, "z"); s.box("chest", "hull", 24.0, 25.2, -15.6, -14.0, 0, 1.2)
    s.at("plate_stack", "hull", -18, -14, 3, 1.6, 1.2); shelter(s, "fallen", 14, -34, 5.4, 6, "z"); s.at("plate_rack", "hull", -18, -33.2, 4, 1.1, 2.5); s.at("plate_rack", "hull", 34, -24, 1.1, 4, 2.5)
    s.box("ship_crate", "hull", 23.0, 25.0, -33.6, -32.3, 0, 1.2); put(s, "prop_barrel_b", 26.2, -32.0, 20); shelter(s, "sheets", 33, -13, 6, 5, "z"); cover(s, "low_torn", -40.6, -26, "z", 3)
    put(s, "trace_workbench", -7.0, -22.2, 90); put(s, "trace_tool_cart", -3.6, -25.2, 118); put(s, "trace_lamp_stand", -5.0, -18.2, 150); put(s, "trace_meal", -11.4, -22.0, 70, solid=False); put(s, "prop_barrel_a", -12.9, -23.9, 40); put(s, "trace_ladder", -13.3, -20.2, 80, solid=False); put(s, "prop_barrel_a", 1.6, -24.4, 0); put(s, "trace_waders", 31.6, -15.0, 60, solid=False); put(s, "trace_meal", 34.4, -11.6, 100, solid=False)
    put(s, "trace_stakes", -25.6, -35.4, 118, solid=False); put(s, "trace_plate_arrow", -24.2, -31.0, 200); put(s, "trace_cairn", -19.4, -37.6, 0)
    # what she was held by: the mushroom anchor and its chain; the lantern of the mast she had before
    put(s, "site_marigold_anchor", -29.4, -25.4, 0); chains(s, -28.6, -24.6, -52, 4); put(s, "site_marigold_lantern", -31.6, -18.4, 148)
    # the bow: her anchor
    s.box("anchor", "hull", -34.0, -33.1, -8.0, -6.0, 0, 1.9); s.box("anchor_shank", "hull", -33.1, -32.0, -7.2, -6.8, 0, .9, draw=False)
    s.at("plate_rack", "hull", -37.4, 0, 1.1, 4, 2.5); put(s, "prop_sinker_b", -30, 3.8, 0); chains(s, -29.4, 3.6, 24, 2); shelter(s, "boat", -33, 12, 6, 5, "z"); put(s, "prop_wreck_keel", -23.4, 17.2, 24); put(s, "prop_net_heap", -27.0, 20.6, 50, solid=False); cover(s, "low_heap", -31.4, 21, "z", 2.6, 1.2); cover(s, "high_torn", -38, 24.4, "x", 4)
    # behind her
    s.box("keel_boat", "hull", -1.2, 5.2, 13, 15.2, 0, 1.2); box(-14, 24); s.at("plate_rack", "hull", 0, 26, 4, 1.1, 2.5); put(s, "prop_sinker_a", -6.2, 19, 80); s.at("plate_stack", "hull", 7, 21, 1.6, 3, 1.2); s.canopy(-24, 32, 6, 5); shelter(s, "culvert", -6, 32.5, 6, 5); cover(s, "low_stack", 6, 33.4, "x", 3, .9)
    put(s, "prop_container_open", 33.2, 6, 84, 1.0); s.at("plate_rack", "hull", 30.4, 1.4, 1.1, 3, 2.5); put(s, "prop_propeller", 25.4, -.4, -48); s.box("ship_crate", "hull", 24.0, 25.6, 9.4, 10.7, 0, 1.2); put(s, "prop_barrel_b", 27.4, 10.8, -30); cover(s, "high_posts", 33, 20, "z", 4, 1.1); cover(s, "low_heap", 36, 29, "x", 2.6, 1.2); cover(s, "high_torn", 20, 34, "x", 4); cover(s, "low_torn", 14.6, 13.6, "z", 2.4, .7); put(s, "prop_pots", 38.2, -3.4, 70); cover(s, "low_sunk", 38.4, -6, "z", 2)
    put(s, "prop_post_b", 10.4, 29.4, 0); put(s, "prop_rudder", -17.6, 34.6, 30); put(s, "trace_plate_tally", 26.2, 27.6, 20); put(s, "prop_chain_pile", 4.4, 23.2, 0, solid=False); put(s, "trace_cairn", 6.6, 37.4, 0)
    # the salvage shed
    s.wall("shed_wall", 13, 25, 17.5, 17.5, 3.2, [(22, 2.0, 2.4)], t=.4); s.wall("shed_wall", 13, 25, 26, 26, 3.2, [(16.5, 1.2, 2.2)], t=.4)
    s.wall("shed_wall", 13, 13, 17.5, 26, 3.2, [(20.5, 2.0, 2.4)], t=.4); s.wall("shed_wall", 25, 25, 17.5, 26, 3.2, [], t=.4); s.box("roof", "roof", 12.6, 25.4, 17.1, 26.4, 3.2, 3.6)
    s.at("hall_pier", "concrete", 19, 21.8, .6, .6, 3.2); s.rack(19, 24.6, "x", 4); s.at("bench", "hull", 24.1, 20.6, 1.2, 3.0, 1.2)

    put(s, "hall_sheave", 14.0, 23.6, 90); put(s, "trace_workbench", 15.6, 18.5, 180); put(s, "prop_net_heap", 21.2, 24.2, 15, solid=False); put(s, "trace_lamp_stand", 20.4, 18.4, 130)
    # aboard: somebody slept in the house and worked in the hold
    put(s, "trace_meal", -3.85, -1.5, 84, DECK + .95, solid=False); put(s, "trace_waders", 4.2, -2.1, 200, DECK, solid=False); put(s, "trace_lamp_stand", -7.6, 3.7, 160, FLOOR); put(s, "trace_ladder", -9.0, .4, 74, FLOOR, solid=False)

    W, E, N, S = 90, -90, 0, 180
    s.loot("safe", 9.9, -3.6, -1.6, yaw=104, tier=3, label="lightship's strongbox", supply=True); s.loot("wood_crate", 3.6, -8, -1.54, yaw=-75, tier=2, label="washed out", supply=True)
    s.loot("stores_box", -18.44, .3, FLOOR, yaw=E, tier=2, label="chain locker", supply=True); s.loot("tool_drawers", 8.5, 4.09, FLOOR, yaw=N, tier=2, label="engine spares")
    s.loot("chart_drawers", 1.7, -2.195, DECK, yaw=S, tier=2, label="instruments"); s.loot("switch_cabinet", 2.8, -2.32, DECK, yaw=S, tier=2, label="instruments")
    s.loot("crew_locker", -4.12, 1.9, DECK, yaw=E, label="crew's things", supply=True); s.loot("cargo_box", -9.9, -3.6, FLOOR, yaw=S, label="stores")
    s.loot("steel_drum", -19.05, -.95, FORE, yaw=-84, label="any", supply=True); s.loot("stores_box", 5.6, -1.5, DECK + 3.3, yaw=S, label="any", supply=True)
    s.loot("tool_drawers", 24.54, 24.7, yaw=W, label="salvage tools", supply=True); s.loot("crew_locker", 15.2, 25.54, yaw=N, label="salvage tools")
    s.loot("wood_crate", -10.4, -23.7, yaw=174, label="salvage", supply=True); s.loot("sealed_case", 18.2, 1.3, yaw=98, label="any", supply=True)
    s.loot("stores_box", -34.5, 12.3, yaw=-86, label="any", supply=True)
    s.thing("bandage", 5.2, -2.2, DECK, 2); s.thing("tinned_food", 4.6, 1.9, DECK, 2); s.thing("books", 0, 2.0, DECK); s.thing("halyard_round", -11.2, -22.4, count=30); s.thing("tools", 24.0, 20.6, 1.2); s.thing("copper_cable", 18, 23.7, count=2)
    s.thing("fog_pot", -15.6, .4, FLOOR); s.thing("scupper_round", 1.6, 1.4, FLOOR, 12); s.thing("ledger_page", -3.6, .6, DECK)
    s.post("marigold picker 1", "Picker", -11.6, -1.2, FLOOR, E, route=[(-6, -1.6), (-3.4, 2.2), (1.4, -1.0)])
    s.post("marigold picker 2", "Picker", -15, -20, yaw=E, route=[(-15, -29), (-3, -29), (-2, -20)])
    s.post("marigold picker 3", "Picker", 10, 25, yaw=N, route=[(10, 15), (20, 14.5), (27, 16), (27, 29)])
    s.post("marigold drover", "Drover", 27.5, -5, yaw=S, route=[(27.5, 5), (18, 11.5), (-3.5, 10.5), (-5.2, 5.6), (-4.4, FLOOR, -2), (-4.5, -9), (-3.5, -21.5), (13, -20.5)])
    s.post("marigold lark", "Lark", 14, 0, 11, yaw=60)

    s.room("Hold", -12.9, 2.5, -4.35, 4.35, FLOOR, 3.6); s.room("Engine room", 2.7, 9, -4.35, 4.35, FLOOR, 3.6); s.room("Chain locker", -18.9, -13.1, -3.6, 3.6, FLOOR, 3.6)
    s.room("Deck house", -4.4, 5.9, -2.6, 2.6, DECK, DECK + 3.1, "dim"); s.room("Under the keel", 2, 9, -4.6, 1.5, -1.7, 0); s.room("Salvage shed", 13.2, 24.8, 17.7, 25.8, 0, 3.2)
    for x, z in ((-10.8, -1), (-4.4, 0), (.6, -1.4), (5.6, 3.3), (-15.8, 0)): s.lamp(x, 3.46, z, 9, 12)
    s.lamp(3.4, 6.85, 0, 8, 10); s.lamp(-3, 6.85, 0, 8, 10); s.lamp(16.4, 2.98, 21.6, 9, 11); s.lamp(22.2, 2.98, 22, 9, 11); s.lamp(20.1, 1.75, 18.9, 3, 6, down=False, mount="none"); s.lamp(-9, 2.9, -22.5, 3, 7, mount="none")
    x, z = mast(17.8); s.lamp(x, 17.8, z, 8, 30, (.94, .97, 1.0), down=False, mount="none")
    s.lamp(20.2, 2.9, 17.27, 3, 8, down=False, mount="wall", yaw=N); s.lamp(12.77, 2.9, 22.2, 3, 8, down=False, mount="wall", yaw=W)

    s.routes = [("open", "Quick and open", [(-22, -39), (-21, -20), (-14.5, -10.5), (-3, -17), (12, -20.5), (23, -6), (23, 12), (28.5, 24), (27, 39)]),
                ("covered", "Covered and slow", [(-22, -39), (-14.5, -28), (-9, -22.5), (-4.5, -12), (-4.5, -4, FLOOR), (-5, 1.4, FLOOR), (-3.8, 3.6, FLOOR), (2, 3.6, DECK), (2.8, 1, DECK), (-2.4, -1.6, DECK), (-2.4, -3.6, DECK), (-7, -2, DECK), (-12, 3, DECK), (-12, 6.5, 2.1), (-14, 20), (-6, 32.5), (-2, 39)]),
                ("low", "Low water only", [(8, -39), (8, -18), (7, -8, -1.6), (7, -4, -1.6), (6, -2.2, -.8), (4, -1, FLOOR), (3.4, 3.3, FLOOR), (1.9, 3.3, FLOOR), (-5, 3, FLOOR), (-5.2, 7), (3, 18), (10, 39)])]
    s.zones = [("Yard, bank side", -30, 32, -34, -6), ("Behind her", -30, 34, 6, 34), ("Hold", -12.8, 8.8, -4.3, 4.3)]; s.upper = [("Deck", -13, 8.8, -4.3, 4.3, 5.5)]
    s.shot("from the bank", (-38, 1.7, -30), (-3, 6.2, 0), 58, 9); s.shot("stern", (31, 1.7, -7.5), (8, 3.4, .5), 62, 9); s.shot("hold", (2.0, 2.0, 1.9), (-12, 1.6, -1.6), 68, 9); s.shot("deck", (-13.6, 6.8, 2.6), (2, 5.8, -.8), 66, 9)
    s.shot("pool", (15, 1.0, -14), (5, .8, -2), 66, 9); s.shot("under", (12.5, -.2, -7), (4.5, -.5, -1.5), 66, 9); s.shot("drift", (-28, 1.7, 24), (-8, 5, 1), 60, 9); s.shot("house", (4.6, 5.6, -1.9), (-4, 4.9, 1.0), 70, 9); s.shot("shed", (23.6, 1.7, 18.4), (14.6, 1.2, 24.4), 68, 9)
    s.shot("engine room", (8.4, 2.0, -1.2), (2.8, 1.5, 1.8), 74, 9); s.shot("deck aft", (7.9, 5.75, 3.3), (-6, 5.6, 2.2), 70, 9); s.shot("side", (7.4, 1.7, 14.6), (11, 2.6, 0), 66, 9)
    s.shot("break", (19.2, 1.7, 1.6), (7, 1.9, -.4), 68, 9); s.shot("way in", (-4.5, 1.7, -10), (-4.4, 1.6, 0), 66, 9); s.shot("well", (1.9, 5.6, 3.7), (-9, 4.6, .2), 70, 9); s.shot("locker", (-13.4, 2.0, .3), (-19, 1.1, -.2), 74, 9)
    s.shot("yard", (12, 1.7, -20.5), (-8, 1.8, -14), 62, 9); s.shot("behind", (24, 1.7, 12), (0, 2.4, 9), 62, 9); s.shot("shed two", (14.0, 1.7, 18.6), (24, 1.3, 24.4), 70, 9); s.shot("roof", (5.6, 8.9, 2.4), (-8, 7.6, -1), 66, 9); s.shot("engine", (3.2, 1.9, -1.0), (7.2, 1.3, 2.0), 66, 9)
    s.shot("over", (-40, 26, -40), (0, 3, 0), 50, 9)
    return s


# --- Looks -------------------------------------------------------------------------------------------------------------
def bar(m, path, w, d, mat="steel", side=(1, 0, 0), near=False):
    """A flat bar along points: `w` wide along `side`, `d` thick across."""
    P = np.asarray(path, float); S = unit(side)
    for a, b in zip(P, P[1:]):
        T = unit(b - a); U = unit(np.cross(T, S)); q = lambda p, i, j: p + S * w / 2 * i + U * d / 2 * j
        for i, j, n in (((1, 1), (1, -1), S), ((-1, 1), (-1, -1), -S), ((1, 1), (-1, 1), U), ((1, -1), (-1, -1), -U)): m.face([q(a, *i), q(b, *i), q(b, *j), q(a, *j)], n, mat, near=near, base=0)
    for p, t in ((P[0], P[0] - P[1]), (P[-1], P[-1] - P[-2])): T = unit(t); U = unit(np.cross(T, S)); m.face([p + S * w / 2 * i + U * d / 2 * j for i, j in ((1, 1), (1, -1), (-1, -1), (-1, 1))], T, mat, near=near)


def rivets(m, pts, n, r=.028):
    """Domed heads, near only: four faces each."""
    n = unit(n); u = unit(np.cross(n, (0, 1, 0) if abs(n[1]) < .9 else (1, 0, 0))); v = np.cross(n, u); pos, nrm, uv, idx = [], [], [], []
    for p in pts:
        p = np.asarray(p, float); o = len(pos); ring = [p + (u * a + v * b) * r for a, b in ((1, 0), (0, 1), (-1, 0), (0, -1))]; pos += [*ring, p + n * r * .7]; nrm += [unit(q - p + n * r * .6) for q in ring] + [n]; uv += [(.3, .7)] * 5
        for i in range(4):
            t = (o + i, o + (i + 1) % 4, o + 4); e = np.cross(pos[t[1]] - pos[t[0]], pos[t[2]] - pos[t[0]]); idx += t if e @ n > 0 else t[::-1]
    if pos: m.raw(pos, nrm, uv, idx, "steel", True)


@D.look("sealed_box")
def sealed_box(m, lo, hi, q):
    """A sealed salvage box: cut-cornered posts, thick panels sunk between, a seam under the lid."""
    ax = 0 if q["along"] == "x" else 2; cr = 2 - ax; L, W = hi[ax] - lo[ax], hi[cr] - lo[cr]; base = lo[1]
    m.push((lo[0] + hi[0]) / 2, lo[1], (lo[2] + hi[2]) / 2, 0 if ax == 0 else 90); H = hi[1] - lo[1]; a, b = L / 2, W / 2
    m.box((-a + .07, .1, -b + .07), (a - .07, H - .05, b - .07), .1, "steel", base=0); k = .16
    for x in (-1, 1):
        for z in (-1, 1): m.box((min(x * a, x * (a - .34)), 0, min(z * b, z * (b - .3))), (max(x * a, x * (a - .34)), H, max(z * b, z * (b - .3))), .08, "steel", base=0, skip="b")
    for z in (-1, 1):
        for y0, y1 in ((.02, .26), (H - .24, H)): m.box((-a + .3, y0, min(z * b, z * (b - .2))), (a - .3, y1, max(z * b, z * (b - .2))), .05, "steel", skip="we")
        n = 4; w = (L - .68) / n
        for i in range(n): u = -a + .34 + i * w; m.box((u + .05, .34, z * (b - .06) - .03), (u + w - .05, H - .32, z * (b - .06) + .03), .04, "steel", skip="")
        m.box((-a + .3, H - .32, z * (b - .06) - .015), (a - .3, H - .27, z * (b - .06) + .015), .005, "seal", skip="", near=True)
    for x in (-1, 1):
        for y0, y1 in ((.02, .26), (H - .24, H)): m.box((min(x * a, x * (a - .2)), y0, -b + .28), (max(x * a, x * (a - .2)), y1, b - .28), .05, "steel", skip="ns")
        for z in (-1, 1): m.box((x * (a - .06) - .03, .34, min(z * .03, z * (b - .34))), (x * (a - .06) + .03, H - .32, max(z * .03, z * (b - .34))), .04, "steel", skip="")
        for z in (-.35, .35): m.tube([(x * (a - .01), .3, z), (x * (a - .01), H - .3, z)], .022, 5, "steel", True)
    m.pop(); foot(m, lo, hi, .3)


@D.look("chest", "deck_locker", "ship_crate", "bench")
def chest(m, lo, hi, q):
    """A riveted chest with a lid."""
    c = [(a + b) / 2 for a, b in zip(lo, hi)]; H = hi[1] - lo[1]
    m.box((lo[0] + .05, lo[1], lo[2] + .05), (hi[0] - .05, hi[1] - .14, hi[2] - .05), .03, "steel"); m.box((lo[0], hi[1] - .18, lo[2]), hi, .05, "steel", skip=""); m.box(lo, (hi[0], lo[1] + .14, hi[2]), .04, "steel")
    for x in (lo[0] + .02, hi[0] - .12):
        for z in (lo[2] + .02, hi[2] - .12): m.box((x, lo[1] + .1, z), (x + .1, hi[1] - .1, z + .1), .02, "steel", skip="bt")
    for x0, x1, z, sg in ((lo[0], hi[0], lo[2] + .05, -1), (lo[0], hi[0], hi[2] - .05, 1)): rivets(m, [(x, y, z) for y in (lo[1] + .22, hi[1] - .26) for x in np.arange(x0 + .2, x1 - .15, .22)], (0, 0, sg), .02)
    for sg in (-1, 1): m.tube([(c[0] + sg * (hi[0] - lo[0]) / 2 - sg * .02, lo[1] + H * .6, c[2] + d) for d in (-.18, .18)], .02, 5, "steel", True)
    if lo[1] < .1: foot(m, lo, hi)


@D.look("locker_row")
def locker_row(m, lo, hi, q):
    """Narrow steel lockers, one door gone."""
    fx, fz = q["face"]; m.box(lo, hi, .02, "steel"); ax = 2 if fx else 0; n = max(2, round((hi[ax] - lo[ax]) / .42)); w = (hi[ax] - lo[ax]) / n
    for i in range(n):
        a = lo[ax] + i * w; f = (hi[0] if fx > 0 else lo[0]) if fx else (hi[2] if fz > 0 else lo[2]); P = (lambda u, y, d: (f + fx * d, y, u)) if fx else (lambda u, y, d: (u, y, f + fz * d)); gone = i == n - 1
        m.box(np.minimum(P(a + .03, lo[1] + .1, -.01), P(a + w - .03, hi[1] - .06, .02)), np.maximum(P(a + .03, lo[1] + .1, -.01), P(a + w - .03, hi[1] - .06, .02)), .01, "seal" if gone else "steel", skip="")
        for k in range(3): gone or m.box(np.minimum(P(a + .1, hi[1] - .35 + k * .06, .0), P(a + w - .1, hi[1] - .33 + k * .06, .026)), np.maximum(P(a + .1, hi[1] - .35 + k * .06, .0), P(a + w - .1, hi[1] - .33 + k * .06, .026)), .002, "seal", near=True)


@D.look("hold_shelf")
def hold_shelf(m, lo, hi, q):
    """Open shelves with drums and coils on them."""
    for x in (lo[0] + .04, (lo[0] + hi[0]) / 2, hi[0] - .04):
        for z in (lo[2] + .04, hi[2] - .04): m.box((x - .035, lo[1], z - .035), (x + .035, hi[1], z + .035), .01, "steel")
    for y in (.15, .85, 1.55): m.box((lo[0], lo[1] + y - .03, lo[2]), (hi[0], lo[1] + y, hi[2]), .008, "steel", skip="")
    c = (lo[2] + hi[2]) / 2
    for y in (.15, .85, 1.55):
        x = lo[0] + .3
        while x < hi[0] - .3:
            k = m.rng.uniform(); g = .2
            if k < .35: m.lathe((x, lo[1] + y, c), "y", [(0, .17), (.02, .19), (.2, .19), (.22, .17), (.38, .17), (.4, .19), (.44, .19), (.45, .0)], 12, "steel")
            elif k < .65: [m.tube([(x + math.cos(a) * (.2 - .02 * i), lo[1] + y + .05 + .07 * i, c + math.sin(a) * (.2 - .02 * i)) for a in np.arange(0, math.tau - .01, math.tau / 12)], .04, 5, "cable", closed=True) for i in range(3)]
            elif k < .85: g = .28; m.box((x - .2, lo[1] + y, c - .2), (x + .24, lo[1] + y + .32, c + .2), .02, "steel")
            x += 2 * g + m.rng.uniform(.02, .2)


@D.look("chart_table", "bunk", "stove")
def furniture(m, lo, hi, q):
    n = q["name"]; c = [(a + b) / 2 for a, b in zip(lo, hi)]
    if n == "chart_table":
        m.box((lo[0], hi[1] - .07, lo[2]), hi, .02, "steel", skip=""); m.box((lo[0] + .06, lo[1], lo[2] + .06), (hi[0] - .08, hi[1] - .06, hi[2] - .06), .02, "steel")
        for i in range(4): y = hi[1] - .24 - i * .19; m.box((hi[0] - .09, y, lo[2] + .12), (hi[0] - .06, y + .16, hi[2] - .12), .01, "steel", skip="w"); m.box((hi[0] - .07, y + .07, c[2] - .1), (hi[0] - .035, y + .09, c[2] + .1), .005, "seal", near=True)
    elif n == "bunk":
        for x in (lo[0] + .04, hi[0] - .04):
            for z in (lo[2] + .04, hi[2] - .04): m.tube([(x, lo[1], z), (x, hi[1], z)], .03, 6, "steel")
        for y in (.45, 1.35): m.box((lo[0], lo[1] + y - .05, lo[2]), (hi[0], lo[1] + y, hi[2]), .015, "steel", skip=""); m.box((lo[0] + .1, lo[1] + y, lo[2] + .08), (hi[0] - .1, lo[1] + y + .11, hi[2] - .06), .05, "rubber")
    else:
        m.lathe((c[0], lo[1], c[2]), "y", [(0, .3), (.08, .3), (.1, .26), (.7, .28), (.72, .33), (.8, .33), (.82, 0)], 14, "steel"); m.tube([(c[0], lo[1] + .8, c[2]), (c[0], DECK + 3.1, c[2])], .07, 8, "steel"); m.box((c[0] - .11, lo[1] + .25, c[2] - .33), (c[0] + .11, lo[1] + .5, c[2] - .2), .02, "steel")


@D.look("plate_stack")
def plate_stack(m, lo, hi, q):
    """Plates cut out of her side, stacked on bearers."""
    ax = 0 if hi[0] - lo[0] > hi[2] - lo[2] else 2; y = lo[1]
    for f in (.12, .5, .88):
        a, b = np.array(lo), np.array(hi); c = lo[ax] + (hi[ax] - lo[ax]) * f; a[ax], b[ax] = c - .14, c + .14; b[1] = y + .3; m.box(a, b, .04, "steel")
    y += .3
    while y < hi[1] - .02:
        t = min(m.rng.uniform(.07, .13), hi[1] - y); j = m.rng.uniform(0, .13, 4); last = y + t > hi[1] - .02; j = j * 0 if last else j
        m.box((lo[0] + j[0], y, lo[2] + j[1]), (hi[0] - j[2], y + t - .012, hi[2] - j[3]), .012, "steel", skip=""); y += t
    m.box((lo[0] + .2, lo[1], lo[2] + .2), (hi[0] - .2, hi[1] - .1, hi[2] - .2), .0, "seal"); foot(m, lo, hi, .2)


@D.look("plate_rack")
def plate_rack(m, lo, hi, q):
    """Pieces of her side stood on edge against a frame, thick enough to stop anything: each one cut to its own shape."""
    L, H, W = lengthwise(m, lo, hi); z = -W / 2
    for i, u in enumerate((-L * .38, 0, L * .38)): bar(m, [(u, 0, W / 2 - .06), (u, H + .1, .0)], .12, .1); bar(m, [(u, 0, -W / 2 + .1), (u, H * .9, .02)], .12, .1); bar(m, [(u, .1, W / 2 - .05), (u, .1, -W / 2)], .1, .1)
    for i in range(4):
        a, b = -L / 2 + m.rng.uniform(0, .5) * (i % 2), L / 2 - m.rng.uniform(0, .6) * (1 - i % 2); h = H + (.05 if i < 1 else m.rng.uniform(-.5, .12)); f = z + .07 + i * .1; n = 7; us = np.linspace(a, b, n); t = h - np.abs(m.rng.uniform(-.0, .22, n)); lean(m, 0, -.05, f, m.rng.uniform(-1, 1), 9 + i * .7, m.rng.uniform(-1, 1))
        for j in range(n - 1):
            for d, k in ((-1, 0), (1, .05)): m.face([(us[j], 0, k), (us[j + 1], 0, k), (us[j + 1], t[j + 1], k), (us[j], t[j], k)], (0, 0, d), "lightship", -.5)
            m.face([(us[j], t[j], 0), (us[j + 1], t[j + 1], 0), (us[j + 1], t[j + 1], .05), (us[j], t[j], .05)], (0, 1, 0), "steel")
        if i == 0:
            for y in (.7, 1.5): m.box((a + .1, y, -.05), (b - .1, y + .1, .01), .01, "steel", skip="")
            rivets(m, [(u, y, -.05) for y in (.75, 1.55) for u in np.arange(a + .2, b - .2, .24)], (0, 0, -1), .02)
        m.pop()
    m.box((-L / 2 + .2, 0, -W / 2 + .35), (L / 2 - .2, H * .8, .1), 0, "seal"); m.pop(); foot(m, lo, hi, .2)


@D.look("leg_foot")
def leg_foot(m, lo, hi, q): m.box(lo - (0, .1, 0), hi, .06, "steel", base=0)


def sheerlegs(m, x, z):
    """Two poles, a stay and a chain hoist, with a plate of her side hanging in it."""
    top = np.array([x, 7.6, z + .4])
    for sg in (-1, 1):
        a = np.array([x + sg * 2.7, .3, z - 3.2]); m.tube([a, a + (top - a) * .5, top + (sg * -.12, .5, .1)], .13, 10, "steel")
        for f in (.25, .5, .75): p = a + (top - a) * f; m.lathe(p, "y", [(-.09, .13), (-.09, .165), (.09, .165), (.09, .13)], 10, "steel")
    for f in (.3, .62): a, b = [np.array([x + sg * 2.7, .3, z - 3.2]) * (1 - f) + top * f for sg in (-1, 1)]; m.tube([a, b], .06, 7, "steel")
    m.tube([top, (x + .1, 3.4, z - 6), (x + .2, 1.25, z - 9.6)], .025, 5, "steel"); m.box(top - (.22, .55, .2), top + (.22, .05, .2), .07, "steel", skip="")
    for e in (-.09, .09): m.tube([top + (e, -.4, 0), (x + e, 5.0, z + .4)], .02, 4, "steel")
    m.box((x - .16, 4.6, z + .27), (x + .16, 5.05, z + .53), .06, "steel", skip=""); m.tube([(x, 4.6, z + .4), (x, 4.42, z + .4), (x + .1, 4.3, z + .4), (x, 4.2, z + .4), (x - .1, 4.28, z + .4)], .03, 6, "steel"); m.tube([top + (.2, -.4, .1), (x + .7, 4, z + .8), (x + .8, 1.4, z + 1.0)], .012, 4, "steel", True)
    for sg in (-1, 1): m.tube([(x, 4.25, z + .4), (x + sg * 1.2, 3.72, z + .4)], .02, 4, "steel")
    lean(m, x, 2.6, z + .4, 14, 3, 5); n = 8; us = np.linspace(-1.6, 1.6, n); lo_, hi_ = m.rng.uniform(0, .35, n), 1.1 + m.rng.uniform(-.12, .1, n)
    for j in range(n - 1):
        for d, k in ((-1, 0), (1, .04)): m.face([(us[j], lo_[j], k), (us[j + 1], lo_[j + 1], k), (us[j + 1], hi_[j + 1], k), (us[j], hi_[j], k)], (0, 0, d), "lightship", -1.5)
    for u in (-1.0, .1, 1.1): m.box((u - .05, .3, .04), (u + .05, 1.05, .13), .01, "steel", skip="")
    m.pop()


@D.look("shelter_roof")
def shelter_roof(m, lo, hi, q):
    """A plate of her deck, laid over two boxes."""
    n = 4; w = (hi[0] - lo[0]) / n
    for i in range(n): d = .05 * (i % 2); m.box((lo[0] + i * w + .006, lo[1] + .1, lo[2] + d), (lo[0] + (i + 1) * w - .006, hi[1] - .02 * (i % 2), hi[2] - d), .02, "steel", skip="")
    for z in (lo[2] + .8, (lo[2] + hi[2]) / 2 - 1.2, (lo[2] + hi[2]) / 2 + 1.2, hi[2] - .8): m.box((lo[0], lo[1], z - .08), (hi[0], lo[1] + .11, z + .08), .02, "steel", skip="t")
    m.box(((lo[0] + hi[0]) / 2 - .5, lo[1] - .1, (lo[2] + hi[2]) / 2 - .06), ((lo[0] + hi[0]) / 2 + .5, lo[1], (lo[2] + hi[2]) / 2 + .06), .02, "lamp", skip="t")
@D.look("shelter_post")
def shelter_post(m, lo, hi, q): m.box(lo, hi, .04, "steel")


@D.look("sill")
def sill(m, lo, hi, q):
    """Sand washed into an opening."""
    a, b = q["ramp"][1:]; patch(m, [[(x, a + (b - a) * f + .02 * math.sin(x * 3 + f * 4) * f * (1 - f) - (.03 if e in (0, 8) or (a < b and f == 0) or (a > b and f == 1) else 0) , lo[2] + (hi[2] - lo[2]) * f) for f in np.linspace(0, 1, 6)] for e, x in enumerate(np.linspace(lo[0] - .5, hi[0] + .5, 9))], "sand")
    for x, d in ((lo[0] - .5, -1), (hi[0] + .5, 1)): m.face([(x, -.1, lo[2]), (x, -.1, hi[2]), (x, b - .03, hi[2]), (x, a - .03, lo[2])], (d, 0, 0), "sand")


def overhead(m, x0, x1, z0, z1, y):
    """Painted plates over your head, 1.5 m wide each: the pale part of the picture, with its seam and the rust at it."""
    zs = sorted({z0, z1, *[z for z in np.arange(-6, 6.1, 1.5) if z0 < z < z1]}); xs = sorted({x0, x1, *[x for x in np.arange(-24, 24, 4) if x0 < x < x1]})
    for a, b in zip(zs, zs[1:]):
        k = math.floor((a + .01) / 1.5); w = 1.55 + (.9 if k % 2 else 0)
        for c, d in zip(xs, xs[1:]): m.raw([(c, y, a), (d, y, a), (d, y, b), (c, y, b)], [(0, -1, 0)] * 4, [(x / 4 + .37 * k, (w + z - 1.5 * k) / 4) for x, z in ((c, a), (d, a), (d, b), (c, b))], [0, 1, 2, 0, 2, 3], "cabin")


@D.look("ship_deck")
def ship_deck(m, lo, hi, q): plating(m, lo[0], hi[0], lo[2], hi[2], hi[1]); overhead(m, lo[0], hi[0], lo[2], hi[2], lo[1])
@D.look("hold_floor")
def hold_floor(m, lo, hi, q): plating(m, lo[0], hi[0], lo[2], hi[2], hi[1]); m.face([(x, lo[1], z) for x, z in ((lo[0], lo[2]), (hi[0], lo[2]), (hi[0], hi[2]), (lo[0], hi[2]))], (0, -1, 0), "steel")


def plating(m, x0, x1, z0, z1, y, mat="steel"):
    """Steel plates of 4 by 1.5 m, every second row lying a little higher."""
    rows = np.arange(-4.5, 4.51, 1.5)
    for k, (a, b) in enumerate(zip(rows, rows[1:])):
        a, b = max(a if k else -99, z0), min(b if k < len(rows) - 2 else 99, z1)
        if b - a < .02: continue
        h = y + (.012 if k % 2 else 0); xs = sorted({x0, x1, *[x for x in np.arange(-40 + 2 * (k % 2), 40, 4) if x0 + .1 < x < x1 - .1]})
        for p, q in zip(xs, xs[1:]):
            g = .012; m.face([(p + g, h, a), (q - g, h, a), (q - g, h, b), (p + g, h, b)], (0, 1, 0), mat)
        m.face([(x0, y - .02, a), (x1, y - .02, a), (x1, y - .02, b), (x0, y - .02, b)], (0, 1, 0), "seal")
        if k % 2: [m.face([(x0, y - .01, z), (x1, y - .01, z), (x1, h, z), (x0, h, z)], (0, 0, d), mat) for z, d in ((a, -1), (b, 1))]


@D.look("ship_step")
def ship_step(m, lo, hi, q):
    m.box((lo[0] - .03, hi[1] - .05, lo[2] + .05), (hi[0], hi[1], hi[2]), .012, "steel", skip=""); m.box((hi[0] - .02, hi[1] - .3, lo[2] + .05), (hi[0], hi[1] - .04, hi[2]), .0, "seal", skip="")
    if q["n"] == 0:                                          # the string at its open side, and what is under it
        a, z = lo[0], lo[2]; e = a + 12 * .385; m.face([(a, FLOOR, z + .07), (e, FLOOR, z + .07), (e, DECK - .3, z + .07), (a, FLOOR + .05, z + .07)], (0, 0, -1), "cabin", base=FLOOR); [m.box((a + d, FLOOR, z + .02), (a + d + .06, FLOOR + .1 + d * .74, z + .08), .01, "steel", skip="s") for d in (1.1, 2.1, 3.1, 4.1)]; m.box((a + .2, FLOOR, z + .02), (e, FLOOR + .09, z + .08), .01, "steel", skip="s")
        m.prism([(a - .05, FLOOR), (a + .3, FLOOR), (e, DECK - .1), (e, DECK + .02), (a - .05, FLOOR + .34)], "z", z, z + .06, mat="steel"); m.face([(e, FLOOR, z + .07), (e, FLOOR, hi[2]), (e, DECK, hi[2]), (e, DECK, z + .07)], (1, 0, 0), "steel")
        for d in (0.05, 1.5, 3.0): m.tube([(a + d, FLOOR + .3 + d * .78, z + .03), (a + d, FLOOR + 1.25 + d * .78, z + .03)], .025, 6, "steel")
        m.tube([(a, FLOOR + 1.2, z + .03), (a + 3.4, FLOOR + 1.2 + 3.4 * .78, z + .03)], .03, 6, "steel")
@D.look("ship_rail")
def ship_rail(m, lo, hi, q): D.walk_rail(m, lo, hi, q)


@D.look("house_roof")
def house_roof(m, lo, hi, q):
    m.box(lo, hi, .06, "steel", skip="b"); m.face([(x, lo[1], z) for x, z in ((lo[0], lo[2]), (hi[0], lo[2]), (hi[0], hi[2]), (lo[0], hi[2]))], (0, -1, 0), "steel")
    for x in np.arange(lo[0] + 1.0, hi[0], 1.75): m.box((x - .05, lo[1] - .14, lo[2] + .5), (x + .05, lo[1], hi[2] - .5), .015, "steel", skip="t")
    m.heap(-3.8, 1.6, .9, 1.4, .07, hi[1], "silt"); m.heap(2.2, -2.2, 1.6, .7, .06, hi[1], "silt")


@D.look("wheelhouse")
def wheelhouse(m, lo, hi, q):
    """Closed for good: thick plates over every window, bolted on."""
    m.box(lo, (hi[0], hi[1] - .12, hi[2]), .25, "cabin", base=lo[1] - 1.25); m.box((lo[0] - .25, hi[1] - .14, lo[2] - .25), (hi[0] + .25, hi[1], hi[2] + .25), .05, "steel", skip="")
    y0, y1 = lo[1] + 1.15, lo[1] + 1.95
    for z, sg in ((lo[2], -1), (hi[2], 1)):
        for x in (lo[0] + .75, (lo[0] + hi[0]) / 2, hi[0] - .75): m.box((x - .42, y0, z - .05), (x + .42, y1, z + .05), .03, "steel", skip=""); rivets(m, [(x + a, y, z + sg * .05) for a in (-.35, -.12, .12, .35) for y in (y0 + .07, y1 - .07)], (0, 0, sg), .025)
    for x, sg in ((lo[0], -1), (hi[0], 1)):
        for z in (-1.15, 0, 1.15): m.box((x - .05, y0, z - .42), (x + .05, y1, z + .42), .03, "steel", skip=""); rivets(m, [(x + sg * .05, y, z + a) for a in (-.35, -.12, .12, .35) for y in (y0 + .07, y1 - .07)], (sg, 0, 0), .025)
    m.tube([(lo[0] + .6, hi[1], -1.2), (lo[0] + .6, hi[1] + 2.2, -1.2)], .03, 6, "steel"); m.lathe((hi[0] - .8, hi[1], .7), "y", [(0, .22), (.5, .22), (.6, .3), (.62, 0)], 12, "steel")


@D.look("funnel")
def funnel(m, lo, hi, q):
    c = ((lo[0] + hi[0]) / 2, (lo[2] + hi[2]) / 2); H = hi[1] - lo[1]
    m.stack.append((np.array([[1, .07, 0], [-.07, 1, 0], [0, 0, .85]]), np.array([c[0], lo[1], c[1]])))
    m.lathe((0, 0, 0), "y", [(0, .95), (.1, .95), (.18, .78), (H * .72, .74), (H * .72, .79), (H * .78, .79), (H * .78, .74), (H, .72), (H, .60), (H * .6, .58)], 20, "steel"); m.lathe((0, H * .7, 0), "y", [(0, .58), (.01, 0)], 12, "seal")
    m.tube([(.86, .2, 0), (.84, H * .98, 0)], .06, 8, "steel"); m.stack.pop()


@D.look("windlass")
def windlass(m, lo, hi, q):
    c = [(a + b) / 2 for a, b in zip(lo, hi)]; y = lo[1] + .68
    m.box((lo[0], lo[1], lo[2] + .1), (hi[0], lo[1] + .16, hi[2] - .1), .04, "steel")
    for z in (-.62, .62): m.prism([(c[0] - .5, lo[1] + .1), (c[0] + .5, lo[1] + .1), (c[0] + .28, hi[1]), (c[0] - .28, hi[1])], "z", c[2] + z - .08, c[2] + z + .08, mat="steel")
    m.lathe((c[0], y, c[2]), "z", [(-1.25, .0), (-1.25, .34), (-1.12, .34), (-1.0, .22), (-.76, .22), (-.68, .32), (-.5, .32), (-.5, .42), (-.42, .42), (-.36, .28), (.36, .28), (.42, .42), (.5, .42), (.5, .32), (.68, .32), (.76, .22), (1.0, .22), (1.12, .34), (1.25, .34), (1.25, 0)], 16, "steel")


def boat(m, x, y, z, L=6.4, W=2.0, H=.95, up=True, yaw=0, tilt=0.0):
    """A ship's boat, right way up or keel up."""
    a = math.radians(yaw); t = math.radians(tilt); R = np.array([[math.cos(a), 0, math.sin(a)], [0, 1, 0], [-math.sin(a), 0, math.cos(a)]]) @ np.array([[1, 0, 0], [0, math.cos(t), -math.sin(t)], [0, math.sin(t), math.cos(t)]])
    m.stack.append((R, np.array([x, y, z], float))); us, vs = np.linspace(-1, 1, 17), np.linspace(-1, 1, 11); f = 1 if up else -1
    def skin(k):
        P = []
        for u in us:
            b = W / 2 * (1 - abs(u) ** 2.6) ** .8 * k + .01; d = H * (1 - .35 * abs(u) ** 3) * k; sheer = .22 * u * u
            P.append([(u * L / 2 * k, f * (H + sheer - d * (1 - abs(v) ** 2.4)), v * b) for v in vs])
        return np.array(P) + (0, 0 if up else H, 0)
    A = skin(1.0); uv = lambda P: np.stack([P[..., 0] / 4, P[..., 1] / 4 + P[..., 2] / 6], -1); patch(m, A, "cast", uv(A), np.array(A) - A.mean((0, 1)) + (0, -f * 1.0, 0))
    if up:
        B = skin(.95); patch(m, B, "cast", uv(B), (0, 1, 0))
        for u in (-.5, 0, .5): b = W / 2 * (1 - abs(u) ** 2.6) ** .8; m.box((u * L / 2 - .13, H * .68, -b * .93), (u * L / 2 + .13, H * .68 + .05, b * .93), .01, "steel", skip="", near=True)
    for v in (0, -1): m.tube(A[:, v], .045, 6, "steel")
    keel = A[:, 5].copy(); keel[:, 1] -= f * .03; m.tube(keel, .05, 5, "steel")
    for v in (2, 3, 7, 8): q = A[:, v].copy(); m.tube(q, .018, 4, "steel", True)      # the lands of her planks
    m.pop()


@D.look("davit_boat")
def davit_boat(m, lo, hi, q):
    c = [(a + b) / 2 for a, b in zip(lo, hi)]; boat(m, c[0], lo[1] - .05, c[2], tilt=7)
    for x in (c[0] - 2.3, c[0] + 2.3):
        m.tube([(x, DECK, -4.15), (x, 6.6, -4.15), (x, 7.5, -4.35), (x, 8.0, -4.9), (x, 8.05, -5.5), (x, 7.85, -5.8)], .09, 8, "steel"); m.tube([(x, 7.85, -5.75), (x, 6.2, c[2])], .018, 5, "cable"); m.box((x - .07, 6.85, -5.78), (x + .07, 7.15, -5.62), .03, "steel", skip="", near=True); m.lathe((x, DECK, -4.15), "y", [(0, .2), (.12, .2), (.2, .12)], 10, "steel")


@D.look("keel_boat")
def keel_boat(m, lo, hi, q):
    c = [(a + b) / 2 for a, b in zip(lo, hi)]; boat(m, c[0], -.02, c[2], W=2.2, H=1.2, up=False, yaw=0); D.fringe(m, (lo[0] + .7, 0, lo[2] + .2), (hi[0] - .7, 0, hi[2] - .2), .35, 2.5); m.heap(c[0] + 1.5, hi[2] - .1, 2.6, .9, .25, 0, "sand")


@D.look("engine", "engine_foot")
def engine(m, lo, hi, q):
    c = [(a + b) / 2 for a, b in zip(lo, hi)]; L = hi[0] - lo[0]
    if q["name"] == "engine_foot":                               # a pump that fell through the floor: its bed, the casing on its side, two flanges
        m.box((lo[0], lo[1], lo[2]), (hi[0], lo[1] + .22, hi[2]), .05, "steel"); m.lathe((lo[0], lo[1] + .52, c[2] + .05), "x", [(.02, 0), (.02, .30), (.08, .36), (.12, .36), (.14, .27), (.42, .30), (.46, .37), (.94, .37), (.98, .30), (1.2, .26), (1.22, .33), (1.30, .33), (1.32, .16), (1.40, .14), (1.40, 0)], 18, "steel")
        m.lathe((lo[0] + .7, lo[1] + .8, c[2] + .05), "y", [(0, .15), (.08, .15), (.09, .24), (.14, .24), (.14, .13), (.02, .12)], 14, "steel"); [m.prism([(lo[2] + .1, lo[1] + .2), (hi[2] - .1, lo[1] + .2), (c[2] + .3, lo[1] + .5), (c[2] - .2, lo[1] + .5)], "x", lo[0] + x, lo[0] + x + .06, "steel") for x in (.3, 1.05)]; return
    # five cylinders on a painted crankcase: doors with dogs, heads with their rockers and studs, a lagged exhaust, pumps and pipes on the near side, the flywheel in its pit
    y, z = lo[1], c[2]; x0, x1 = lo[0] + .12, hi[0] - .72; G = dict(base=y - .02)      # the dark green of the rooms' dado goes up to 1.2 m of the picture
    m.box((lo[0], y, lo[2] + .1), (hi[0], y + .16, hi[2] - .1), .03, "steel"); m.box((lo[0] + .05, y + .14, z - .52), (x1 + .06, y + .30, z + .52), .04, "cabin", **G)
    m.prism([(z - .46, y + .28), (z + .46, y + .28), (z + .46, y + .78), (z + .34, y + 1.02), (z - .34, y + 1.02), (z - .46, y + .78)], "x", x0, x1, "cabin", y - .02); m.box((x0 - .03, y + 1.0, z - .38), (x1 + .03, y + 1.06, z + .38), .012, "steel", skip="")
    n = 5; w = (x1 - x0) / n
    for i in range(n):
        x = x0 + w * (i + .5)
        for sg in (-1, 1):                                      # crankcase doors, each with a wheel nut
            m.box((x - .21, y + .36, z + sg * .475 - .025), (x + .21, y + .74, z + sg * .475 + .025), .02, "steel", skip="", near=True); m.lathe((x, y + .55, z + sg * .50), "z", [(-.03, 0), (-.03, .05), (.03, .05), (.03, 0)], 8, "steel", True); rivets(m, [(x + a, y + b, z + sg * .50) for a in (-.17, .17) for b in (.40, .70)], (0, 0, sg), .018)
            rivets(m, [(x + a, y + .32, z + sg * .52) for a in (-w * .5, 0)], (0, 0, sg), .03)
        m.lathe((x, y + 1.05, z), "y", [(0, .30), (.05, .30), (.06, .255), *[(.10 + .055 * k + d, .27 if d else .25) for k in range(5) for d in (0, .02)], (.40, .255), (.41, .29), (.50, .29), (.52, .27), (.52, 0)], 18, "steel")
        m.box((x - .17, y + 1.56, z - .13), (x + .17, y + 1.64, z + .13), .02, "cabin", base=y + 1.0, skip=""); m.tube([(x - .12, y + 1.70, z), (x + .12, y + 1.70, z)], .022, 7, "steel", True)
        for a in (-.09, .09): m.tube([(x + a, y + 1.60, z - .02), (x + a, y + 1.74, z - .02)], .018, 6, "steel", True); m.tube([(x + a, y + 1.0, z - .335), (x + a, y + 1.69, z - .325), (x + a, y + 1.72, z - .06)], .012, 5, "steel", True)      # push rods up to the rockers
        rivets(m, [(x + .235 * math.cos(t), y + 1.57, z + .235 * math.sin(t)) for t in np.arange(.4, 6.6, math.tau / 6)], (0, 1, 0), .022)
        m.tube([(x, y + 1.42, z + .24), (x, y + 1.42, z + .42), (x, y + 1.50, z + .52), (x, y + 1.60, z + .56)], .055, 8, "steel"); m.tube([(x + .05, y + 1.46, z - .25), (x + .05, y + 1.50, z - .40), (x + .05, y + 1.0, z - .43), (x + .05, y + .92, z - .40)], .010, 5, "cable", True)      # fuel, one pipe for each
        m.box((x - .01, y + .86, z - .50), (x + .11, y + 1.0, z - .36), .015, "steel", near=True)
    m.box((x0 + .05, y + .80, z - .49), (x1 - .05, y + .86, z - .37), .015, "steel", skip="")
    ex = [(x0 + .1, y + 1.62, z + .58), (x1 + .10, y + 1.62, z + .58), (x1 + .28, y + 1.72, z + .58), (x1 + .32, y + 1.95, z + .58), (x1 + .32, DECK - .3, z + .58)]; m.tube(ex, .11, 12, "steel"); m.lathe((x0 + .1, y + 1.62, z + .58), "x", [(-.05, 0), (-.05, .15), (0, .15), (0, .11)], 12, "steel")
    for x in (x0 + w * k for k in range(1, n)): m.lathe((x, y + 1.62, z + .58), "x", [(-.045, .11), (-.045, .15), (.045, .15), (.045, .11)], 12, "steel")
    m.lathe((x1 + .32, DECK - .42, z + .58), "y", [(0, .11), (0, .2), (.05, .2), (.12, .13)], 12, "steel")
    f = x1 + .30; m.lathe((f, y + .86, z), "x", [(-.11, .56), (-.13, .60), (-.13, .73), (-.11, .75), (.11, .75), (.13, .73), (.13, .60), (.11, .56), (-.11, .56)], 40, "steel"); m.lathe((f, y + .86, z), "x", [(-.24, .0), (-.24, .10), (-.12, .10), (-.12, .19), (.12, .19), (.12, .13), (.30, .13), (.30, .20), (.36, .20), (.36, 0)], 18, "steel")
    for k in range(6): t = k * math.tau / 6 + .3; u, v = math.cos(t), math.sin(t); m.tube([(f, y + .86 + u * .16, z + v * .16), (f, y + .86 + u * .60, z + v * .60)], .052, 8, "steel", squash=1.0)
    m.lathe((f, y + .86, z), "x", [(-.02, .755), (-.02, .775), (.03, .775), (.03, .755)], 40, "steel", True)
    # a rail before it, the lever it was started with, an oil can on the bed
    m.tube([(lo[0] + .1, y, lo[2] + .03), (lo[0] + .1, y + .78, lo[2] + .03), (hi[0] - .1, y + .78, lo[2] + .03), (hi[0] - .1, y, lo[2] + .03)], .018, 7, "steel"); m.tube([(5.5, y, lo[2] + .03), (5.5, y + .78, lo[2] + .03)], .016, 6, "steel")
    m.box((x1 - .10, y + .3, z - .72), (x1 + .04, y + .42, z - .5), .02, "steel"); m.tube([(x1 - .03, y + .4, z - .62), (x1 - .10, y + 1.25, z - .60)], .018, 7, "steel"); m.lathe((x1 - .10, y + 1.25, z - .60), "y", [(0, .02), (.02, .032), (.12, .032), (.14, 0)], 8, "rubber", True)
    m.lathe((x0 + .3, y + .16, z - .60), "y", [(0, .07), (.12, .07), (.17, .02), (.24, .008)], 10, "steel", True); m.lathe((x0 - .02, y + .62, z - .1), "x", [(-.10, 0), (-.10, .12), (-.04, .15), (0, .15)], 14, "steel"); F.pipe(m, [(x0 - .06, y + .62, z + .12), (x0 - .06, y + .62, z + .52), (x0 - .06, y + 1.35, z + .60), (x0 + .2, DECK - .55, z + .62), (x0 + .2, DECK - .3, z + .62)], .04, 1.2)


@D.look("anchor")
def anchor(m, lo, hi, q):
    """A mushroom anchor, lying on its side as she left it. The chain is drawn with the ship."""
    r = 1.0; m.push(hi[0] - .1, .9, (lo[2] + hi[2]) / 2, 0); m.stack.append((np.array([[.94, .34, 0], [-.34, .94, 0], [0, 0, 1]]), m.stack[-1][1]))
    m.lathe((0, 0, 0), "x", [(-.85, 0), (-.83, .3), (-.72, .58), (-.5, .82), (-.2, .96), (0, r), (.05, r), (.05, .94), (-.15, .88), (-.42, .72), (-.6, .45), (-.62, .16), (.3, .15), (2.55, .12), (2.55, .2), (2.8, .2), (2.8, 0)], 24, "steel")
    m.pop(); m.pop(); m.heap(lo[0] + .3, (lo[2] + hi[2]) / 2, 1.8, 1.9, .3, 0, "sand"); m.weed((lo[0] - .3, lo[2] + .2), (lo[0] - .3, hi[2] - .2), (-1, 0), .05, .4, 4)


def chain(m, path, size=.4, r=.042):
    """Links along points, every second one on its side."""
    P = np.asarray(path, float); d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]; n = int(d[-1] / (size * .74))
    for i in range(n):
        s0 = i * size * .74; at = np.array([np.interp(s0 + size / 2, d, P[:, k]) for k in range(3)]); T = unit([np.interp(s0 + size, d, P[:, k]) - np.interp(s0, d, P[:, k]) for k in range(3)])
        U = unit(np.cross(T, (0, 1, 0) if abs(T[1]) < .8 else (0, 0, 1))); V = np.cross(U, T); W = U if i % 2 else unit(V + U * .4); k = size / 2 - r; b = size * .33
        m.tube([at + T * k * a + W * b * c for a, c in ((-1, -.45), (-.6, -1), (.6, -1), (1, -.45), (1, .45), (.6, 1), (-.6, 1), (-1, .45))], r, 5, "steel", closed=True)


# --- The ship's skin ----------------------------------------------------------------------------------------------------
def shell(m):
    """Her side in strakes, in and out by turns, with butt straps, rivets, the cut openings, frames inside and a cap rail."""
    rows = [-.35, .75, 1.6, 2.45, 3.3, 4.15, None]; xs0 = [*np.arange(-19.75, SHOULDER, .75), *np.arange(SHOULDER, BREAK, 2), BREAK]
    def P(x, y, sg, o): return (x, y, sg * (half(x, y) + o))
    def N(x, y, sg): e = .05; return unit((-(half(x + e, y) - half(x - e, y)) / (2 * e), -(half(x, y + e) - half(x, y - e)) / (2 * e), sg))
    NOSE = [0, .1, .22, .36, .52, .7, .86, 1]                # shares of the way from x = -19.75 to the stem, whose rake they follow
    def quad(x0, x1, y0, y1, sg, o, mat, inn=False, y1b=None, slope=None):
        """(y0, y1) at x0 and (y0, y1b) at x1. slope: shares f0, f1 of the nose instead of x0, x1."""
        y1b = y1 if y1b is None else y1b; X = lambda f, y: -19.75 + (tip(y) + .19 * (o < 0) + 19.75) * f
        c = [(x0, y0), (x1, y0), (x1, y1b), (x0, y1)] if slope is None else [(X(slope[0], y0), y0), (X(slope[1], y0), y0), (X(slope[1], y1b), y1b), (X(slope[0], y1), y1)]; pos = np.array([P(x, y, sg, o) for x, y in c]); nrm = np.array([N(x, y, sg) for x, y in c]) * (-1 if inn else 1); w, h = MATERIALS[mat]
        want = nrm.sum(0); idx = [0, 1, 2, 0, 2, 3]
        if np.cross(pos[1] - pos[0], pos[2] - pos[0]) @ want + np.cross(pos[2] - pos[0], pos[3] - pos[0]) @ want < 0: idx = idx[::-1]
        m.raw(pos, nrm, [(sg * x / w, (y + .5) / h if mat == "lightship" else y / h) for x, y in c], idx, mat)
    for sg in (-1, 1):
        cuts = [c for c in CUTS if c[0] == sg]; xs = sorted({*xs0, *[v for c in cuts for v in c[1:3]], *[t for t in (-14, -13.3, -12.6)]})
        for x0, x1 in zip(xs, xs[1:]):
            mid = (x0 + x1) / 2; hole = [c for c in cuts if c[1] < mid < c[2]]
            def runs(y0, y1):
                for c in sorted(hole, key=lambda c: c[3]):
                    if c[3] > y0 + .01: yield y0, min(y1, c[3])
                    y0 = max(y0, c[4])
                if y0 < y1 - .01: yield y0, y1
            for k, (y0, y1) in enumerate(zip(rows, rows[1:])):
                o = .028 if k % 2 else 0
                if y1 is None:
                    for a, b in runs(y0, 5): quad(x0, x1, a, top(x0) if b == 5 else b, sg, o, "lightship", y1b=top(x1) if b == 5 else b); a == y0 and m.face([P(x0, a, sg, -.2), P(x1, a, sg, -.2), P(x1, a, sg, o), P(x0, a, sg, o)], (0, -1, 0), "steel")
                    continue
                for a, b in runs(y0, y1):
                    if b > a and x0 >= tip(a) - 1.5: quad(x0, x1, a, b, sg, o, "lightship"); o and [m.face([P(x0, y, sg, 0), P(x1, y, sg, 0), P(x1, y, sg, o), P(x0, y, sg, o)], (0, d, 0), "steel") for y, d in ((y0, -1), (y1, 1)) if a <= y <= b]
            if x0 > -19.4 and x1 <= -13 or x0 >= -13:        # inside: hold and chain locker, and the bulwark above the deck
                for a, b in runs(FLOOR, DECK - .3): quad(x0, x1, a, b, sg, -.3, "cabin", True)
            if True:
                y = FORE if mid < -14 else DECK
                if not any(c[4] > 5 for c in hole): quad(x0, x1, y, top(x0), sg, -.2, "steel", True, y1b=top(x1)); cap(m, P, x0, x1, sg)
        for _, x0, x1, y0, y1 in cuts:                       # the thickness of the cuts, their corners and burnt edges
            y0, y1 = max(y0, -.3), min(y1, RAIL); c = .32; deckcut = y0 > 3
            for x, d in ((x0, 1), (x1, -1)):
                m.face([P(x, y0, sg, .03), P(x, y1, sg, .03), P(x, y1, sg, -.3), P(x, y0, sg, -.3)], (d, 0, 0), "steel")
                if not deckcut: [m.face([P(x, y1, sg, o), P(x + d * c, y1, sg, o), P(x, y1 - c, sg, o)], (0, 0, sg * q), "steel") for o, q in ((.03, 1), (-.3, -1))]; m.face([P(x + d * c, y1, sg, .03), P(x + d * c, y1, sg, -.3), P(x, y1 - c, sg, -.3), P(x, y1 - c, sg, .03)], (d, -1, 0), "steel")
            if deckcut: m.face([P(x0, y0, sg, .03), P(x1, y0, sg, .03), P(x1, y0, sg, -.35), P(x0, y0, sg, -.35)], (0, 1, 0), "steel"); continue
            m.face([P(x0, y1, sg, .03), P(x1, y1, sg, .03), P(x1, y1, sg, -.3), P(x0, y1, sg, -.3)], (0, -1, 0), "steel")
            m.face([P(x0, FLOOR, sg, .03), P(x1, FLOOR, sg, .03), P(x1, FLOOR, sg, -.35), P(x0, FLOOR, sg, -.35)], (0, 1, 0), "steel"); m.face([P(x0, FLOOR, sg, .03), P(x1, FLOOR, sg, .03), P(x1, -.3, sg, .03), P(x0, -.3, sg, .03)], (0, 0, sg), "steel")
            u = [(x0, FLOOR), (x0, y1 - c), (x0 + c, y1), *[(x, y1 + m.rng.uniform(-.03, .03)) for x in np.linspace(x0 + c, x1 - c, 6)[1:-1]], (x1 - c, y1), (x1, y1 - c), (x1, FLOOR)]; m.tube([P(x, y, sg, .035) for x, y in u], .035, 5, "steel")
        for f0, f1 in zip(NOSE[1:], NOSE):
            tops = [top(-19.75 + (tip(6.7) + 19.75) * f) for f in (f0, f1)]
            for k, (y0, y1) in enumerate(zip(rows, rows[1:])): quad(0, 0, y0, y1 or tops[0], sg, .028 * (k % 2), "lightship", y1b=y1 or tops[1], slope=(f0, f1))
            quad(0, 0, FORE, tops[0], sg, -.2, "steel", True, y1b=tops[1], slope=(f0, f1)); cap(m, P, *(-19.75 + (tip(6.7) + 19.75) * f for f in (f0, f1)), sg)
        # butt straps and rivets
        for k in range(1, 6):
            y0, y1 = rows[k] + .03, (rows[k + 1] or RAIL) - .03; y1 = min(y1, 4.9)
            for x in np.arange(-19 + 1.7 * (k % 2), BREAK - .4, 3.4):
                if any(c[1] - .25 < x < c[2] + .25 and c[3] < y1 and c[4] > y0 for c in cuts): continue
                o = (.028 if k % 2 else 0) + .016; n = N(x, y0, sg); quad(x - .11, x + .11, y0, y1, sg, o, "lightship")
                rivets(m, [P(x + d, y, sg, o) for d in (-.07, .07) for y in np.arange(y0 + .08, y1, .17)], n, .02)
        for k in range(1, 6):
            for a, b in ((-18, -14.5), (-14.5, -11), (-11, BREAK - .2)):
                pts = [P(x, rows[k] + (.06 if k % 2 else -.06), sg, .028) for x in np.arange(a, b, .3) if not any(c[1] - .1 < x < c[2] + .1 and c[3] < rows[k] < c[4] for c in cuts)]; rivets(m, pts, N((a + b) / 2, rows[k], sg), .02)
        # the rubbing strake along the deck, plated-over ports, freeing ports, what ran out of them
        xs = [-22.75, -22.5, *np.arange(-22.2, SHOULDER, .8), *np.arange(SHOULDER, BREAK + .1, 2)]
        for x0, x1 in zip(xs, xs[1:]):
            if any(c[3] < 4 < c[4] and c[1] < (x0 + x1) / 2 < c[2] for c in cuts): continue
            q = lambda x, y, o: P(x, y + (.0 if x > -14 else .6 * ease((-12 - x) / 3)), sg, o); n = N((x0 + x1) / 2, 4, sg)
            m.face([q(x0, 3.62, .13), q(x1, 3.62, .13), q(x1, 3.86, .13), q(x0, 3.86, .13)], n, "steel"); m.face([q(x0, 3.86, .13), q(x1, 3.86, .13), q(x1, 3.98, 0), q(x0, 3.98, 0)], n + (0, 1, 0), "steel"); m.face([q(x0, 3.62, .13), q(x1, 3.62, .13), q(x1, 3.5, 0), q(x0, 3.5, 0)], n - (0, 1, 0), "steel")
        for x in (-15.2, -9.4 if sg > 0 else -7.6, -1.1, 1.9, 4.9, 7.7): p = P(x, 2.98, sg, .0); m.push(*p, math.degrees(math.atan2(-N(x, 3, sg)[0], -N(x, 3, sg)[2]))); plated_port(m); m.pop()
        for x in (-7.4, -1.4, 2.4, 6.4):
            if not any(c[1] - .6 < x < c[2] + .6 and c[3] > 3 for c in cuts): m.box((x - .35, DECK + .06, sg * (BEAM + .015) - .02), (x + .35, DECK + .3, sg * (BEAM + .015) + .02), .008, "seal", skip="")
        for x in np.arange(-18, BREAK - .2, 1.0 if False else 2.0):     # frames, and a beam under the deck from side to side
            if any(c[1] - .15 < x < c[2] + .15 and c[3] < 1 for c in cuts): bottom = max(c[4] + .1 for c in cuts if c[1] - .15 < x < c[2] + .15)
            else: bottom = FLOOR
            b = half(x, 1.5) - .3; e = half(x, 3.4) - .3; bar(m, [(x, bottom, sg * (b - .06)), (x, 2.6, sg * (half(x, 2.6) - .36)), (x, 3.62, sg * (e - .06))], .1, .13)
            m.face([(x, 2.7, sg * e), (x, 3.6, sg * e), (x, 3.6, sg * (e - .9))], (1, 0, 0), "steel"); m.face([(x, 2.7, sg * e), (x, 3.6, sg * e), (x, 3.6, sg * (e - .9))], (-1, 0, 0), "steel")
            if sg > 0 and not WELL[0] < x < WELL[1]: m.box((x - .07, 3.36, -e), (x + .07, 3.62, e), .02, "steel", skip="t")
            elif sg > 0: m.box((x - .07, 3.36, -e), (x + .07, 3.62, WELL[2]), .02, "steel", skip="t")
    for z, y in ((-1.5, 3.42), (1.5, 3.42)): m.box((-13, y - .1, z - .06), (BREAK, y + .1, z + .06), .02, "steel", skip="t")
    bar(m, [(tip(y) + .02, y, 0) for y in (-.3, 1, 2.5, 4, 5.5, top(-23.9) + .16)], .2, .2, side=(0, 0, 1))


def plated_port(m, r=.3, out=0.0):
    """A port, closed with a bolted plate. Drawn looking along -Z."""
    m.push(0, 0, out); m.lathe((0, 0, 0), "z", [(-.075, 0), (-.075, r * .72), (-.05, r * .74), (-.05, r * .82), (-.09, r * .84), (-.09, r), (.06, r + .03)], 26, "steel")
    rivets(m, [(math.cos(a) * r * .6, math.sin(a) * r * .6, -.075) for a in np.arange(0, math.tau, math.tau / 8)], (0, 0, -1), .028); m.box((-r * .5, -.035, -.1), (r * .5, .035, -.07), .01, "steel", near=True); m.pop()


def cap(m, P, x0, x1, sg):
    a, b = top(x0), top(x1); q = lambda x, y, o, d: tuple(np.add(P(x, y, sg, o), (0, d, 0)))
    m.face([q(x0, a, .06, .06), q(x1, b, .06, .06), q(x1, b, -.26, .06), q(x0, a, -.26, .06)], (0, 1, 0), "steel")
    for o, s_ in ((.06, 1), (-.26, -1)): m.face([q(x0, a, o, .06), q(x1, b, o, .06), q(x1, b, o, -.06), q(x0, a, o, -.06)], (0, 0, sg * s_), "steel"); m.face([q(x0, a, o, -.06), q(x1, b, o, -.06), q(x1, b, 0 if s_ > 0 else -.2, -.06), q(x0, a, 0 if s_ > 0 else -.2, -.06)], (0, -1, 0), "steel")


def bow_decks(m):
    """The forecastle's deck, its step, and the level bits before the shoulder."""
    def deck(xs, y, up, mat="steel", o=-.18):
        for a, b in zip(xs, xs[1:]): c, d = (max(half(v, max(y, 1.4)) + o, .02) for v in (a, b)); m.face([(a, y, -c), (b, y, -d), (b, y, d), (a, y, c)], (0, up, 0), mat)
    xs = [-23.35, -23.1, -22.8, -22.4, *np.arange(-22, -13.9, .75), -13.9]
    deck(xs, FORE, 1); deck([-13.9, -13, -12, -11], DECK, 1); hold = [-18.9, -18.25, -17.5, -16.75, -16, -15.25, -14.5, -13.75, -13, -12, -11]; deck(hold, FLOOR, 1, o=-.28); deck(hold, DECK - .3, -1, o=-.28)
    c = half(-13.9, FORE); m.face([(-13.9, DECK, -c), (-13.9, DECK, c), (-13.9, FORE, c), (-13.9, FORE, -c)], (1, 0, 0), "steel"); m.box((-14.0, FORE - .1, -c + .2), (-13.84, FORE + .012, c - .2), .03, "steel", skip="w")
    ys = np.linspace(FLOOR, DECK - .3, 6)
    for a, b in zip(ys, ys[1:]): c, d = half(-18.9, a) - .24, half(-18.9, b) - .24; m.raw([(-18.9, a, -c), (-18.9, a, c), (-18.9, b, d), (-18.9, b, -d)], [(1, 0, 0)] * 4, [(z / 4, (y - FLOOR) / 4) for y, z in ((a, -c), (a, c), (b, d), (b, -d))], [0, 2, 1, 0, 3, 2], "cabin")
    for z in (-1.1, 1.1): m.box((-18.92, FLOOR, z - .05), (-18.78, DECK - .3, z + .05), .015, "steel", skip="wtb")
    m.box((-18.92, 1.0, -.35), (-18.78, 1.8, .35), .04, "steel", skip="w"); rivets(m, [(-18.78, y, z) for y in (1.08, 1.72) for z in (-.28, -.1, .1, .28)], (1, 0, 0), .02)
    for z in np.arange(-3.2, 3.3, .8): m.box((-13.86, DECK + .1, z - .03), (-13.8, FORE - .12, z + .03), .01, "steel", near=True)


def dune(m, x, z, rx, rz, h, yaw=0.0, seed=None):
    """Sand that gathered on the ground round the pool: it follows pool(), so nothing hangs over the edge."""
    g = np.random.default_rng(int(abs(x * 71 + z * 37) * 10)); ph = g.uniform(0, 6.28, 4); ca, sa = math.cos(math.radians(yaw)), math.sin(math.radians(yaw)); n = 40
    def at(a, f):
        e = f * (1 + .15 * math.sin(2 * a + ph[0]) + .10 * math.sin(3 * a + ph[1]) + .05 * f * math.sin(7 * a + ph[2]) + .03 * f * math.sin(13 * a + ph[3])); u, v = rx * e * math.cos(a), rz * e * math.sin(a); X, Z = x + u * ca - v * sa, z + u * sa + v * ca
        return X, min(pool(X, Z), 0) + h * (1 - f * f) ** 1.6 * (1 + .2 * math.sin(3 * a + ph[1]) * f) - .012 * f, Z
    patch(m, [[at(i * math.tau / n, f) for i in range(n + 1)] for f in (0, .2, .4, .6, .78, .92, 1.0)], "silt")


def rough(seed, waves=((1.9, .55), (.85, .30), (.40, .17), (.19, .08))):
    """A smooth uneven field over (a, b), about -1..1: `waves` are lengths in metres and shares."""
    g = np.random.default_rng(seed); W = [(math.cos(t) * math.tau / l, math.sin(t) * math.tau / l, f, k / 1.6) for l, k in waves for t, f in zip(g.uniform(0, math.pi, 3), g.uniform(0, math.tau, 3))]
    return lambda a, b: sum(k * np.sin(u * a + v * b + f) for u, v, f, k in W)


def torn(m, at, field, x0, x1, y0, y1, uv, step=.15, thick=.045, curl=.22, seed=0, front="lightship", back="steel", dish=.03, out=(0, 0, 1)):
    """A piece of skin with a real tear: at(x, y) gives points on it, field(x, y) how many metres it is to the torn edge (less than 0: gone).
    The cells are cut along the edge, which has the thickness of the plate and is bent out of its plane."""
    nx, ny = max(2, round((x1 - x0) / step)), max(2, round((y1 - y0) / step)); X, Y = np.meshgrid(np.linspace(x0, x1, nx + 1), np.linspace(y0, y1, ny + 1), indexing="ij"); F = field(X, Y); bend = rough(seed + 77, ((1.6, .8), (.7, .35)))
    def lie(x, y, f):
        e = 1e-2; p = np.asarray(at(x, y), float); n = np.cross(np.subtract(at(x + e, y), p), np.subtract(at(x, y + e), p)); n = unit(n); n = n if n @ np.asarray(out, float) > 0 else -n
        return p + n * (curl * math.exp(-max(f, 0) / .20) * bend(x, y) - dish * math.sin(math.pi * (((x - BREAK - .5) / .55) % 1)) ** 2 * min(1, max(f, 0) / .3)), n
    ids, V, B, N, Q = {}, [], [], [], []
    def vert(key, x, y, f):
        if key not in ids: p, n = lie(x, y, f); ids[key] = len(V); V.append(p); B.append(p - n * thick); N.append(n); Q.append(uv(x, y))
        return ids[key]
    tri, rim = [], []
    for i in range(nx):
        for j in range(ny):
            c = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]; f = [F[k] for k in c]
            if max(f) <= 0: continue
            poly = []
            for k in range(4):
                a, b, fa, fb = c[k], c[(k + 1) % 4], f[k], f[(k + 1) % 4]
                if fa > 0: poly.append((vert(a, X[a], Y[a], fa), False))
                if (fa > 0) != (fb > 0): t = fa / (fa - fb); lo_, hi_ = sorted((a, b)); poly.append((vert((lo_, hi_), X[a] + (X[b] - X[a]) * t, Y[a] + (Y[b] - Y[a]) * t, 0.0), True))
            tri += [(poly[0][0], poly[k][0], poly[k + 1][0]) for k in range(1, len(poly) - 1)]; rim += [(p[0], q[0]) for p, q in zip(poly, poly[1:] + poly[:1]) if p[1] and q[1]]
    if not tri: return
    V, B, N, Q, T = np.array(V), np.array(B), np.array(N), np.array(Q), np.array(tri); S = np.zeros_like(V); e = np.cross(V[T[:, 1]] - V[T[:, 0]], V[T[:, 2]] - V[T[:, 0]]); bad = (e * N[T[:, 0]]).sum(1) < 0; T[bad] = T[bad][:, ::-1]; e[bad] *= -1
    for k in range(3): np.add.at(S, T[:, k], e)
    S = S / np.maximum(np.linalg.norm(S, axis=1, keepdims=True), 1e-9); m.raw(V, S, Q, T.reshape(-1), front); m.raw(B, -S, np.c_[V[:, 0] / 4 + V[:, 2] / 5, V[:, 1] / 4], T[:, ::-1].reshape(-1), back)
    P, I, NN, U = [], [], [], []; mid = V[T].mean(1)
    for a, b in rim:
        o = len(P); q = [V[a], V[b], B[b], B[a]]; near_ = mid[np.argmin(((mid - (V[a] + V[b]) / 2) ** 2).sum(1))]; w = unit((V[a] + V[b]) / 2 - near_); w = unit(w - S[a] * (w @ S[a])); t = (0, 1, 2, 0, 2, 3); P += q; NN += [w] * 4; U += [(.80, .30), (.84, .30), (.84, .31), (.80, .31)]; I += [o + k for k in (t if np.cross(q[1] - q[0], q[2] - q[0]) @ w > 0 else (0, 2, 1, 0, 3, 2))]
    if P: m.raw(P, NN, U, I, back)


def aft(x): return half(x, 0) if x < 18 else half(18, 0) * math.sqrt(max(0, 1 - ((x - 18) / 4.1) ** 2)) + .06


def rib(m, x, sg, y0, y1, web=.24, t=.045, fl=.13, run=0.0, off=.03, bent=0.0, lean_=0.0):
    """One of her frames from height y0 to y1, on the curve of her fallen side. run: how far it goes on along her bottom, round the bilge."""
    c = aft(x) - off; P, In = [], []; R = .85
    if run:
        for u in (np.linspace(run, R, max(2, int((run - R) / .5) + 1))[:-1] if run > R + .1 else []): P.append((x, .07, sg * (c - u))); In.append((0, 1, 0))
        for a in np.linspace(0, math.pi / 2, 6)[:-1]: P.append((x, .07 + R * (1 - math.cos(a)), sg * (c - R * (1 - math.sin(a))))); In.append((0, math.cos(a), -sg * math.sin(a)))
        y0 = .07 + R
    if y1 > y0 + .05:
        ys = np.linspace(y0, y1, max(3, int((y1 - y0) / .42) + 1))
        for y in ys: f = (y - ys[0]) / (ys[-1] - ys[0]); z = c - fallen(x, y) - bent * max(0, f - .55) ** 2 * 4; d = (fallen(x, y + .05) - fallen(x, y - .05)) / .1; P.append((x + lean_ * f, y, sg * z)); In.append((0, -d, -sg))
    if len(P) > 1: K.frame_bar(m, P, In, web, t, fl)


def wreck(m):
    """Where the stern broke off, open like the ribs of a whale: her frames fall in from both sides, what is left of the skin hangs on them in
    torn sheets, half beams with knees, a piece of the main deck that sagged from its last beams, the steering flat in the counter with its cant
    frames, the pipes that ran aft. What is solid (ship()) is drawn as thick as it is; the rest hangs above 2.5 m or lies flat."""
    r = m.rng; sag = fallen; rows = [.75, 1.6, 2.45, 3.3, 4.15]
    for sg in (-1, 1):
        at = lambda x, y: (x, y, sg * (aft(x) - sag(x, y) + .01 + .028 * (sum(y > v for v in rows) % 2 == 0) * (1 - ease((x - BREAK) / .8)))); uv = lambda x, y: (sg * x / 16, (y + .5) / 8); n = rough(5 + sg)
        # how far aft each strake still reaches: they part along their seams, so the tear goes in steps with slants between
        ends = np.array([10.5, 10.2, 10.8, 10.35, 11.1, 12.3, 12.9] if sg < 0 else [15.0, 15.2, 15.0, 14.7, 12.6, 14.0, 14.9]); mids = [-.3, .35, 1.15, 2.0, 2.85, 3.7, 4.7]; reach = lambda y: np.interp(y, [v for q in mids for v in (q - .27, q + .27)], np.repeat(ends, 2))
        whole = lambda x, y: np.minimum((reach(y) - x) * .8 + .22 * n(x, y), 9)
        def blob(a, b, c, d, k=.16): return lambda x, y: np.minimum(np.minimum(x - a, b - x), np.minimum(y - c, d - y)) + k * n(x + 3, y)
        # holes that the sea ate into it
        hole = (lambda x, y: np.hypot((x - 12.0) / 1.5, (y - 3.62) / .62) * .7 - .7 + .16 * n(x, y)) if sg > 0 else (lambda x, y: np.hypot((x - 10.0) / .5, (y - 1.7) / .7) * .6 - .6 + .14 * n(x, y))
        low = -1.0 if sg > 0 else -.35
        torn(m, at, lambda x, y: np.where(x < BREAK + .06, 1, np.minimum(whole(x, y), hole(x, y))), BREAK - .02, 15.6 if sg > 0 else 13.8, low, 5.05, uv, seed=3 + sg, out=(0, 0, sg))
        if sg < 0: torn(m, at, blob(15.0, 17.25, -2, 2.62, .10), 14.8, 17.5, -1.0, 3.0, uv, seed=9, out=(0, 0, sg)); torn(m, at, blob(14.2, 16.2, 3.25, 4.75), 14, 16.5, 2.9, 5.0, uv, seed=12, out=(0, 0, sg))
        for x0, x1, s_ in ((9.1, 10.3, sg), (10.7, 12.7, 1), (12.9, 14.6, 1), (15.2, 17.0, -1)):
            if s_ == sg and not (sg < 0 and x0 < 10):
                for a, b in D.segments(x0, x1, .7): m.weed((a, sg * (aft(a) + .02)), (b, sg * (aft(b) + .02)), (0, sg), min(pool((a + b) / 2, sg * aft(a)), 0) + .02, .55, 3)
    solid = {(-1, x): a for x, a, b in RIBS if a} | {(1, x): b for x, a, b in RIBS if b}; plated = lambda x, sg: 9.2 < x < 14.6 if sg > 0 else 15.1 < x < 17.1
    crown = lambda x: 5.9 - .17 * (x - BREAK) if x < 17.6 else 0
    for sg in (-1, 1):
        for k, x in enumerate(np.arange(9.5, 17.8, .55)):
            c = aft(x); deep_ = pool(x, sg * (c - .6)) < -.35; run = r.uniform(.9, 2.4) if not deep_ else r.uniform(.9, 1.7); h = min((v for (s_, q), v in solid.items() if s_ == sg and abs(q - x) < .29), default=0); X = next((q for (s_, q) in solid if s_ == sg and abs(q - x) < .29), x)
            if h: rib(m, X, sg, 0, h, .33, .075, .18, run + .2, .02, r.uniform(0, .12), r.uniform(-.06, .06))
            elif plated(x, sg): rib(m, x, sg, 0, crown(x) - r.uniform(0, .9), run=run, bent=r.uniform(0, .15))
            else:                                                    # gone at shoulder height: a floor in the sand, and its upper half on the stringers
                if r.uniform() < .8: K.frame_bar(m, [(x, .07, sg * (c - run)), (x, .07, sg * (c - .9)), (x + r.uniform(-.1, .1), .20, sg * (c - .45))], [(0, 1, 0)] * 3, .17, .045, .12)
                rib(m, x, sg, r.uniform(2.58, 2.8), crown(x) - r.uniform(0, 1.1) * (r.uniform() < .6), bent=r.uniform(-.05, .25), lean_=r.uniform(-.07, .07))
            if x < 16.5 and (h > 3.7 or r.uniform() < .5) and (sg < 0 or x > 12.7):      # half a deck beam on its knee, broken off
                l = r.uniform(.8, 2.1); z0 = c - .2 - sag(x, 3.7); d = r.uniform(.1, .8) * l / 2; q = np.array([(x, 3.62, sg * z0), (x, 3.60, sg * (z0 - l * .4)), (x, 3.58 - d * .3, sg * (z0 - l * .75)), (x + r.uniform(-.12, .12), 3.56 - d, sg * (z0 - l))]); K.frame_bar(m, q, np.repeat([[0, -1.0, 0]], 4, 0), .20, .05, .13)
                for s_ in (-1, 1): m.face([(x + s_ * .02, 3.62, sg * z0), (x + s_ * .02, 3.62, sg * (z0 - .5)), (x + s_ * .02, 3.0, sg * (z0 + .1))], (s_, 0, 0), "steel")
        for y, x1 in ((2.72, 17.4), (4.2, 16.4 if sg > 0 else 15.6)):      # stringers: shelves along the frames that end in the air
            xs = np.arange(BREAK - .2, x1 + .1, .55); q = np.array([(x, y + .03 * math.sin(2 * x), sg * (aft(x) - sag(x, y) - .20)) for x in xs]); q[-1] += (0, -.30, -sg * .22); q[-2] += (0, -.08, -sg * .06); K.flat_bar(m, q, (0, 0, 1), .28, .045); K.flat_bar(m, q - (0, .08, sg * .13), (0, 1, 0), .14, .04)
        for x in np.arange(18.05, 20.7, .52): K.frame_bar(m, [(x, .05, sg * max(.3, aft(x) - 1.7)), (x, .07, sg * (aft(x) - .7)), (x, .22, sg * (aft(x) - .25))], [(0, 1, 0)] * 3, .16, .045, .12)
        # the counter: its rail, the cant frames that fan out under it, a few plates
        ring = [(x, 5.02 + .03 * (x - 17) - (.25 if x < 17.5 else 0), sg * aft(x)) for x in np.r_[17.3, np.arange(17.7, 21.9, .35), 21.95, 22.08]]; K.flat_bar(m, ring, (0, 1, 0), .24, .06); K.flat_bar(m, np.add(ring, (0, .13, -sg * .06)), (0, 0, 1), .26, .045)
        C = ((3.28, .55), (3.6, .70), (3.95, .82), (4.45, .94), (5.02, 1.0))
        for x in np.r_[np.arange(17.7, 21.3, .52), 21.62]: K.frame_bar(m, [(x, y_, sg * (aft(x) * f - .03)) for y_, f in C], np.repeat([[0, .3, -sg]], 5, 0), .16, .05, .11)
        def bowl_(x, y): f = float(np.interp(y, [c_[0] for c_ in C], [c_[1] for c_ in C])); return x, y, sg * (aft(min(x, 22.05)) * f + .01)
        for a, b, c_, d, k in (((18.0, 19.6, 4.2, 5.2, 21), (19.9, 21.9, 3.5, 5.2, 22)) if sg < 0 else ((18.2, 21.9, 4.05, 5.2, 23), (19.4, 21.2, 3.2, 4.4, 24))): torn(m, bowl_, (lambda n_: lambda x, y: np.minimum(np.minimum(x - a, b - x), np.minimum(y - c_, 9)) + .20 * n_(x, y))(rough(k)), a - .2, min(b + .2, 22.0), 3.3, 5.0, uv, curl=.13, seed=k, dish=.0, out=(0, 0, sg))
    # the steering flat in the counter: plate on beams, the rudder's head with its quadrant and the ends of the chains
    xs = np.linspace(18.0, 21.75, 9); w = lambda x: aft(x) * .57; tear = r.uniform(-.35, .3, 11)
    for i in range(8):
        for j in range(10):
            p = [(xs[a] + (tear[b] if a == 0 else 0), 3.30, w(xs[a]) * (b / 5 - 1)) for a, b in ((i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1))]
            if (i, j) in ((1, 3), (1, 4), (2, 4), (0, 3), (0, 4), (0, 7)): continue
            m.face(p, (0, 1, 0), "steel"); m.face([np.subtract(v, (0, .04, 0)) for v in p], (0, -1, 0), "steel")
    for x in (18.25, 19.1, 19.95, 20.8): K.frame_bar(m, [(x, 3.26, z) for z in np.linspace(-w(x), w(x), 4)], np.repeat([[0, -1.0, 0]], 4, 0), .18, .045, .12)
    m.lathe((21.05, 3.32, 0), "y", [(0, .34), (.08, .34), (.10, .22), (.34, .2), (.36, 0)], 14, "steel"); arc = [(21.05 - 1.0 * math.cos(t), 3.86, 1.0 * math.sin(t)) for t in np.linspace(-1.25, 1.25, 13)]; K.flat_bar(m, arc, (0, 1, 0), .14, .05); m.lathe((21.05, 3.6, 0), "y", [(0, .1), (.42, .1), (.44, 0)], 10, "steel"); [K.flat_bar(m, [(21.05, 3.86, 0), arc[i]], (0, 1, 0), .09, .04) for i in (0, 4, 8, 12)]
    chain(m, [(20.72, 3.9, .96), (19.6, 3.48, 1.3), (18.2, 3.36, 1.5), (17.7, 3.05, 1.55), (17.6, 2.55, 1.5)], .22, .022); chain(m, [(20.72, 3.9, -.96), (19.5, 3.36, -1.2), (18.7, 3.36, -1.3)], .22, .022)
    # the main deck on one side, sagging from its last beams; you see it from below and on edge
    zs = np.linspace(1.35, 4.42, 8); xs = np.linspace(BREAK - .02, 12.7, 8); down = lambda x, z: DECK - .09 * max(0, x - BREAK) ** 1.9 * (1 - .28 * (z - 1.35) / 3.1) - .02; end = r.uniform(-1.4, .12, 8); end[-2:] = (-.1, .1); side = np.r_[0, r.uniform(-.1, .5, 7)]
    G = [[(BREAK + (x - BREAK) * (1 + end[j] / 3.7), z + (side[i] if j == 0 else 0)) for j, z in enumerate(zs)] for i, x in enumerate(xs)]
    for i in range(7):
        for j in range(7):
            p = [(u, down(u, v), v) for u, v in (G[i][j], G[i + 1][j], G[i + 1][j + 1], G[i][j + 1])]; m.face(p[:3], (.3, 1, 0), "steel"); m.face([p[0], p[2], p[3]], (.3, 1, 0), "steel"); q = [np.subtract(v, (0, .035, 0)) for v in p]; m.face(q[:3], (-.3, -1, 0), "steel"); m.face([q[0], q[2], q[3]], (-.3, -1, 0), "steel")
            if i == 6: m.face([p[1], p[2], q[2], q[1]], (1, 0, 0), "steel")
            if j == 0: m.face([p[0], p[1], q[1], q[0]], (0, 0, -1), "steel")
    for x, z0 in ((9.75, .7), (10.6, 1.6), (11.45, 1.2), (12.2, 2.3)): z = np.linspace(z0, 4.4, 5); K.frame_bar(m, [(x, down(x, max(v, 1.35)) - .04 - (.18 if v == z0 else 0), v) for v in z], np.repeat([[0, -1.0, 0]], 5, 0), .20, .05, .14)
    for z in (2.35, 3.4): K.flat_bar(m, [(x, down(x, z) - .13, z) for x in np.linspace(9, 11.9, 6)], (0, 1, 0), .17, .035)
    for y, d in ((FLOOR, .5), (DECK, 1.1)):                  # torn edges of floor and deck
        zs = np.linspace(-BEAM + .1, BEAM - .1, 19); t = r.uniform(.05, 1, 19) ** 1.5 * d; dr = r.uniform(0, .45, 19) * t
        for i in range(18):
            if y > 1 and zs[i] > 1.2: continue
            p = [(BREAK, y, zs[i]), (BREAK + t[i], y - dr[i], zs[i]), (BREAK + t[i + 1], y - dr[i + 1], zs[i + 1]), (BREAK, y, zs[i + 1])]; m.face(p, (0, 1, 0), "steel"); m.face([np.subtract(v, (0, .03, 0)) for v in p], (0, -1, 0), "steel"); m.face([p[1], p[2], np.subtract(p[2], (0, .03, 0)), np.subtract(p[1], (0, .03, 0))], (1, 0, 0), "steel")
        lo = 0 if y < 1 else DECK - .3; m.face([(BREAK, lo, -BEAM), (BREAK, lo, BEAM), (BREAK, y, BEAM), (BREAK, y, -BEAM)], (1, 0, 0), "steel")
    for z in np.arange(-4.2, 4.3, .7): m.box((BREAK - .02, .03, z - .02), (BREAK + r.uniform(.05, .35), FLOOR - .03, z + .02), 0, "steel", skip="w")      # the floors of her double bottom, cut through
    for z, l in ((-3.4, 2.4), (-1.5, 1.2), (.1, 1.7)): e = r.uniform(.2, .6); K.frame_bar(m, [(BREAK - .1, 3.55, z), (BREAK + l * .5, 3.5, z), (BREAK + l, 3.5 - e, z + r.uniform(-.3, .3))], np.repeat([[0, -1.0, 0]], 3, 0), .22, .05, .16)
    # what ran aft along her sides: pipes in their hangers, the exhaust, conduits; torn off at different lengths, some with the flange still on
    for sg, y, x1, q, off, d in ((1, 2.62, 13.6, .085, .42, .02), (1, 3.02, 12.2, .06, .40, .25), (1, 3.18, 15.3, .045, .36, .5), (-1, 3.06, 12.6, .075, .42, .3), (-1, 3.22, 14.6, .045, .38, .45), (-1, 2.66, 10.9, .06, .40, .0)):
        X = np.r_[BREAK - .4, np.arange(BREAK + .6, x1 - .5, 1.1), x1 - .45, x1]; Q = [(x, y + .015 * math.sin(3 * x + y), sg * (aft(x) - sag(x, y) - off)) for x in X]; Q[-1] = tuple(np.add(Q[-1], (0, -d * .4, -sg * d))); F.pipe(m, Q, q, 1.6); n_ = unit(np.subtract(Q[-1], Q[-2])); m.tube([np.subtract(Q[-1], n_ * .03), np.add(Q[-1], n_ * .02)], q * 1.8, 10, "steel"); m.tube([np.add(Q[-1], n_ * .015), np.add(Q[-1], n_ * .026)], q * .8, 9, "seal")
    F.pipe(m, [(BREAK - .3, 3.02, -.9), (BREAK + 1.5, 2.98, -.9), (BREAK + 2.1, 2.9, -1.0)], .15, 1.2); m.tube([(BREAK + 2.09, 2.9, -1.0), (BREAK + 2.12, 2.9, -1.005)], .125, 12, "seal"); [m.tube([(x, 3.0, -.9), (x, 3.45, -.9)], .016, 4, "steel") for x in (BREAK + .5, BREAK + 1.2)]
    for z, l in ((-2.8, 1.5), (-.3, 1.9), (.6, 2.3), (1.9, 1.2), (3.0, 1.7)): m.tube([(BREAK - .1, 3.4, z), (BREAK + .35, 3.2, z), (BREAK + .5, 3.4 - l * .7, z + .05), (BREAK + .45, 3.4 - l, z + .1)], .016, 5, "cable")
    # keel, the shaft in its bearings, the stern frame, the rudder with its arms
    bar(m, [(BREAK + 4.5, -.02, 0), (17, .1, 0), (21.3, .16, 0)], .34, .26, side=(0, 0, 1)); m.tube([(14.2, .02, .62), (17.6, .20, .5), (20.6, .26, .35)], .13, 10, "steel"); [m.lathe((x, .0 + .06 * (x - 14) / 2, .62 - .03 * (x - 14)), "x", [(-.06, .13), (-.06, .24), (.06, .24), (.06, .13)], 12, "steel") for x in (15.2, 18.6)]
    m.box((21.2, -.3, -.2), (21.65, 5.0, .2), .06, "lightship", base=-.5, style="clean"); m.tube([(21.72, .2, 0), (21.72, 5.2, 0)], .13, 10, "steel"); m.lathe((21.72, 5.2, 0), "y", [(-.05, .2), (.1, .2), (.14, .1), (.14, 0)], 10, "steel")
    bar(m, [(21.4, 3.2, 0), (20.9, 3.35, 0), (20.0, 3.1, 0), (19.2, 2.7, 0)], .3, .24, side=(0, 0, 1)); m.lathe((20.55, 1.35, 0), "x", [(-.35, 0), (-.35, .2), (.0, .3), (.55, .3), (.65, .2)], 14, "steel"); bar(m, [(21.4, 1.35, 0), (20.9, 1.35, 0)], .5, .34, side=(0, 0, 1))
    m.box((21.80, .35, -.07), (23.5, 3.55, .07), .05, "lightship", base=-.5, style="clean", skip=""); bar(m, [(21.8, .4, 0), (23.42, .5, 0), (23.55, 1.4, 0), (23.55, 3.2, 0), (23.2, 3.5, 0), (21.8, 3.55, 0)], .2, .08, side=(0, 0, 1))
    for y in (.8, 1.55, 2.3, 3.05): m.box((21.6, y - .07, -.14), (23.3, y + .07, .14), .03, "steel", skip=""); rivets(m, [(x, y, z) for x in np.arange(21.9, 23.2, .22) for z in (-.145,)], (0, 0, -1), .024); rivets(m, [(x, y, .145) for x in np.arange(21.9, 23.2, .22)], (0, 0, 1), .024)
    W_.tress(m, [((r.uniform(21.85, 23.45), r.uniform(.45, 1.25), sg * .08), (0, 0, sg), .7) for sg in (-1, 1) for _ in range(34)], (.15, .4), (.018, .045), 7); W_.barnacles(m, (21.9, .4, -.075), (23.4, 2.0, -.075), (0, 0, -1), 160); W_.barnacles(m, (21.9, .4, .075), (23.4, 2.0, .075), (0, 0, 1), 160)
    m.push(25.6, .16, 6.5, 30); m.lathe((0, 0, 0), "y", [(-.1, .2), (.12, .2), (.2, .12), (.2, 0)], 12, "steel")     # the screw, fallen flat
    for k in range(4):
        a = k * math.pi / 2; q = lambda u, v, y: (u * math.cos(a) - v * math.sin(a), y, u * math.sin(a) + v * math.cos(a)); o = [(.15, -.08), (.5, -.3), (.9, -.36), (1.12, -.1), (1.12, .14), (.9, .34), (.5, .26), (.15, .08)]
        up = [q(u, v, .06 - v * .3) for u, v in o]; m.face(up, (0, 1, 0), "steel"); m.face([np.subtract(p, (0, .05, 0)) for p in up], (0, -1, 0), "steel")
        for i in range(8): m.face([up[i], up[(i + 1) % 8], np.subtract(up[(i + 1) % 8], (0, .05, 0)), np.subtract(up[i], (0, .05, 0))], np.subtract(up[i], (0, .1, 0)), "steel", near=True)
    m.pop(); m.heap(25.2, 6.9, 1.6, 1.1, .12, 0, "sand", 30)
    for x, z, w, d, a in ((13.8, -1.8, 1.5, .8, 30), (16.6, 1.9, 1.7, .9, -25), (18.4, -1.2, 1.1, .7, 70), (12.2, 3.1, 1.2, .7, 10)): lean(m, x, min(pool(x, z), 0) + .06, z, a, r.uniform(-5, 5), r.uniform(-5, 5)); n = 8; e = [(w * math.cos(t) * r.uniform(.7, 1.1), r.uniform(-.03, .12), d * math.sin(t) * r.uniform(.7, 1.1)) for t in np.arange(n) * math.tau / n]; [m.face([(0, .07, 0), e[i], e[(i + 1) % n]], (0, 1, 0), "steel") for i in range(n)]; m.pop()      # plates of her, flat in the sand
    for x, z, a, l, c in ((18.6, -5.6, 25, 3.4, .5), (15.2, 6.4, -14, 2.8, -.4), (19.6, 3.6, 70, 2.2, .3)):      # frames that fell, half sunk
        ca, sa = math.cos(math.radians(a)), math.sin(math.radians(a)); t = np.linspace(-.5, .5, 9); u, v = t * l, c * (1 - 4 * t * t); X, Z = x + u * ca - v * sa, z + u * sa + v * ca; Y = [min(pool(a_, b_), 0) + .07 + .10 * e for a_, b_, e in zip(X, Z, t)]; N_ = np.array([(-sa, 0, ca)] * 9) * np.sign(c) * -1; K.frame_bar(m, np.stack([X, Y, Z], -1), N_, .22, .05, .13)
    for x, z, rx, rz, h, a in ((16.8, .6, 3.6, 2.0, .15, 4), (12.4, 4.7, 2.4, .7, .26, 0), (18.4, -4.6, 2.4, 1.2, .2, 20), (21.8, .9, 1.7, 1.3, .22, 0), ): dune(m, x, z, rx, rz, h, a)


def aboard(m):
    """The inside of her, as a ship's: battens along the hold's frames, pipes with valves under the deck, what the crew left on hooks and shelves, leaks."""
    W, E, N, S = 90, -90, 0, 180
    for sg in (-1, 1):
        cuts = [c for c in CUTS if c[0] == sg and c[3] < 1]
        for y in (.75, 1.25, 1.75, 2.25):
            for a, b in ((-12.7, 2.35), (2.9, 8.8)):
                x = a
                while x < b - .5:                                    # in lengths of two frames, some gone
                    e = min(x + 3.96, b)
                    if not any(c[1] - .2 < e and x < c[2] + .2 for c in cuts) and not (sg > 0 and e > 7.7) and m.rng.uniform() > .16 and not (sg > 0 and -3.4 < e and x < 1.7): d = m.rng.uniform(-.05, .05) if m.rng.uniform() < .8 else -.25; m.box((x + .03, y - .07, min(sg * 4.22, sg * 4.185)), (e - .03, y + .07, max(sg * 4.22, sg * 4.185)), 0, "steel", skip="")
                    x = e
        F.pipe(m, [(-12.8, 3.1, sg * 3.95), (2.45, 3.1, sg * 3.95)], .06, 2.4); F.pipe(m, [(2.75, 3.1, sg * 3.95), (8.95, 3.1, sg * 3.95)], .06, 2.4); F.leak(m, -10.8 + 3 * sg, 3.3, sg * 4.33, N if sg > 0 else S, 2.2, .4); F.leak(m, 5.6, 3.3, sg * 4.33, N if sg > 0 else S, 2.4, .5)
    for x in (-8.0, -1.2, 5.0): m.lathe((x, 3.1, -3.72), "z", [(-.03, 0), (-.03, .04), (0, .04), (0, .15), (.03, .15), (.03, .12), (.01, .12), (.01, 0)], 12, "steel", True); m.lathe((x, 3.1, -3.95), "x", [(-.12, .1), (-.04, .1), (0, .13), (.04, .1), (.12, .1)], 10, "steel")
    for x, z in ((-5.6, -1.5), (-5.6, 1.5), (-10.2, -1.5), (0.0, -1.5)): m.tube([(x, FLOOR, z), (x, 3.36, z)], .055, 8, "steel"); m.lathe((x, FLOOR, z), "y", [(0, .15), (.04, .15), (.06, .06)], 10, "steel"); m.lathe((x, 3.32, z), "y", [(-.12, .06), (0, .16)], 10, "steel")
    F.shelf(m, -12.88, 1.55, 2.6, E, 1.5, .14, 2, seed=8); F.hooks(m, -12.88, 1.8, -2.0, E, 1.0, 6, 4); F.hooks(m, 2.48, 1.85, .95, W, 1.0, 6, 12); F.hooks(m, 2.72, 1.8, .6, E, 1.2, 7, 14); F.shelf(m, 2.72, 1.45, -.2, E, .8, .14, 2, seed=16); F.leak(m, 2.48, 3.4, .5, W, 2, .5); F.leak(m, -12.88, 3.4, -.6, E, 2, .5)
    # the gauges over the engine, its valves and the ladder of rungs beside it
    m.box((2.71, 1.75, 1.75), (2.78, 2.45, 2.45), .02, "steel", skip=""); [m.push(2.76, y, z, E) or m.lathe((0, 0, 0), "z", [(-.05, .0), (-.05, r_), (-.02, r_ * 1.15), (0, r_ * 1.15)], 14, "cast") or m.pop() for y, z, r_ in ((2.24, 1.95, .11), (2.24, 2.24, .11), (1.94, 2.1, .08))]
    # the house: a tide clock, shelves over the chart table, the crew's hooks, lines along the ceiling, a rail round the bunk's lamp
    f = DECK; F.shelf(m, -4.36, f + 1.42, -1.5, E, 1.7, .14, 2, .36, 3); F.dial(m, -4.36, f + 2.35, .35, E, .2, 1.1); F.hooks(m, 3.9, f + 1.75, 2.57, N, 1.2, 7, 6); F.shelf(m, -1.9, f + 2.0, 2.57, N, 1.1, .14, 2, .32, 17); F.shelf(m, 4.6, f + 1.5, -2.57, S, 1.6, .14, 2, .34, 19); F.leak(m, -.9, f + 2.9, -2.57, S, 2.2, .4); F.leak(m, 5.87, f + 2.9, 1.2, W, 2.2, .4); F.leak(m, -4.37, f + 2.9, 1.7, E, 1.8, .4)
    F.arm_lamp(m, -4.37, f + 1.95, -.55, E, .45, .13); F.pipe(m, [(-4.2, f + 2.85, 2.45), (5.7, f + 2.85, 2.45), (5.74, .1 + f, 2.45)], .05, 2.2)
    g = np.random.default_rng(5); [m.box((-4.2 + d, f + .95 + .004 * i, -2.2 + .5 * i), (-3.62 + d, f + .956 + .004 * i, -1.4 + .5 * i), .0, "cast", skip="") for i, d in enumerate((.02, .1))]      # charts on the table
    F.cloth(m, np.linspace(-1.5, .4, 9), np.linspace(1.62, 2.44, 5), f + .60 + g.uniform(-.015, .03, (9, 5)) + np.r_[np.zeros(6), .04, .09, .06][:, None])


def on_deck(m):
    """What a deck has: bitts, fairleads, ventilators, hatch with its battens, stanchions round the house, ladders, wires to the davits, a ring, lamps."""
    W, E, N, S = 90, -90, 0, 180; f = DECK
    for x, z in ((-11.3, 3.9), (7.6, 3.75), (7.6, -3.75), (-12.2, -3.7)):      # bitts in pairs, against the bulwark
        m.box((x - .5, f, z - .16), (x + .5, f + .06, z + .16), .01, "steel"); [m.lathe((x + d, f + .05, z), "y", [(0, .12), (.30, .12), (.31, .16), (.35, .16), (.36, 0)], 12, "steel") for d in (-.28, .28)]
    for sg in (-1, 1):                                               # stays of the bulwark
        for x in np.arange(-10.5, 8.8, 1.9):
            if not any(c[0] == sg and c[3] > 3 and c[1] - .2 < x < c[2] + .2 for c in CUTS): z = sg * (BEAM - .22); m.face([(x, f, z), (x, f, z - sg * .15), (x, RAIL - .1, z)], (1, 0, 0), "steel"); m.face([(x, f, z), (x, f, z - sg * .15), (x, RAIL - .1, z)], (-1, 0, 0), "steel")
    roof = f + 3.3; F.rail(m, [(-4.8, roof, -3.0), (6.3, roof, -3.0), (6.3, roof, 3.0), (-4.8, roof, 3.0)], closed=True, h=.95, gap=1.85)
    F.window(m, -4.62, f + 1.35, -1.3, W, .8, .62, 0, False, 0); F.window(m, -4.62, f + 1.35, 1.3, W, .8, .62, .5, False, 0)
    F.arm_lamp(m, -2.4, f + 2.55, -2.83, N, .4, .16); F.arm_lamp(m, 2.8, f + 2.55, 2.83, S, .4, .16); F.arm_lamp(m, 6.13, f + 2.55, -.6, E, .4, .16)
    y0 = roof + 2.6; F.rail(m, [(-2.7, y0, -2.1), (1.5, y0, -2.1), (1.5, y0, 2.1), (-2.7, y0, 2.1)], closed=True, h=.8, gap=1.5, foot=False); m.lathe((-1.7, y0, .9), "y", [(0, .07), (.7, .07), (.72, .3), (1.0, .34), (1.1, .2), (1.12, 0)], 14, "steel")      # a searchlight
    m.tube([(3.55 + .3 * math.cos(t), f + 1.75 + .3 * math.sin(t), -2.9) for t in np.linspace(0, math.tau, 15)[:-1]], .055, 7, "rubber", closed=True)
    F.rail(m, [(-14.0, FORE, 3.4), (-14.0, FORE, .9)], h=1.0); F.rail(m, [(-14.0, FORE, -.9), (-14.0, FORE, -3.4)], h=1.0)
    for x in (-.7, 3.9): m.box((x - .1, f, -4.32), (x + .1, f + .5, -4.02), .02, "steel"); [m.tube([(x + d, f + .5, -4.2), (x + d, 7.4, -4.35)], .012, 4, "cable") for d in (-.05, .05)]       # the falls of the davits, made fast
    for x, y, z in ((-9.6, f, 2.3), (6.9, f, 1.9)): [m.tube([(x + (.34 - .02 * i) * math.cos(t), y + .04 + .055 * i, z + (.34 - .02 * i) * math.sin(t)) for t in np.linspace(0, math.tau, 15)[:-1]], .032, 5, "cable", closed=True) for i in range(5)]


def lantern_mast(m):
    """The landmark: a tube with rungs, a round gallery, the lantern with its cage, a dome. It leans as she does."""
    x, z = mast(DECK); u = unit((LEAN[0], 1, LEAN[1])); v = unit(np.cross((0, 0, 1), u)); w = np.cross(v, u); m.stack.append((np.array([v, u, w]).T, np.array([x, DECK, z])))
    if np.linalg.det(m.stack[-1][0]) < 0: R, t = m.stack.pop(); R[:, 2] *= -1; m.stack.append((R, t))
    L = lambda pr, n=16, mat="steel": m.lathe((0, 0, 0), "y", pr, n, mat)
    L([(-DECK + FLOOR, .42), (0, .42), (0, .62), (.1, .62), (.22, .44), (4, .43), (4, .47), (4.16, .47), (4.16, .41), (8, .39), (8, .43), (8.16, .43), (8.16, .37), (11.4, .35), (12.3, .72), (12.5, .78)])
    m.lathe((0, 0, 0), "y", [(12.45, .5), (12.5, 1.62), (12.62, 1.62), (12.62, .5)], 20)
    for k in range(10):                                      # brackets and rail posts of the gallery
        a = k * math.tau / 10; c, d = math.cos(a), math.sin(a); m.tube([(c * .4, 11.4, d * .4), (c * 1.5, 12.45, d * 1.5)], .035, 5); m.tube([(c * 1.56, 12.6, d * 1.56), (c * 1.56, 13.6, d * 1.56)], .025, 5, "steel")
    for y in (13.1, 13.6): m.tube([(math.cos(a) * 1.56, y, math.sin(a) * 1.56) for a in np.arange(0, math.tau - .01, math.tau / 20)], .028, 5, "steel", closed=True)
    L([(12.62, 1.08), (13.3, 1.08)], 20, "cast"); L([(13.3, 1.08), (13.3, 1.16), (13.42, 1.16), (13.42, .3)], 20); L([(15.1, .3), (15.1, 1.14), (15.24, 1.24), (15.32, 1.24), (15.6, 1.02), (15.9, .66), (16.1, .3), (16.35, .26), (16.35, .34), (16.6, .3), (16.7, 0)], 20)
    for k in range(12):                                      # the cage of the lantern: crossed bars
        a, b, c = (math.tau * (k + e) / 12 for e in (0, 1, -1))
        for e in (b, c): m.tube([(math.cos(a) * 1.06, 13.42, math.sin(a) * 1.06), (math.cos((a + e) / 2) * 1.08, 14.26, math.sin((a + e) / 2) * 1.08), (math.cos(e) * 1.06, 15.1, math.sin(e) * 1.06)], .022, 4, "steel")
    m.lathe((0, 0, 0), "y", [(13.4, .3), (13.55, .5), *[(13.6 + .1 * i + d, .5 + .06 * (i % 2) + .10 * math.sin((i + .5) / 13 * math.pi)) for i in range(13) for d in (0, .05)], (14.95, .4), (15.1, .3)], 16, "seal"); m.lathe((0, 0, 0), "y", [(14.14, .67), (14.38, .67)], 16, "lamp")
    m.tube([(0, 16.6, 0), (0, 18.3, 0)], .03, 6, "steel"); m.box((-.45, 17.6, -.012), (.1, 17.95, .012), .004, "steel", skip="")
    for y in np.arange(.5, 11.5, .33): m.tube([(-.41, y, -.18), (-.58, y, -.18), (-.58, y, .18), (-.41, y, .18)], .013, 4, "steel", True)
    m.box((.36, .3, -.36), (.5, 2.1, .36), .05, "steel", skip="w"); m.pop()
    R = lambda y: (lambda p: (p[0], y, p[1]))(mast(y))
    for q in ((-13.2, RAIL, 4.4), (-13.2, RAIL, -4.4), (-5.2, RAIL, 4.5), (-5.2, RAIL, -4.5)): m.tube([R(14.8), q], .02, 5, "cable"); m.tube([np.add(q, (0, -.1, 0)), np.add(q, unit(np.subtract(R(14.8), q)) * .7)], .04, 6, "steel")
    # a light mast on the forecastle with her day mark, a cage ball, half fallen in
    a, b = np.array([-20.6, FORE, 0]), np.array([-21.3, 12.2, .5]); m.tube([a, b], .1, 8, "steel"); c = b + (0, .1, 0); m.lathe((-20.6, FORE, 0), "y", [(0, .25), (.25, .25), (.35, .12)], 10)
    for k in range(6): t = k * math.pi / 6; m.tube([c + np.array([math.cos(t) * math.sin(p), math.cos(p), math.sin(t) * math.sin(p)]) * .85 for p in np.arange(0, math.tau - .01, math.tau / 14)], .02, 4, "steel", closed=True)
    for p in (.8, 1.3, 1.9, 2.4): m.tube([c + np.array([math.cos(t) * math.sin(p), math.cos(p), math.sin(t) * math.sin(p)]) * .85 for t in np.arange(0, math.tau - .01, math.tau / 14)], .018, 4, "steel", closed=True)


def extras(s, m):
    settle(m, s, "sand"); shelters(m, s); sheerlegs(m, *s.legs)
    track(m, [(-4.6, -8), (-6.6, -13), (-3.4, -19), (.6, -23.6)], 0, .8, .06, "sand"); track(m, [(-5.0, -22.6), (-13.6, -29.4), (-20.6, -36), (-22, -39.6)], .75, .13, .025, "sand"); track(m, [(29, 39), (28.6, 30), (29.2, 14), (24, -6), (12, -20), (4.6, -23.4)], 1.7, .26, .03, "sand"); track(m, [(-13, 39), (-11.6, 28), (-14, 18.6), (-22, 11), (-29.6, 9)], .75, .13, .025, "sand")
    scour(m)
    xs = np.r_[np.linspace(-24, -12, 16), np.linspace(-11.3, -6.7, 9)]; g = [[(x, max(drift(x, z), 0) - .012 * (t == 1), z) for t in np.linspace(0, 1, 15) for a in [half(x, 1.5) - .12 if x > -20.3 else -2.6] for z in [a + (18.2 - a) * t]] for x in xs]; patch(m, g, "sand")
    W, E, N, S = 90, -90, 0, 180; shell(m); bow_decks(m); wreck(m); lantern_mast(m); aboard(m); on_deck(m)
    for w in s.steel:
        m.wall(w["axis"], w["at"], w["t"], w["a0"], w["a1"], w["y0"], w["y1"], w["holes"], bay=1.75, rows=(1.5,), mat="cabin", frame="steel", haunch=.2, base=w["y0"])
        if w["name"] == "house":
            for u in np.arange(w["a0"] + .9, w["a1"] - .5, 1.55):
                if any(h[0] - .5 < u < h[1] + .5 for h in w["holes"]): continue
                sg = -1 if w["at"] < 0 else 1; f = w["at"] + sg * (w["t"] / 2 + .005); p = (u, DECK + 1.75, f) if w["axis"] == "x" else (f, DECK + 1.75, u); m.push(*p, {("x", -1): 0, ("x", 1): 180, ("z", -1): 90, ("z", 1): -90}[(w["axis"], sg)]); plated_port(m, .24, .045); m.pop()
    for x, z, h, yaw in ((-6.6, 3.6, 1.25, 30), (-6.0, -3.5, 1.25, -40)):                  # cowl vents on deck
        s_ = math.sin(math.radians(yaw)); c = math.cos(math.radians(yaw)); m.tube([(x, DECK, z), (x, DECK + h, z), (x - s_ * .1, DECK + h + .25, z - c * .1), (x - s_ * .35, DECK + h + .35, z - c * .35)], .13, 10, "steel"); m.tube([(x - s_ * .3, DECK + h + .33, z - c * .3), (x - s_ * .5, DECK + h + .38, z - c * .5)], .26, 12, "steel"); m.tube([(x - s_ * .5, DECK + h + .38, z - c * .5), (x - s_ * .505, DECK + h + .38, z - c * .505)], .23, 12, "seal")
    # the anchor chain, out of the hawse and over the sand
    y = 4.3; z = -(half(-20.3, y) + .02); m.push(-20.3, y, z, 48); m.lathe((0, 0, 0), "z", [(-.14, .2), (-.14, .36), (.0, .42), (.12, .42)], 14, "steel"); m.lathe((0, 0, 0), "z", [(-.05, 0), (-.05, .22)], 12, "seal"); m.pop()
    chain(m, [(-20.4, 4.25, z - .1), (-20.75, 3.9, z - .45), (-20.95, 2, z - .62), (-21.2, .5, z - .8), (-21.9, .07, z - 1.4), (-24, .06, z - 2.4), (-26, .06, z - 1.6), (-28.2, .06, z - 2.8), (-30.2, .08, -6.6), (-30.55, .12, -6.9)])
    chain(m, [(-31.1, .1, -7), (-30.2, .06, -7.8), (-28.4, .06, -9.5), (-29.6, .06, -11), (-32.6, .06, -11.2), (-35.5, .06, -9.8), (-38.4, .06, -10.6), (-41, -.12, -10)]); chain(m, [(-17, FORE + .5, .55), (-18.6, FORE + .08, .55), (-20.2, FORE + .06, .7)])
    # plates that were cut out of her, lying where they fell
    for x, z, w, d, a in ((-4.2, -9.0, 3.6, 2.4, 12), (-1.8, 8.4, 2.2, 2.0, -20), (-18.8, -6.8, 1.6, 2.0, 35), (13.5, 7.8, 2.4, 1.6, 50), (22, -4.5, 2.6, 1.7, 15), (30, -28, 3, 2, 40)): m.push(x, 0, z, a); m.box((-w / 2, -.05, -d / 2), (w / 2, .07, d / 2), .02, "steel"); rivets(m, [(u, .07, v) for u in np.arange(-w / 2 + .1, w / 2, .25) for v in (-d / 2 + .08, d / 2 - .08)], (0, 1, 0), .02); m.pop(); m.heap(x + .8, z + .5, 1.2, .8, .13, 0, "sand", a)
    for sg, x, z0 in ((-1, -4.5, -4.9), (1, -5.2, 4.9)): m.heap(x, z0 - sg * .1, 1.8, .7, .2, 0, "sand")
    x0, x1, z0, z1 = TORN; g = np.random.default_rng(31)
    for a, b, d in (((x0, z0), (x1, z0), (0, 1)), ((x0, z1), (x1, z1), (0, -1)), ((x0, z0), (x0, z1), (1, 0)), ((x1, z0), (x1, z1), (-1, 0))):
        L = math.dist(a, b); u = np.subtract(b, a) / L; k = rough(int(a[0] * 7 + a[1] * 3 + d[0] + 50)); at = lambda s_, t, a=a, u=u, d=d: (a[0] + u[0] * s_ + d[0] * min(t, .10 + .5 * max(t - .1, 0)), FLOOR + .006 - .95 * max(0, t - .06) ** 1.35, a[1] + u[1] * s_ + d[1] * min(t, .10 + .5 * max(t - .1, 0)))
        torn(m, at, lambda s_, t, k=k, L=L: np.minimum(.30 + .26 * k(s_, 0 * t) - t, 9), 0, L, -.02, .8, lambda s_, t: (s_ / 4, t / 4), .11, .03, .05, int(L * 10 + a[0]), "steel", "steel", 0, (0, 1, 0))
    for x in np.arange(x0 + .5, x1, .75):                    # floors of the double bottom, ends in the air
        for z, sg in ((z0, 1), (z1, -1)): l = g.uniform(.05, .30); m.box((x - .02, .03, min(z, z + sg * l)), (x + .02, FLOOR - .02, max(z, z + sg * l)), 0, "steel", skip="")
    # aboard: chain and coils on the hold's floor, pipes under the decks
    chain(m, [(-10.6 + .8 * math.cos(a) * (1 - a / 60), FLOOR + .05 + .006 * a, -1.0 + .6 * math.sin(a) * (1 - a / 60)) for a in np.arange(0, 21, .35)], .34, .035)
    for x, z in ((-.6, 1.9), (-8.6, 1.7)): [m.tube([(x + math.cos(a) * (.42 - .03 * i), FLOOR + .05 + .08 * i, z + math.sin(a) * (.42 - .03 * i)) for a in np.arange(0, math.tau - .01, math.tau / 16)], .045, 6, "cable", closed=True) for i in range(3)]
    for z, q in ((-3.2, .07), (-2.95, .045), (3.5, .06)): m.tube([(-12.9, 3.24, z), (WELL[0] - .3 if z > 0 else BREAK + .5, 3.24, z)], q, 8, "steel")
    for z in (-2.35, 2.35): D.conduit(m, [(-4.3, DECK + 2.7, z), (5.8, DECK + 2.7, z)], .035)
    D.junction(m, -4.38, DECK + 1.5, .4, -90); D.junction(m, 5.88, DECK + 1.5, -1.9, 90); D.junction(m, 2.5, FLOOR + 1.4, .4, 90); D.junction(m, 2.5, FLOOR + 1.4, -.6, 90, .4, .5)
    # the shed: pipes, a box
    m_ = [w for w in s.walls if w["name"] == "shed_wall"]; [D.coping(m, w, .08, .3) for w in m_]
    D.conduit(m, [(13.25, 2.7, 25.7), (24.75, 2.7, 25.7)], .04); D.junction(m, 20.4, 1.5, 17.3, 0); D.conduit(m, [(20.4, 1.85, 17.25), (20.4, 3.1, 17.25)], .03); D.junction(m, 24.78, 1.6, 23.4, 90)
    for sg, z in ((-1, -3.9), (1, 3.8)): m.heap(-4.6 if sg < 0 else -5.2, z, 1.7, 1.1, .12, FLOOR, "sand")
    for x, z, rx, rz, a in ((-13, -22, 11, 6, 10), (28, -10, 5, 3, -20), (-30, 5, 8, 5, 30), (0, 21, 9, 4, 0), (36, 24, 6, 8, 0), (-2, -34, 12, 4, 4)): m.heap(x, z, rx, rz, .05, 0, "silt", a, sides=28)
    # what the shed is for: tins, coils and shackles on the rack, tools on its walls
    g = np.random.default_rng(77)
    for y in (.42, .92, 1.42, 1.92):
        x = 17.25
        while x < 20.7:
            k = g.uniform(); z = 24.6 + g.uniform(-.1, .1); w = .36
            if k < .28: w = g.uniform(.34, .6); m.box((x, y, z - .2), (x + w, y + g.uniform(.18, .34), z + .2), .015, "cabin" if g.uniform() < .5 else "steel", base=y - g.choice((.1, 1.4)))
            elif k < .55: m.lathe((x + .15, y, z), "y", [(0, .13), (.02, .145), (.15, .145), (.17, .13), (.30, .13), (.32, .145), (.335, .145), (.34, 0)], 14, "steel")
            elif k < .82: w = .5; [m.tube([(x + .25 + math.cos(t) * (.22 - .015 * i), y + .04 + .07 * i, z + math.sin(t) * (.22 - .015 * i)) for t in np.arange(0, math.tau - .01, math.tau / 14)], .036, 5, "cable", closed=True) for i in range(int(g.integers(2, 5)))]
            x += w + g.uniform(.04, .35)
        m.box((17.05, y - .015, 24.2), (20.95, y, 25.0), .005, "steel", skip="")
    F.hooks(m, 15.6, 1.85, 17.7, S, 1.8, 9, 41); F.shelf(m, 24.8, 1.75, 20.6, W, 1.8, .16, 2, seed=42); F.hooks(m, 19.6, 1.8, 17.7, S, 1.0, 6, 43); F.shelf(m, 13.2, 1.6, 24.7, E, 1.2, .16, 2, seed=44); F.hooks(m, 24.8, 1.8, 18.6, W, 1.0, 6, 45); F.leak(m, 22.6, 3.1, 25.8, N, 2.4, .5); F.leak(m, 13.2, 3.1, 19.2, E, 2.4, .5)
    # the chain that the locker is named after: out of its pipe in the deck, down on its heap
    chain(m, [(-17.5, DECK - .3, 1.55), (-17.5, 1.0, 1.62), (-17.45, .62, 1.6)], .30, .032); m.lathe((-17.5, DECK - .3, 1.55), "y", [(-.26, .15), (-.26, .20), (0, .24)], 14, "steel")
    for i in range(4): R = .62 - .13 * i; chain(m, [(-17.45 + R * math.cos(t) * g.uniform(.86, 1.1), FLOOR + .05 + .085 * i + g.uniform(0, .02), 1.6 + R * .8 * math.sin(t) * g.uniform(.86, 1.1)) for t in np.arange(0, math.tau + .3, .42)], .30, .032)
    # a hatch before the mast, battened down, and a line somebody meant to coil
    x0, x1, z0, z1 = -11.6, -9.6, -1.0, 1.0; f = DECK; m.box((x0, f - .02, z0), (x1, f + .13, z1), .03, "steel"); m.box((x0 + .1, f + .1, z0 + .1), (x1 - .1, f + .15, z1 - .1), .02, "cabin", base=f - .5)
    for z in (-.55, 0, .55): m.box((x0 - .02, f + .145, z - .04), (x1 + .02, f + .165, z + .04), .008, "steel", skip="")
    for x in (x0 + .25, (x0 + x1) / 2, x1 - .25):
        for z, sg in ((z0, -1), (z1, 1)): m.box((x - .05, f, z + sg * .015 - .03), (x + .05, f + .11, z + sg * .015 + .03), .01, "steel", near=True)
    for sg in (-1, 1): m.tube([(-10.6 + sg * .7 + .07 * math.cos(t), f + .17 + .02 * math.sin(t), .27 + .07 * math.sin(t)) for t in np.linspace(0, math.tau, 10)[:-1]], .014, 5, "steel", True, closed=True)
    t = np.linspace(0, 1, 60); m.tube([(-13.0 + 3.6 * q + .35 * math.sin(9 * q), f + .035, 2.7 + .5 * math.sin(6 * q + 1) + .2 * math.sin(15 * q)) for q in t], .022, 5, "cable")
    # drifts, walked over
    for x, z, rx, rz, h, a in ((-6, -5.6, 9, 1.4, .24, 0), (-21.6, -3.6, 4, 2.2, .3, 40), (22.4, 1.6, 3.4, 2, .3, 0), (16.6, 3.8, 3, 1.6, .28, 10), (-30, -31, 9, 3, .3, 15), (10, -30, 7, 2.6, .28, -10), (33, -32, 6, 4, .3, 20), (-36, 32, 6, 4, .3, 0), (12, 32, 7, 2.4, .26, 12), (36, 14, 4, 5, .28, 0), (30, 35, 6, 2.5, .3, 0), (-38, -14, 3, 6, .3, 10),
                              (-18, 31, 5, 2, .24, 0), (12.0, 22, 1.2, 4, .22, 0), (19, 27.2, 6, 1.4, .24, 0), (-9, -28.4, 5, 1.6, .25, 0), (-27.6, -13, 1.2, 4, .24, 0), (17, -21.8, 4, 1.0, .22, 0), (-15.6, 25.8, 4, 1.1, .24, 0), (21, 9, 6, 3, .2, 30), (-26, 7, 5, 3, .26, 0)): m.heap(x, z, rx, rz, h, 0, "sand", a)
    for x0, z0, x1, z1, o in ((-13, -4.8, -7, -4.8, (0, -1)), (-2.4, -4.72, 8.6, -4.72, (0, -1)), (-3.8, 4.72, 8.6, 4.72, (0, 1)), (-20.6, -2.2, -13, -4.6, (-.4, -1))): m.weed((x0, z0), (x1, z1), o, 0, .55, 3)
    fewer(m)


FOLD = {("sand", True): ("sand", False), ("silt", True): ("silt", False), ("cast", True): ("cast", False), ("cast_low", True): ("cast_low", False), ("drift", True): ("drift", False), ("top", False): ("cast", False), ("hull", True): ("hull", False), ("bits", False): ("bits", True),
        ("rubber", False): ("seal", False), ("rubber", True): ("seal", False), ("seal", True): ("seal", False), ("cable", True): ("cable", False), ("cabin", True): ("cabin", False), ("lamp", True): ("lamp", False)}
def fewer(m):
    """Every material, near or not, is a draw call for each piece of the map in every pass: small shares go with their next of kin."""
    m.grow()
    for key in [k for k in m.parts if k[2:] in FOLD]:
        P, N, U, I = m.parts.pop(key); to = key[:2] + FOLD[key[2:]]; o = m.counts[to]; p, n, u, i = m.parts[to]; p += P; n += N; u += U; i += [q + o for q in I]; m.counts[to] += m.counts.pop(key)
