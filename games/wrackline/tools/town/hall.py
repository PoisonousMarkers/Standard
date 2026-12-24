"""The ferry's car deck itself, and what lies outside its bow."""
from parts import *  # noqa: F403


def ship(t):
    m = t.m
    for z in np.arange(BOW, STERN, 4.0):                              # in pieces, so that lights reach each of them well
        z1 = min(z + 4, STERN)
        for x in (-9, -4.5, 0, 4.5): m.face([(x, 0, z), (x, 0, z1), (x + 4.5, 0, z1), (x + 4.5, 0, z)], (0, 1, 0), "deck")
        for k in (-1, 1):
            for y0, y1, mat in ((0, 1.36, "hull_green"), (1.36, HIGH, "hull_in")): m.face([(k * HALF, y0, z), (k * HALF, y0, z1), (k * HALF, y1, z1), (k * HALF, y1, z)], (-k, 0, 0), mat)
            m.face([(0, HIGH, z), (0, HIGH, z1), (k * HALF, HIGH, z1), (k * HALF, HIGH, z)], (0, -1, 0), "hull_in")
    t.solid((-HALF - .5, -1, BOW), (HALF + .5, 0, STERN + .5))
    for k in (-1, 1): t.solid((k * HALF, 0, BOW), (k * (HALF + .5), HIGH, STERN))
    t.solid((-HALF, 0, STERN), (HALF, HIGH, STERN + .5)); t.solid((-HALF, HIGH, BOW), (HALF, HIGH + .5, STERN))
    frames = np.arange(BOW + FRAME, STERN - .5, FRAME)
    for i, z in enumerate(frames):
        for k in (-1, 1):
            m.box((k * HALF, 0, z - .012), (k * (HALF - .15), HIGH, z + .012), .004, "graphite"); m.box((k * (HALF - .15), 0, z - .08), (k * (HALF - .165), HIGH - .3, z + .08), .004, "graphite")
            m.prism([(k * (HALF - .2), HIGH - .3), (k * (HALF - 1.1), HIGH - .3), (k * (HALF - .2), HIGH - 1.2)], "z", z - .01, z + .01, "graphite")
        m.box((-HALF, HIGH - .3, z - .012), (HALF, HIGH, z + .012), .004, "hull_in", skip="t"); m.box((-HALF, HIGH - .315, z - .07), (HALF, HIGH - .3, z + .07), .004, "graphite")
    for k, zs in POSTS.items():                                       # posts that carry the deck above, in a sleeve of shell
        for z in zs:
            x = k * AISLE; m.bar((x - .09, 0, z - .09), (x + .09, HIGH - .3, z + .09)); m.box((x - .19, 0, z - .19), (x + .19, .06, z + .19), .02, "graphite"); m.box((x - .19, HIGH - .38, z - .19), (x + .19, HIGH - .3, z + .19), .02, "graphite")
            m.box((x - .125, .12, z - .125), (x + .125, 1.25, z + .125), .045, "shell_green", skip=""); m.box((x - .125, 1.27, z - .125), (x + .125, 2.95, z + .125), .045, "shell", skip="")
            for d in (-1, 1): m.strip((x, 1.55, z + d * .122), (x, 2.7, z + d * .122), "s" if d > 0 else "n", .018)
            t.solid((x - .1, 0, z - .1), (x + .1, 3, z + .1))
            c = x - k * .27; m.box((c - .12, 3.02, z - .34), (c + .12, 3.20, z + .34), .05, "shell", skip=""); m.box((c - .09, 3.19, z - .30), (c + .09, 3.205, z + .30), .002, "soil"); m.bar((min(c, x), 3.08, z - .04), (max(c, x), 3.14, z + .04)); plant(m, c, 3.20, z, .09, 26, .42, .5, .26)      # green over everybody's head
    # Plates over the ship's sides, up to the height of a hand, and a rail above them
    for i, z in enumerate(np.arange(BOW, STERN - .1, FRAME / 2)):
        for k, f in ((-1, "e"), (1, "w")):
            x = k * HALF; m.plate((x, .06, z + .01), (x - k * .05, 1.34, min(z + FRAME / 2, STERN) - .01), f, "shell_green" if (i + (k > 0)) % 5 == 0 else "shell_old" if (i * 7 + k) % 4 == 0 else "shell", .10, (i % 2, 1 - i % 2, i % 3 == 0, 1), slits=3 if i % 3 == 0 else 0, screws=True)
    for k in (-1, 1): m.bar((k * (HALF - .06), 1.35, BOW), (k * HALF, 1.42, STERN))
    for k in (-1, 1): m.box((k * (HALF + .03), -2.4, BOW), (k * (HALF + .25), HIGH + .25, STERN), .01, "hull_green")      # the ship's own thickness: it keeps the sun out
    m.box((-HALF - .25, HIGH + .03, BOW - .5), (HALF + .25, HIGH + .25, STERN + .25), .01, "hull_green"); m.box((-HALF, -2.4, STERN + .08), (HALF, HIGH, STERN + .3), .01, "hull_green")
    for x in (-2.4, 2.4): m.box((x - .012, HIGH - .22, BOW), (x + .012, HIGH, STERN), .004, "hull_in", skip="tns")
    for x, r, mat in ((-6.9, .07, "hull_green"), (-6.65, .045, "gunmetal"), (6.8, .09, "graphite"), (7.1, .04, "gunmetal")):        # pipes under the deck above
        m.tube([(x, HIGH - .42, BOW + .3), (x, HIGH - .42, STERN - .3)], r, 10, mat)
    for x in (-3.4, 3.5):                                             # a tray of cables
        m.box((x - .16, HIGH - .36, BOW + .2), (x + .16, HIGH - .34, STERN - .2), .004, "zinc")
        for i, r in enumerate((.018, .024, .014, .02)): m.tube([(x - .1 + i * .06, HIGH - .33 + r + .012 * math.sin(z * 1.3 + i), z) for z in np.arange(BOW + .2, STERN, 1.6)], r, 6, "black")
    for i, z in enumerate(np.arange(BOW + FRAME * 1.5, STERN - 1, FRAME)):   # portholes, with the grey day behind them
        for k in (-1, 1):
            x = k * (HALF - .02); m.plate((x, 3.42, z - .52), (x - k * .06, 4.08, z + .52), "w" if k > 0 else "e", "graphite", .16); o = [(-.42, -.14), (-.30, -.26), (.30, -.26), (.42, -.14), (.42, .14), (.30, .26), (-.30, .26), (-.42, .14)]
            m.face([(x - k * .062, 3.75 + v, z + u) for u, v in o], (-k, 0, 0), "day")
    # Stern: a watertight door with a wheel, stairs to the cabins behind it, lockers for lifejackets.
    for x0, x1 in ((-9, -1), (1, 9)): m.face([(x0, 0, STERN), (x1, 0, STERN), (x1, HIGH, STERN), (x0, HIGH, STERN)], (0, 0, -1), "hull_in")
    m.face([(-1, 2.4, STERN), (1, 2.4, STERN), (1, HIGH, STERN), (-1, HIGH, STERN)], (0, 0, -1), "hull_in")
    for x0, x1, y0, y1 in ((-1.12, -.95, 0, 2.5), (.95, 1.12, 0, 2.5), (-1.12, 1.12, 2.35, 2.52)): m.box((x0, y0, STERN - .08), (x1, y1, STERN + .05), .02, "hull_green")
    m.box((-.95, .06, STERN - .02), (.95, 2.35, STERN + .06), .04, "hull_green")
    m.plate((-.90, .10, STERN - .08), (-.02, 2.30, STERN - .02), "n", "shell", .16, (1, 0, 0, 1), 3, True); m.plate((.02, .10, STERN - .08), (.90, 2.30, STERN - .02), "n", "shell", .16, (0, 1, 1, 0), 0, True); m.bar((-.10, .95, STERN - .12), (.10, 1.40, STERN - .06)); m.strip((0, 1.02, STERN - .125), (0, 1.33, STERN - .125), "n", .02)
    for x0, x1, y0, y1, n, up in ((-9, -1.14, .02, HIGH - .06, 3, (1, 1.2, .9)), (1.14, 9, .02, HIGH - .06, 3, (1, 1.2, .9)), (-1.14, 1.14, 2.54, HIGH - .06, 1, (1,))): m.plates((x0, y0, STERN - .05), (x1, y1, STERN), "n", n, mats=("hull_in",), seed="stern", rows=up, cut=.16, slits=0)
    m.sign("staithe", (0, 3.5, STERN - .08), 5.2, frame="graphite")
    # Bow: a wall round the opening, the ramp that is let down on the silt, its rams, and the visor folded up outside.
    W, H = 4.1, 4.3
    for k in (-1, 1):
        for y0, y1, mat in ((0, 1.36, "hull_green"), (1.36, HIGH, "hull_in")): m.face([(k * W, y0, BOW), (k * HALF, y0, BOW), (k * HALF, y1, BOW), (k * W, y1, BOW)], (0, 0, 1), mat)
        m.box((k * W, 0, BOW - .55), (k * (W + .35), HIGH, BOW + .12), .05, "hull_green"); t.solid((k * W, 0, BOW - .5), (k * HALF, HIGH, BOW))
        m.tube([(k * (W + .1), 2.9, BOW + .3), (k * 3.75, -.25, BOW - 5.2)], .07, 10, "gunmetal"); m.tube([(k * (W + .1), 2.9, BOW + .3), (k * 3.95, 1.5, BOW - 2.2)], .11, 12, "hull_green")
        m.face([(k * W, -2.4, BOW - .55), (k * 9.6, -2.4, BOW - .2), (k * 9.6, 9.5, BOW - .2), (k * W, 9.5, BOW - .55)], (0, 0, -1), "hull_green")
    m.face([(-W, H, BOW), (W, H, BOW), (W, HIGH, BOW), (-W, HIGH, BOW)], (0, 0, 1), "hull_in"); m.box((-W, H, BOW - .55), (W, H + .3, BOW + .12), .05, "hull_green")
    m.box((-W, H + .1, BOW - 3.6), (W, H + .5, BOW - .4), .1, "hull_green")
    end = BOW - 8.2; top = lambda z: SILT * (BOW - z) / (BOW - end)
    m.prism([(BOW, 0), (end, SILT + .04), (end - .3, SILT - .12), (BOW, -.35)], "x", -3.75, 3.75, "deck")
    for z in np.arange(BOW - .8, end, -.62): m.box((-3.5, top(z) - .02, z - .03), (3.5, top(z) + .035, z + .03), .01, "rubber", skip="b")
    for k in (-1, 1): m.prism([(BOW, .16), (end, SILT + .2), (end, SILT - .1), (BOW, -.35)], "x", k * 3.75, k * 3.9, "hull_green")
    for z in (BOW - 1, BOW - 3.5, BOW - 6): t.solid((-4.2, top(z - 1.3) - .5, z - 1.3), (4.2, top(z) - .02, z + 1.2))
    t.solid((-4.3, -2, BOW - 2.6), (4.3, 4, BOW - 2.4))               # as far as you go without setting out
    for k in (-1, 1): t.solid((k * 4.0, -2, BOW - 2.6), (k * (W + .4), 4, BOW))


