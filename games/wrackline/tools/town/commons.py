"""What belongs to everybody, and to you: stores, fitting stand, notices, mess, and the life between them."""
from parts import *  # noqa: F403


def stores(t):
    """What is yours: shelves, a rack for the kit, a bunk."""
    room(t, 5.6, "shell_old", "storage", board=2.0); m = t.m
    for x0, x1 in ((-2.65, -.2),):
        for y in (.25, .95, 1.65, 2.3): m.plank((x0, y, 3.35), (x1, y + .04, 4.0), "wood", "x")
        for x in (x0 + .04, x1 - .04):
            for z in (3.4, 3.96): m.plank((x - .035, 0, z - .035), (x + .035, 2.6, z + .035), "wood", "y")
    t.solid((-2.7, 0, 3.3), (-.15, 2.6, 4.1)); r = random.Random(2)
    for j, y in enumerate((.29, .99, 1.69)):
        for i in range(3): crate(m, -2.2 + i * .78, y, 3.68, .66, .36 + .1 * r.random(), .5, r.uniform(-4, 4), r.choice(["wood", "green", "wood"]))
    for n, x, y in (("copper_cable", -2.2, 2.34), ("tools", -1.6, 2.34), ("battery", -1.05, 2.34), ("books", -.55, 2.34)): t.item(n, x, y, 3.7, scale=1.4)
    # The bunk
    m.plank((.2, .38, 3.0), (2.55, .46, 4.0), "wood", "x"); [m.plank((x - .04, .035, z - .04), (x + .04, .75 if x > 2 else .6, z + .04), "wood", "y") for x in (.25, 2.5) for z in (3.05, 3.95)]
    m.box((.27, .46, 3.06), (2.46, .60, 3.95), .05, "sail"); m.box((.24, .58, 3.03), (1.85, .66, 3.98), .035, "cloth_green"); m.box((1.95, .59, 3.2), (2.42, .74, 3.85), .06, "sail"); t.solid((.2, 0, 3), (2.6, .8, 4)); m.sign("map", (1.35, 1.85, 3.98), 1.1)
    t.prop("props/loot_case", -1.9, .035, 1.35, 90, solid=(.8, .8, 1.2)); t.prop("env/town_boots", 2.3, .035, 2.6, 160); table(t, 2.3, 1.5, 1.0, .55, .8, 90); t.prop("env/town_oil_lamp", 2.3, .8, 1.25, 0); t.item("ledger_page", 2.3, .8, 1.6, 90); t.lamp(-.6, 2.5, 2.4, 4.8, 6, 6.5, kind="room")
    t.place("stores", "Your stores", "Storage", (0, 0, -.9), (.9, 1.72, -.7), (-1.0, 1.25, 3.3), 2.6, ""); t.place("ledger", "Pages you found", "Ledger", (1.45, 0, 1.55), (1.15, 1.62, 1.15), (2.3, .85, 1.6), .8)


def fitting(t):
    """Armour to choose from on two wooden figures, helmets on a shelf, and a mirror: where you would change how you look."""
    room(t, 5.0, "shell_green", "fitting"); m = t.m
    lay_figure(t, -1.55, 2.45, "heavy", "heavy", "vest_75"); lay_figure(t, -.10, 3.10, "light", "light", "vest_50")
    # The mirror: a cabin's, in a frame of its own
    m.plank((.75, .12, 3.52), (.84, 2.12, 3.60), "wood", "y"); m.plank((1.66, .12, 3.52), (1.75, 2.12, 3.60), "wood", "y"); m.plank((.75, 2.12, 3.50), (1.75, 2.22, 3.62), "wood", "x"); m.plank((.75, .12, 3.52), (1.75, .22, 3.60), "wood", "x")
    m.box((.84, .22, 3.55), (1.66, 2.12, 3.575), .004, "mirror"); [m.plank((x - .05, .035, 3.2), (x + .05, .12, 3.95), "wood", "z") for x in (.80, 1.70)]; t.solid((.7, 0, 3.3), (1.8, 2.2, 3.9))
    shelf(m, -2.3, .3, 1.95, 4.02, .32)
    for i, name in enumerate(("runner", "rigger", "breacher", "watcher")):                      # each on a turned block; a helmet's own height is where it is worn
        x = -2.0 + i * .66; m.lathe((x, 1.985, 3.82), "y", [(0, 0), (0, .085), (.012, .09), (.022, .085), (.032, .03), (.07, .026), (.085, .05), (.13, .066), (.19, .066), (.22, 0)], 18, "wood"); t.prop(f"looks/helmet_{name}", x, 2.05 - 1.53, 3.84, (-14, -5, 6, 14)[i])
    table(t, 2.0, 1.7, 1.2, .6, .82, 90)
    for i, mat in enumerate(("cloth_green", "sail", "cloth_blue", "cloth_straw")): m.lathe((1.98, .82, 1.32 + i * .24), "y", [(0, 0), (0, .06), (.10, .06), (.10, .05), (.095, 0)], 14, "zinc"); m.lathe((1.98, .905, 1.32 + i * .24), "y", [(0, .05), (.006, .048), (.006, 0)], 14, mat)
    t.lamp(-1.0, 3.05, 1.9, 4.8, 5.5, 6.5, kind="room"); t.lamp(1.3, 2.6, 1.8, 4.8, 3.4, 6, kind="room")
    t.place("fitting", "Fitting stand", "Looks", (0, 0, .9), (-.75, 1.66, -1.35), (-1.36, 1.30, 2.6), 2.6, "")


