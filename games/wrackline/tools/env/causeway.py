"""Causeway: the way home. A sea wall with two gate towers and a tide gate hung between them, a toll house whose roof spans
the road, a refuge on legs for whom the sea caught, and the sleds that never got back. Ground +5 m.

The shapes at the top (loft, slabs, stairs, pipes) are also used by pumphouse.py and ponds.py."""
import math
import numpy as np
from place import Site
from kit import unit
import dress as D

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
    """Cast slabs laid along a line, each a little out of true, some gone. No more than 0.13 m high."""
    r = np.random.default_rng(seed)
    for a, b in zip(pts, pts[1:]):
        a, b = np.asarray(a, float), np.asarray(b, float); L = np.linalg.norm(b - a); t = (b - a) / L; n = max(1, int(L / (l + .12))); yaw = math.degrees(math.atan2(t[0], t[1]))
        for i in range(n):
            for j in range(across):
                p = a + t * (i + .5) * L / n + np.array([t[1], -t[0]]) * ((j - (across - 1) / 2) * (w + .1) + r.uniform(-.05, .05)); jit = r.uniform(-1.8, 1.8); up = r.uniform(.06, .13); go = r.uniform() < keep
                if go and not any(c[0] < p[0] < c[1] and c[2] < p[1] < c[3] for c in clear): s.turn("road_slab", "ground", p[0], p[1], w, l, .3, yaw + jit, up - .3)


@D.look("road_slab")
def road_slab(m, lo, hi, q):
    m.box(lo, hi, .05, "floor", style="clean")
    for x in (lo[0] + .5, hi[0] - .5):
        for z in (lo[2] + .6, hi[2] - .6): m.box((x - .09, hi[1] - .002, z - .05), (x + .09, hi[1] + .004, z + .05), .002, "seal", near=True)


@D.look("breaker")
def breaker(m, lo, hi, q):
    """A cube of concrete against the waves, corners cut."""
    m.box(lo, hi, .38); c = (lo + hi) / 2; m.tube([(c[0] - .16, hi[1] - .02, c[2]), (c[0] - .12, hi[1] + .1, c[2]), (c[0] + .12, hi[1] + .1, c[2]), (c[0] + .16, hi[1] - .02, c[2])], .025, 6, "steel", True)
    D.fringe(m, lo + (.3, 0, .3), hi - (.3, 0, .3), .35, 2)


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


# --- The layout ---------------------------------------------------------------------------------------------------------
def sled(s, x, z, along, loads=(), n=8):
    """A hauler's sled, its deck at 1.2 m: safe from wheels. loads: (where along it, length) of the sealed boxes on it."""
    w, d = (3, n) if along == "z" else (n, 3); s.at("sled", "hull", x, z, w, d, 1.2, along=along)
    for a, l in loads: s.at("cargo", "hull", x + (a if along == "x" else 0), z + (a if along == "z" else 0), 2.5 if along == "z" else l, l if along == "z" else 2.5, 2.7, 1.2, along=along)