def outside(t):
    """What the bow looks out on: silt with pools, the way marked with stakes, the Flats beyond it."""
    m = t.m; g = np.linspace(-1, 1, 41); xs = np.sign(g) * (np.abs(g) ** 2.2 * 380 + np.abs(g) * 20); zs = BOW - np.linspace(0, 1, 41) ** 2.4 * 420
    rng = np.random.default_rng(4)
    ripple = lambda x, z: SILT - .08 + .10 * np.sin(x * .31 + np.sin(z * .17) * 2) * np.sin(z * .23) + .05 * np.sin(x * .9 + z * .6) - .22 * np.exp(-((x - 9 - 3 * np.sin(z * .1)) / 5) ** 2) - .20 * np.exp(-((x + 14 + 4 * np.sin(z * .07)) / 6) ** 2)
    P = np.array([[(x, ripple(x, z), z) for x in xs] for z in zs]); du, dv = np.gradient(P, axis=1), np.gradient(P, axis=0); N = np.cross(dv, du); N *= np.sign(N[..., 1:2]); N /= np.linalg.norm(N, axis=-1, keepdims=True)
    idx = [q for j in range(40) for i in range(40) for q in ((lambda a, b: (a, a + 1, b + 1, a, b + 1, b))(j * 41 + i, (j + 1) * 41 + i))]
    idx = np.array(idx).reshape(-1, 3); Q = P.reshape(-1, 3); up = np.cross(Q[idx[:, 1]] - Q[idx[:, 0]], Q[idx[:, 2]] - Q[idx[:, 0]])[:, 1] > 0
    idx = np.where(up[:, None], idx, idx[:, ::-1]); m.raw(Q, N.reshape(-1, 3), np.c_[Q[:, 0] / 6, -Q[:, 2] / 6], idx.reshape(-1), "silt")
    y = SILT - .17
    m.raw([(-380, y, BOW - 1), (380, y, BOW - 1), (380, y, BOW - 420), (-380, y, BOW - 420)], [(0, 1, 0)] * 4, [(0, 0), (1, 0), (1, 1), (0, 1)], (0, 1, 2, 0, 2, 3), "water")
    for i in range(16):
        for k in (-1, 1):
            z = BOW - 11 - i * 5.5 + rng.uniform(-.6, .6); x = k * (4.6 + .05 * i) + 2.2 * math.sin(i * .28); h = rng.uniform(1.5, 2.1); lean = rng.uniform(-.12, .12, 2)
            m.beam((x, SILT - .3, z), (x + lean[0], SILT + h, z + lean[1]), .10, "graphite"); m.box((x + lean[0] - .07, SILT + h - .02, z + lean[1] - .07), (x + lean[0] + .07, SILT + h + .16, z + lean[1] + .07), .02, "shell"); m.box((x + lean[0] - .072, SILT + h + .05, z + lean[1] - .072), (x + lean[0] + .072, SILT + h + .09, z + lean[1] + .072), .002, "light")
            if i < 15: m.tube([(x + (lean[0] * .8) * (1 - a) + a * (.05 * k + 2.2 * (math.sin((i + 1) * .28) - math.sin(i * .28))), SILT + h * .8 - .9 * a * (1 - a), z - a * 5.5) for a in np.linspace(0, 1, 6)], .012, 4, "black")
    t.prop("env/prop_skiff", -8.5, SILT, BOW - 15, 65, (0, 8)); t.prop("env/prop_channel_buoy", 13, SILT - .1, BOW - 34, 20); t.prop("env/prop_wreck_ribs", -24, SILT, BOW - 60, 40)
    t.prop("env/landmark_shore_drum_far", 60, SILT, BOW - 210, 15); t.prop("env/prop_pots", 7, SILT, BOW - 11, 30); t.prop("env/prop_net_heap", 8.4, SILT, BOW - 12.4, 80); t.prop("env/prop_post_a", -13, SILT, BOW - 27, 0)