def notices(t):
    """What the town asks for, on a board in the middle of the way."""
    m = t.m
    for x in (-1.15, 1.15): m.plank((x - .06, 0, -.06), (x + .06, 2.72, .06), "wood", "y"); m.plank((x - .09, 0, -.4), (x + .09, .1, .4), "wood", "z")
    m.plank((-1.09, .85, -.03), (1.09, 2.1, .03), "green", "x"); m.beam((-1.35, 2.64, -.26), (-1.35, 2.86, 0), .05); m.beam((1.35, 2.64, -.26), (1.35, 2.86, 0), .05)
    for k in (-1, 1): m.face([(-1.4, 2.62, .30 * k), (1.4, 2.62, .30 * k), (1.4, 2.88, 0), (-1.4, 2.88, 0)], (0, 1, k), "cream"); m.face([(-1.4, 2.61, .30 * k), (1.4, 2.61, .30 * k), (1.4, 2.87, 0), (-1.4, 2.87, 0)], (0, -1, -k), "cream")
    m.sign("notices", (0, 2.32, -.05), .9, thick=.03); m.sign("notices", (0, 2.32, .05), .9, "s", thick=.03); r = random.Random(4)
    for side, f in ((-1, "n"), (1, "s")):
        for i in range(8): m.sign(f"paper{(i * 3 + (side > 0)) % 4}", (-.82 + (i % 4) * .54 + r.uniform(-.05, .05), 1.78 - (i // 4) * .52 + r.uniform(-.05, .05), side * (.036 + .002 * i)), .30 + .04 * r.random(), f, thick=.004)
    t.solid((-1.25, 0, -.25), (1.25, 2.6, .25)); t.lamp(0, 3.25, -1.5, None, 3.5, 8); t.lamp(0, 3.25, 1.5, None, 9, 8)
    t.place("notices", "What the town asks for", "Contracts", (0, 0, -1.2), (-.5, 1.62, -2.7), (0, 1.55, 0), 2.4); t.place("notices_back", "What the town asks for", "Contracts", (0, 0, 1.2), (.5, 1.62, 2.7), (0, 1.55, 0), 2.4)


def mess(t):
    """The stove, a long table, tea."""
    m = t.m
    m.lathe((0, 0, 1.6), "y", [(0, 0), (.04, .42), (.10, .40), (.14, .34), (.62, .36), (.66, .42), (.72, .42), (.74, .13), (.80, .10), (4.9, .10)], 22, "iron"); [m.tube([(.3 * math.cos(a), .0, 1.6 + .3 * math.sin(a)), (.36 * math.cos(a), .16, 1.6 + .36 * math.sin(a))], .03, 6, "iron") for a in (.8, 2.4, 3.9, 5.5)]
    m.box((-.14, .24, 1.215), (.14, .50, 1.25), .01, "iron"); m.box((-.10, .28, 1.205), (.10, .44, 1.22), .004, "ember"); m.box((-.75, .0, .85), (.75, .02, 2.35), .005, "slate"); t.solid((-.5, 0, 1.1), (.5, 2, 2.1)); t.prop("env/town_kettle", .05, .74, 1.42, 20)
    t.put("lamps", dict(at=t.world((0, .40, .95)), power=1.1, radius=3.5, kind="stove"))
    for x in (-2.1, 2.1):
        table(t, x, -.2, 2.2, .85, .76, 90)
        for k in (-1, 1): m.plank((x + k * .78 - .15, .42, -1.2), (x + k * .78 + .15, .46, .8), "wood", "z"); [m.plank((x + k * .78 - .12, 0, z - .03), (x + k * .78 + .12, .42, z + .03), "wood", "y") for z in (-1.0, .6)]
        t.solid((x - .95, 0, -1.25), (x + .95, .5, .85))
        for i in range(4): m.lathe((x + .2 * (-1) ** i, .76, -.9 + i * .42), "y", [(0, 0), (0, .035), (.09, .04), (.088, .034), (.02, .03), (.02, 0)], 10, ["white", "cloth_green", "white", "cloth_blue"][i])
    t.prop("env/trace_meal", -2.05, .90, -.35, 80); t.item("books", 2.15, .76, .25); m.bottle(2.0, .76, -.6); m.bottle(-2.2, .76, .55, .26, .04, "cloth_straw")
    t.prop("env/town_barrel_table", 3.2, 0, 2.2, 0, solid=(.8, .9, .8)); t.lamp(-2.1, 2.5, -.2, None, 7, 8); t.lamp(2.1, 2.5, -.2, None, 7, 8)
    t.place("mess", "Round the stove", "Skills", (0, 0, -1.8), (-.6, 1.62, -2.6), (.1, 1.05, 1.4), 1.6)      # what you learned out there is told here


def life(t):
    """Who is about, and what makes it a place people live in. More of it as morale rises."""
    m = t.m
    for z in (-19, -10.2): t.lamp(0, 3.7, z, None, 18, 13)
    t.lamp(0, 3.7, -1.5, None, 18, 13)
    t.person("sitter", -2.88, 16.9, 90, "sit"); t.person("cook", .75, 19.0, 60, "stand"); t.person("carrier", 1.7, -3, 0, "walk", route=[(1.7, -4), (1.7, -20), (1.2, 4), (2.4, 7), (1.8, -4)])
    # washing on a line over the way, tubs with herbs, flags: with morale
    def bunting(z0, z1, x0, x1, y=4.55, sag=.5, n=17):
        f = lambda a: np.array([x0 + (x1 - x0) * a, y - sag * 4 * a * (1 - a), z0 + (z1 - z0) * a]); t.m.tube([f(a) for a in np.linspace(0, 1, 14)], .008, 4, "rope")
        for i in range(n):
            a, b = f((i + .18) / n), f((i + .82) / n); c = (a + b) / 2 - np.array([0, .30, 0]); mat = ["cloth_green", "sail", "cloth_blue", "sail", "cloth_straw"][i % 5]
            nrm = unit(np.cross(b - a, c - a)); [t.m.raw([a + e * .002, b + e * .002, c + e * .002], [e] * 3, [(0, .5), (.5, .5), (.25, 0)], q, mat) for e, q in ((nrm, (0, 1, 2)), (-nrm, (0, 2, 1)))]
    def tub(x, z):
        r = random.Random(x * 7 + z); t.m.lathe((x, 0, z), "y", [(0, 0), (0, .24), (.40, .30), (.40, .27), (.36, .26), (.36, 0)], 14, "green"); t.solid((x - .3, 0, z - .3), (x + .3, .9, z + .3))
        for i in range(26):
            a, l = r.uniform(0, 6.28), r.uniform(.25, .6); p = np.array([x + .16 * math.cos(a) * r.random(), .36, z + .16 * math.sin(a) * r.random()]); q = p + np.array([.35 * l * math.cos(a), l, .35 * l * math.sin(a)]); w = .05
            s = np.array([-math.sin(a), 0, math.cos(a)]) * w; mid = (p + q) / 2 + np.array([0, .04, 0]); n = unit((math.cos(a) * .6, .8, math.sin(a) * .6))
            t.m.raw([p, mid + s, q, mid - s], [n] * 4, [(0, 0), (.1, .1), (0, .2), (-.1, .1)], (0, 1, 2, 0, 2, 3), "leaf"); t.m.raw([p, mid + s, q, mid - s], [n] * 4, [(0, 0), (.1, .1), (0, .2), (-.1, .1)], (0, 2, 1, 0, 3, 2), "leaf")
    t.when("morale 5"); bunting(-20, -14, -4.6, 4.6); bunting(-14, -7, 4.6, -4.6); t.person("sweeper", -2.2, -8, 90, "walk", route=[(-2.0, -8), (-2.0, -20), (-1.0, -22), (-1.8, -12), (-2.2, 3.5)])
    t.when(""); t.person("girl", -1.5, 1.6, 150, "talk"); t.person("oldman", -2.3, .8, -40, "talk")
    t.when("morale 10"); bunting(-7, 0, -4.6, 4.6); bunting(0, 6, 4.6, -4.6); [tub(x, z) for x, z in ((-4.2, -5.9), (4.25, 7.05), (-4.25, 6.95))]; t.lamp(-2.3, 3.4, 6.6, None, 6, 8)
    t.when("morale 25"); bunting(12, 20, -4.6, 4.6); [tub(x, z) for x, z in ((4.25, -8.2), (-4.2, 13.2), (4.2, 13.3))]; t.person("mother", 2.88, 16.7, -90, "sit"); t.person("lad", 2.88, 15.8, -90, "sit"); t.lamp(2.3, 3.4, -14.5, None, 6, 8)
    t.when("morale 50"); t.person("singer", 1.3, 13.6, 200, "talk"); t.person("sitter2", -2.88, 16.0, 90, "sit"); [tub(x, z) for x, z in ((-3.9, 21.2), (3.9, 21.2))]
    t.when("")
    t.place("out", "To the Flats", "Out", (0, 0, BOW + 1.6), (-2.4, 1.8, BOW + 5.0), (1.2, .7, BOW - 8), 6.5)
    m.sign("ways_out", (-3.3, 3.0, BOW + .2), 1.1, "s"); m.sign("ways_out", (3.3, 3.0, BOW + .2), 1.1, "s")


def toy_boat(m, x, y, z, yaw=0):
    """PERHAPS, 40 cm of her: Cass Tully's, whittled from one piece and painted with what was left in the tin. x along her, the bow at +x."""
    m.push(x, y, z, yaw); a = np.linspace(-1, 1, 15); wide = .062 * np.clip(1 - np.clip((a + .25) / 1.25, 0, 1) ** 2.4, 0, 1) * np.where(a < -.25, 1 - .28 * ((-.25 - a) / .75) ** 2, 1); rail = .078 + .016 * a ** 2 + .008 * a; keel = .012 + .030 * np.clip(a, 0, 1) ** 3
    rows = [np.c_[a * .2, h * rail + (1 - h) * keel, side * w * wide] for side, hs in ((1, (1, .75, .4, .1, 0)), (-1, (0, .1, .4, .75, 1))) for h, w in zip(hs, (1, .97, .80, .42, 0) if side > 0 else (0, .42, .80, .97, 1))]
    P = np.array(rows); du, dv = np.gradient(P, axis=1), np.gradient(P, axis=0); N = np.cross(du, dv); N /= np.maximum(np.linalg.norm(N, axis=-1, keepdims=True), 1e-9); N[:, :, :] = np.where((N * (P - [0, .07, 0])).sum(-1, keepdims=True) < 0, -N, N)
    k = len(a); f = np.array([q for j in range(len(P) - 1) for i in range(k - 1) for q in ((j * k + i, j * k + i + 1, (j + 1) * k + i + 1), (j * k + i, (j + 1) * k + i + 1, (j + 1) * k + i))]); V, n = P.reshape(-1, 3), N.reshape(-1, 3)
    def put(V, n, f, mat): c = np.cross(V[f[:, 1]] - V[f[:, 0]], V[f[:, 2]] - V[f[:, 0]]); back = (c * n[f].sum(1)).sum(1) < 0; f = f.copy(); f[back] = f[back][:, ::-1]; m.raw(V, n, V[:, :2] * 2, f.reshape(-1), mat)
    put(V, n, f, "toy")
    stern = P[:, 0]; put(np.r_[stern, [[-.2, .055, 0]]], np.tile([-1., 0, 0], (len(P) + 1, 1)), np.array([(i, i + 1, len(P)) for i in range(len(P) - 1)] + [(len(P) - 1, 0, len(P))]), "toy")
    D = np.concatenate([np.c_[a * .2, rail - .006, wide], np.c_[a * .2, rail - .006, -wide]]); put(D, np.tile([0, 1., 0], (2 * k, 1)), np.array([q for i in range(k - 1) for q in ((i, i + 1, k + i + 1), (i, k + i + 1, k + i))]), "sail")
    for side in (1, -1): m.tube([(x_, y_, side * w) for x_, y_, w in zip(a * .2, rail, wide)], .004, 6, "white")
    m.box((-.12, .070, -.030), (-.04, .118, .030), .006, "white"); m.box((-.127, .116, -.036), (-.033, .124, .036), .003, "toy"); m.tube([(.035, .07, 0), (.035, .33, 0)], .0045, 7, "brass"); m.tube([(.033, .115, 0), (-.115, .135, 0)], .003, 6, "brass")
    m.sheet(lambda u, v: (.030 - u * .14 * (1 - v), .145 + .17 * v + .012 * (1 - v) * u, .016 * math.sin(math.pi * u) * (1 - v)), 6, 6, "sail", .14, .17); m.tube([(.035, .325, 0), (.185, .10, 0)], .0015, 4, "rope"); m.pop()


def more(t):
    """Those who came later. They stand at the end of the list, so that nobody before them changes."""
    with t.at(AISLE, 0, -9.4, 90):                                     # at her grandmother's, between the barrel and her boat
        crate(t.m, 1.22, 0, -.68, .50, .42, .34, 4); t.m.plank((.96, .42, -.86), (1.48, .438, -.50), "wood", "x", .004); toy_boat(t.m, 1.22, .432, -.68, -6); t.solid((.96, 0, -.86), (1.48, .6, -.50)); t.person("cass", 1.86, -.74, 270, "talk")
    t.when("act 3"); t.person("ames", -1.25, 18.75, 128, "sit"); t.when("")
    t.prop("env/town_stool", -1.25, 0, 18.75, 128, solid=(.4, .45, .4))