def layout():
    s = Site("causeway", "Causeway", 5, -60, 60, -30, 30)
    # --- A drain along the wall, 1.6 m down, under the road through a duct, and a sump beside the toll house ---
    s.cut(-60, -7, -10, -7, -1.6); s.cut(7, 60, -10, -7, -1.6); s.cut(-7, 7, -9.3, -7.7, -1.6, True)
    s.cut(21, 27.6, -7, -1, -2.0)
    s.ramp("ramp", -60, -53, -10, -7, 0, -1.6, "x", base=-2); s.ramp("ramp", 53, 60, -10, -7, -1.6, 0, "x", base=-2)
    for x, z in ((-11, -9.4), (11, -9.4), (-34, -7.6), (46, -7.6)): s.at("step", "concrete", x, z, 2, 1.2, .8, -1.6)
    s.at("step", "concrete", 21.6, -4, 1.2, 2, 1.0, -2.0)
    s.box("sump_roof", "roof", 20.6, 28, -5.4, -.6, 0, .3)
    for x0, x1 in ((-41, -36.5), (-24, -21), (31, 35.5), (47.8, 50.2)): s.box("slab", "concrete", x0, x1, -10.2, -6.8, -.3, 0)
    s.surface(-60, 60, -30, -10, "floor"); s.surface(-60, 60, -7, 30, "silt"); s.surface(-9, 21, -7, 12, "floor"); s.surface(-60, 60, -30, -22.4, "silt"); s.surface(-9, 9, -30, -10, "floor")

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
    s.high(1.2, 3, "z", 4); s.at("toll_desk", "concrete", 11.3, -.6, 3, .8, 1.2)

    # --- The refuge: a room on legs, 3.6 m up ---
    for x in (-32.6, -27.4):
        for z in (5.6, 11.4): s.at("walkway_post", "concrete", x, z, 1.1, 1.1, 3.1)
    s.box("refuge_deck", "roof", -33.6, -26.4, 4.6, 12.4, 3.1, 3.6)
    s.wall("refuge_wall", -33.2, -26.8, 5.2, 5.2, 2.8, [(-29, 1.2, 2.2)], t=.4, y=3.6, foot=-6); s.wall("refuge_wall", -33.2, -26.8, 11.8, 11.8, 2.8, [(-31, 1.2, 2.2)], t=.4, y=3.6, foot=-6)
    s.wall("refuge_wall", -33, -33, 5.4, 11.6, 2.8, t=.4, y=3.6, foot=-6); s.wall("refuge_wall", -27, -27, 5.4, 11.6, 2.8, t=.4, y=3.6, foot=-6)
    s.box("refuge_roof", "roof", -33.8, -26.2, 4.4, 12.6, 6.4, 6.9)
    s.at("step", "concrete", -29, 3.6, 2, 2, 2.4); s.at("step", "concrete", -26.9, 3.6, 2.2, 2, 1.2); s.at("step", "concrete", -31, 13.4, 2, 2, 2.4); s.at("step", "concrete", -33.1, 13.4, 2.2, 2, 1.2)
    s.at("tide_staff", "concrete", -11.6, 11.6, 1.8, 1.8, 11)

    # --- What broke down on the road ---
    sled(s, 4.4, 17.5, "z", [(-2.3, 3), (1.6, 3.2)]); s.at("tug", "hull", 4.4, 24.6, 3, 4.6, 2.6, along="z")
    sled(s, -20.4, 19.4, "z", [(2.3, 3)]); sled(s, -46, 15.6, "x", [(-1.6, 4.4)]); sled(s, 33, 9.6, "x", [(2.2, 3)]); sled(s, 49, 15, "z", [(-2.2, 3), (2.0, 3.6)]); s.at("tug", "hull", 41.6, 9.6, 4.6, 3, 2.6, along="x")
    # --- Cover ---
    s.low(-3.6, -12.6, "x"); s.low(4.6, 11.6, "x"); s.high(-12.5, -3.4, "x", 4); s.low(-16, 6, "z"); s.high(-22, -3, "z"); s.low(-38.6, 2, "x"); s.high(-50, 1, "z", 4); s.canopy(-53, 7, 5, 5); s.canopy(43, 21, 5, 5)
    s.high(-9, 25, "x", 4); s.low(-30, 23, "x"); s.high(-38, 24, "x", 4); s.low(-54, 22, "z"); s.low(-25.4, -13.6, "x"); s.high(-52, -14, "z"); s.low(20, -13.4, "x"); s.high(51, -14.6, "x", 4)
    s.canopy(16.6, 20, 6, 5); s.low(12.4, 26, "x"); s.high(27, 14.6, "z", 4); s.low(25, 4, "z"); s.high(38, 1.4, "x", 4); s.low(46.5, 3, "x"); s.high(56, 3, "z", 4); s.high(30, 25, "x", 4); s.low(56, 22, "z")
    for x, z, a in ((-57.4, 27, 20), (-54.6, 28, 50), (-50.8, 27, 5), (-47.6, 28, 33), (-44.8, 26.6, 70), (-41.6, 28, 12), (-37.6, 28, 55), (-34.6, 28.2, 25), (-57.6, -12.4, 30), (-55, -12.2, 65), (45, 28, 40), (42, 27, 10), (39, 28.2, 62), (35.4, 28, 28), (31.8, 28.4, 75), (27.6, 28, 8), (24.8, 28.2, 48), (57.6, -13, 18), (57.8, -16, 60), (37.4, -23.9, 35), (49.6, -24, 10), (52.4, -23.9, 50)):
        s.turn("breaker", "concrete", x, z, 1.8, 1.8, 1.8, a)
    keep = [(-60, 60, -10.4, -6.6), (20.4, 28.2, -7, 0), (2.8, 9.4, -25, -17), (-9.4, -2.8, -25, -17), (8, 20, -2, 8)]
    road(s, [(0, -29.6), (0, 11)], clear=[k for k in keep[1:]] + [(-60, -7.2, -10.4, -6.6), (7.2, 60, -10.4, -6.6)]); road(s, [(-1.5, 11.5), (-20, 30)], seed=4); road(s, [(3.4, 11.8), (16.8, 30)], seed=5, clear=[(13, 21, 17, 23)]); road(s, [(21.6, 9.6), (30, 17), (55, 29.8)], seed=6, across=1, keep=.95)

    # --- Loot, machines, the way out ---
    s.loot("loot_case", 4.4, -21, yaw=E, label="tools"); s.loot("loot_case", -42.5, -17.6, yaw=S, label="any"); s.loot("loot_case", 32.4, -17.6, yaw=S, label="any"); s.loot("loot_crate", 36, -16.8, yaw=W, label="copper cable")
    s.loot("loot_cabinet", 9.0, 6.6, yaw=E, label="ammunition"); s.loot("loot_case", 13.2, 6.9, yaw=N, label="any"); s.loot("loot_cabinet", 16, 7.2, yaw=N, tier=2, label="tools"); s.loot("loot_case", 19, -.9, yaw=W, tier=2, label="ledger, tools")
    s.loot("loot_case", -32.2, 7.4, 3.6, yaw=E, tier=2, label="medicine"); s.loot("loot_cabinet", -28, 11.3, 3.6, yaw=N, label="medicine")
    s.loot("loot_case", 26.6, -1.8, -2.0, yaw=N, tier=3, label="sump"); s.loot("loot_case", 24.4, -1.8, -2.0, yaw=N, tier=2, label="sump"); s.loot("loot_case", -38.8, -7.6, -1.6, yaw=N, tier=2, label="washed in")
    s.loot("loot_case", -20.4, 17.4, 1.2, yaw=N, label="cargo"); s.loot("loot_case", 31, 9.6, 1.2, yaw=W, label="cargo")
    s.thing("bodkin_round", 17, 3.4, count=24); s.thing("bandage", -30, 8, 3.6, 2); s.thing("halyard_round", 6.4, -19, count=30); s.thing("tinned_food", -43.4, 15.6, 1.2); s.thing("stim", 23.6, -3, -2.0)
    s.post("causeway picker 1", "Picker", -38, 19.6, yaw=E, route=[(-25, 25.4), (-24, 15), (-37, 16.2)])
    s.post("causeway picker 2", "Picker", 42.6, 20, yaw=W, route=[(24, 20), (23.6, 11.6), (30, 6), (43, 5.8)])
    s.post("causeway lark", "Lark", 34, 16, 11, yaw=S)
    s.exit("Gate", "Causeway gate", 0, -21, yaw=S, board=(0, 0, -19.2)); s.start = dict(at=[2.4, .15, -14.2], yaw=180)

    # --- Rooms and lamps ---
    s.room("Gate tower", 3.7, 8.5, -24.2, -17.8, 0, 3.4); s.room("Toll room", 8.3, 14.1, -1.7, 7.7, 0, 4.5); s.room("Strong room", 14.7, 19.7, -1.7, 7.7, 0, 4.5); s.room("Refuge", -32.8, -27.2, 5.4, 11.6, 3.6, 6.4); s.room("Duct", -7, 7, -9.3, -7.7, -1.6, -.3); s.room("Sump", 21, 27.6, -5.4, -1, -2, 0)
    s.lamp(6.1, 3.24, -21, 6, 9); s.lamp(11.2, 4.34, 3, 9, 11); s.lamp(17.2, 4.34, 3, 8, 11); s.lamp(-3, 4.34, 3, 6, 12); s.lamp(4.6, 4.34, 3, 6, 12); s.lamp(-30, 6.24, 8.5, 4, 8); s.lamp(-42.5, 2.8, -16.5, 4, 9); s.lamp(32.5, 2.8, -16.5, 4, 9); s.lamp(16.6, 2.8, 20, 3, 7)
    for x, y, z, w in ((-3.6, 3.1, -16.9, S), (6.1 + 1.4, 3.1, -16.9, S), (-16.6, 3.4, -19.94, S), (23.4, 3.4, -19.94, S), (20.4, 3, 6.6, E), (11 + 1.4, 3, 8.4, S), (27.5, -.5, -3.4, W), (-30, 2.7, 6.2, S)): s.lamp(x, y, z, 3, 8, down=False, mount="wall", yaw=w)

    # --- For check.py ---
    s.routes = [("open", "Quick and open", [(0, 29), (-1.5, 12), (-2, 3), (0, -9), (0, -19), (0, -29)]),
                ("covered", "Covered and slow", [(22, 29), (17, 20), (11, 10), (11, 3), (6, 2.6), (5, -6), (6.1, -16), (6.1, -21), (6.1, -28)]),
                ("low", "Low water only", [(-59, -8.5, -.2), (-30, -8.5, -1.6), (-9, -8.2, -1.6), (0, -8.5, -1.6), (9, -8.2, -1.6), (24, -8.5, -1.6), (24, -3, -2), (24, -8.5, -1.6), (12, -8, -1.6), (8, -14), (0, -19)])]
    s.zones = [("Forecourt", -36, 36, -17, -10.5), ("Road", -14, 24, -6, 29), ("West flats", -59, -14, -6, 29), ("East flats", 24, 59, 0, 29), ("Toll house", 8.4, 19.6, -1.6, 7.6)]
    s.upper = [("Refuge", -32.7, -27.3, 5.5, 11.5, 5.1)]
    s.shot("home", (-3.4, 1.8, 27), (.4, 4.6, -20), 60, 18); s.shot("gate", (-6.5, 1.8, -5.4), (1.4, 5.6, -21), 72, 9); s.shot("wall", (-35.4, 1.8, -11.4), (-8, 3.8, -21), 66, 9); s.shot("refuge", (-18, 1.8, 3), (-34, 3.4, 11), 65, 9)
    s.shot("drain", (31, -.2, -8.6), (18, -.8, -6.6), 70, 9); s.shot("toll", (12.2, 1.7, 7), (6, 1.6, -1.6), 75, 9); s.shot("east", (57, 1.8, 24), (26, 2.6, -8), 62, 9); s.shot("over", (-46, 26, 44), (0, 1, -6), 55, 9)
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
        for y in (5.4, 6.3, 7.2): m.box((c - .75, y, z - .02), (c + .75, y + .42, z + .02), .004, "seal"); m.box((c - .85, y + .42, min(z, z + sd * .1)), (c + .85, y + .54, max(z, z + sd * .1)), .03, style="clean")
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
    al = q["along"]; L, c = (hi[2] - lo[2] if al == "z" else hi[0] - lo[0]), (lo + hi) / 2; m.push(c[0], lo[1], c[2], 0 if al == "z" else 90); H = hi[1] - lo[1]; w, e = 1.5, L / 2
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
    m.heap(.4, -e + .9, 1.7, 1.3, .22, 0, "silt"); m.pop(); D.fringe(m, lo, hi, .4, 2.5)


@D.look("cargo")
def cargo(m, lo, hi, q):
    """A sealed box as the haulers used them: a rounded shell, bands, a lid with bolts."""
    al = q["along"]; L, c = (hi[2] - lo[2] if al == "z" else hi[0] - lo[0]), (lo + hi) / 2; m.push(c[0], lo[1], c[2], 0 if al == "z" else 90); H = hi[1] - lo[1]; w, e = 1.25, L / 2; k = .34
    o = [(-w + k, 0), (w - k, 0), (w, k), (w, H - k), (w - k, H), (-w + k, H), (-w, H - k), (-w, k)]; f = lambda d: [(x - math.copysign(d, x), y + (d if y < H / 2 else -d)) for x, y in o]
    m.prism(f(.06), "z", -e + .05, e - .05, "hull", base=-3)
    for z0, z1 in ((-e, -e + .28), (-.16, .16), (e - .28, e)): m.prism(f(0), "z", z0, z1, "hull", base=-3)
    for sg in (-1, 1):
        m.box((-w + .45, .42, sg * e - .05), (w - .45, H - .42, sg * e + .05), .08, "hull", skip="", base=-3); m.lathe((0, H / 2, sg * (e + .03)), "z", [(-.05, .0), (-.05, .3), (.05, .3), (.05, .22), (.02, .2), (.02, 0)] if sg > 0 else [(-.02, 0), (-.02, .2), (-.05, .22), (-.05, .3), (.05, .3), (.05, 0)], 14)
        for z in (-e * .5, e * .5):
            m.box((sg * w - .075, .5, z - .42), (sg * w + .0 if sg > 0 else sg * w + .075, H - .5, z + .42), .03, "steel", skip="") if e > 1.4 else None
    for z in (-e + .14, e - .14): m.tube([(-w - .02, 0, z), (-w - .02, H - k, z), (-w + k, H + .02, z), (w - k, H + .02, z), (w + .02, H - k, z), (w + .02, 0, z)], .03, 5, "steel")
    m.pop()


@D.look("tug")
def tug(m, lo, hi, q):
    """What pulled the sleds: two tracks, a sealed wedge between. Dead for years."""
    al = q["along"]; L, c = (hi[2] - lo[2] if al == "z" else hi[0] - lo[0]), (lo + hi) / 2; m.push(c[0], lo[1], c[2], 0 if al == "z" else 90); H = hi[1] - lo[1]; w, e = 1.5, L / 2
    for sg in (-1, 1):
        a, b = sorted((sg * w, sg * (w - .62))); m.prism([(-e + .45, 0), (e - .45, 0), (e, .5), (e, .8), (e - .35, 1.2), (-e + .35, 1.2), (-e, .8), (-e, .5)], "x", a, b, "rubber")
        for z in np.arange(-e + .5, e - .45, .3): m.box((a - .02, -.0, z - .06), (b + .02, .05, z + .06), .01, "rubber", near=True); m.box((a - .02, 1.17, z - .06), (b + .02, 1.24, z + .06), .01, "rubber", near=True)
        for z in np.linspace(-e + .7, e - .7, 4): m.lathe((sg * w, .55, z), "x", [(-.06, 0), (-.06, .36), (.03, .36), (.03, .1), (.06, .1), (.06, 0)], 14)
        m.box((sg * w - .32, 1.28, -e + .3), (sg * w + .02 if sg > 0 else sg * w + .32, 1.42, e - .2), .04, "hull", base=-3) if sg > 0 else m.box((-w - .02, 1.28, -e + .3), (-w + .32, 1.42, e - .2), .04, "hull", base=-3)
    m.prism([(-e + .1, .5), (e - .5, .5), (e - .05, 1.0), (e - .7, 1.8), (e - 1.5, H), (-e + .9, H), (-e + .1, 1.7)], "x", -.92, .92, "hull", base=-3)
    m.prism([(-e + .5, 1.35), (e - .9, 1.35), (e - 1.5, 2.05), (-e + .7, 2.05)], "x", -1.35, 1.35, "hull", base=-3)
    m.box((-.55, H - .02, -.9), (.55, H + .06, .2), .05, "steel"); m.box((-.5, 1.1, -e + .02), (.5, 1.6, -e + .14), .03, "steel", skip="")
    for k in range(4): m.box((-.8, 1.5 + k * .1, -e + .06), (.8, 1.54 + k * .1, -e + .13), .008, "seal", near=True)
    m.pop(); D.fringe(m, lo, hi, .4, 2.5); m.heap(c[0], c[2], (hi[0] - lo[0]) * .72, (hi[2] - lo[2]) * .66, .2, 0, "silt")


def extras(s, m):
    for w in s.walls:
        if w["name"] == "toll_wall" and w["at"] != 14.4: D.pilasters(m, w, 6.0, .12, .8, (1,) if w["at"] in (20, 8) and w["axis"] == ("z" if w["at"] == 20 else "x") else (-1,), 2.4)
    # the toll house: a beam along the rim, cowls and a rail for the lamps on top
    for z in (-1.2, 7.2): m.prism([(-6.7, 4.5), (8, 4.5), (8, 3.9), (-6.7, 3.9)], "z", z - .4, z + .4, style="clean")
    cowl(m, 12, 1, 5.2); cowl(m, 17, 5, 5.2); cowl(m, -30, 9.6, 6.9, .7, 1.3)
    m.heap(3, 5, 5, 2.4, .1, 5.2, "silt", 10)
    D.junction(m, -5.29, 1.5, -1.2, E, .4, .6)
    for x, y, z, yaw in ((20.3, 1.5, 2.6, E), (9.6, 1.5, -2.3, N), (13.4, 1.5, 8.3, S), (-5.0, 1.5, -17, S), (8.3, 1.5, -17, S), (14.1, 1.5, 4, W)): D.junction(m, x, y, z, yaw)
    for k, y in enumerate((3.3, 3.45)): D.conduit(m, [(-59, y, -19.94), (-48.6, y, -19.94)], .04); D.conduit(m, [(-36.4, y, -19.94), (-9.4, y, -19.94)], .04); D.conduit(m, [(9.4, y, -19.94), (26.4, y, -19.94)], .04)
    for x, z in ((8.4, 7.6), (14.8, -1.6), (19.6, 7.6)): D.conduit(m, [(x, 4.45, z), (x, .2, z)], .05, 2)
    D.conduit(m, [(-9.36, 11, -18.4), (-9.36, .2, -18.4)], .07, 3); D.conduit(m, [(9.36, 11, -23.4), (9.36, .2, -23.4)], .07, 3)
    # gratings where the drain takes the road's water, flaps in the wall
    for x in (-50, -26, -17.4, 16.8, 54):
        m.lathe((x, 2.2, -19.98), "z", [(-.02, 0), (-.02, .52), (.06, .52), (.06, .4), (.1, .36), (.1, 0)], 18)
    for x in (-46, -29, -16, 16, 29, 40): m.heap(x, -9.6, 3.4, .5, .18, -1.6, "silt")
    for x, z, rx, rz, h, a in ((-19, -17, 5, 1.8, .25, 0), (-54, -17.4, 4, 1.8, .3, 0), (17, -17.6, 3, 1.6, .22, 0), (54, -17.8, 5, 1.6, .3, 0), (-42, -16, 4, 2, .2, 0), (33, -18, 3.6, 1.4, .25, 0), (-5.6, 3, 1.2, 5, .16, 0), (6.6, 4, 1.1, 4, .14, 0), (-36, 27, 9, 2.4, .35, 0), (-50, 25, 8, 3, .35, 10), (34, 27, 10, 2.4, .35, 0), (50, 25, 7, 3, .3, -10), (-30, 8.6, 5, 4, .22, 0), (20.8, 12, 2, 4, .2, 0), (14, -3.6, 4, 1, .18, 0), (43, -23.6, 5, 1.4, .4, 0), (-28, -24, 9, 1.4, .35, 0), (24, -24, 9, 1.4, .35, 0), (-9, 15, 5, 2, .15, 40), (12, 14, 4, 2, .15, -50), (-15, 26, 3, 5, .2, 0), (46, 11, 6, 2, .2, 0), (-24, 1, 6, 2.4, .2, 0), (-52, 8, 5, 4, .3, 0), (55, 10, 3, 5, .28, 0)):
        m.heap(x, z, rx, rz, h, 0, "silt" if abs(x) < 34 or z < 20 else "sand", a)
    m.rubble(43.6, -15.6, 5, 60); m.rubble(43.6, -23.8, 3.4, 26); m.rubble(24, 0, 2.4, 14)
    for x, z, rx, rz, a in ((-46, 22, 12, 6, 8), (-22, 25, 7, 4, -20), (-50, 4, 7, 6, 0), (44, 25, 13, 4, 4), (55, 16, 4, 9, 0), (30, 20, 8, 4, 25), (2, 27, 6, 3, 0)): m.heap(x, z, rx, rz, .16, 0, "sand", a, 24, 5)
    litter(s, m, -59, 59, -6, 29, 190); litter(s, m, -59, 59, -18.5, -11, 30)
