"""What belongs to everybody, and to you: stores, fitting stand, notices, mess, and the life between them."""
from parts import *  # noqa: F403


def desk_lamp(m, x, y, z, yaw=0):
    """A small one that leans over a table; its light is among the lamps of the room."""
    m.push(x, y, z, yaw); m.lathe((0, 0, 0), "y", [(0, 0), (0, .06), (.018, .055), (.018, 0)], 8, "graphite"); m.beam((0, .015, 0), (0, .30, .05), .016, "gunmetal", .003); m.beam((0, .29, .05), (0, .33, -.10), .016, "gunmetal", .003)
    m.plate((-.09, .325, -.16), (.09, .350, -.05), "u", "shell", .03); m.face([(-.075, .324, -.15), (.075, .324, -.15), (.075, .324, -.06), (-.075, .324, -.06)], (0, -1, 0), "light"); m.pop()


def bench(m, x, z0, z1, h=.46, wide=.30, pad="cloth_green"):
    """A shell seat on two graphite feet, a strip of cloth along it. x: its middle; it runs along z."""
    m.bar((x - .05, h - .10, z0 + .06), (x + .05, h - .045, z1 - .06)); m.box((x - wide / 2, h - .05, z0), (x + wide / 2, h - .012, z1), .016, "shell", skip=""); m.box((x - wide / 2 + .035, h - .014, z0 + .10), (x + wide / 2 - .035, h, z1 - .10), .006, pad)
    for z in (z0 + .22, z1 - .22): m.prism([(x - .13, 0), (x + .13, 0), (x + .07, h - .05), (x - .07, h - .05)], "z", z - .03, z + .03, "graphite")


def stores(t):
    """What is yours: shelves, a rack for the kit, a bunk."""
    room(t, 5.6, "shell_old", "storage", board=2.0); m = t.m
    x0, x1 = -2.65, -.2
    for y in (.25, .95, 1.65, 2.3): m.box((x0 + .02, y, 3.37), (x1 - .02, y + .04, 3.98), .006, "graphite", skip=""); m.plate((x0 + .08, y - .02, 3.335), (x1 - .08, y + .046, 3.37), "n", "shell", .016, (1, 1, 0, 0))
    for x in (x0 + .04, x1 - .04):
        for z in (3.4, 3.96): m.bar((x - .03, 0, z - .03), (x + .03, 2.6, z + .03))
        m.beam((x, .30, 3.40), (x, .95, 3.96), .025, "gunmetal", .004)
    m.strip((x0 + .15, 2.29, 3.42), (x1 - .15, 2.29, 3.42), "d", .02)
    t.solid((-2.7, 0, 3.3), (-.15, 2.6, 4.1)); r = random.Random(2)
    for j, y in enumerate((.29, .99, 1.69)):
        for i in range(3): crate(m, -2.2 + i * .78, y, 3.68, .66, .36 + .1 * r.random(), .5, r.uniform(-4, 4), r.choice(["shell", "shell_green", "shell_old"]))
    for n, x, y in (("copper_cable", -2.2, 2.34), ("tools", -1.6, 2.34), ("battery", -1.05, 2.34), ("books", -.55, 2.34)): t.item(n, x, y, 3.7, scale=1.4)
    # The bunk: a shell tray on a dark frame, a blanket, a line of light to read by
    m.bar((.24, .30, 3.04), (2.51, .37, 3.96)); m.plate((.2, .33, 2.985), (2.55, .52, 3.03), "n", "shell", .06, slits=3); m.box((.2, .36, 3.02), (2.55, .47, 4.0), .012, "shell", skip="")
    for x in (.42, 2.33): m.prism([(3.10, .035), (3.90, .035), (3.80, .31), (3.20, .31)], "x", x - .035, x + .035, "graphite")
    m.plate((2.50, .36, 3.0), (2.56, .92, 3.98), "w", "shell_green", .10, back=True); m.box((.27, .46, 3.06), (2.46, .60, 3.95), .05, "sail"); m.box((.24, .58, 3.03), (1.85, .66, 3.98), .035, "cloth_green"); m.box((1.95, .59, 3.2), (2.42, .74, 3.85), .06, "sail"); t.solid((.2, 0, 3), (2.6, .8, 4)); m.sign("map", (1.35, 1.85, 3.98), 1.1)
    m.box((.35, .036, 1.75), (1.95, .044, 2.75), .003, "cloth_straw"); m.box((.45, .044, 1.85), (1.85, .048, 2.65), .002, "cloth_green")       # a mat before it
    t.prop("props/loot_case", -1.9, .035, 1.35, 90, solid=(.8, .8, 1.2)); t.prop("env/town_boots", 2.3, .035, 2.6, 160); table(t, 2.3, 1.5, 1.0, .55, .8, 90); desk_lamp(m, 2.42, .8, 1.16, 60); plant(m, 2.42, .8, 1.90, .07, 14, .30); t.item("ledger_page", 2.3, .8, 1.6, 90); t.lamp(-.6, 2.5, 2.4, 4.8, 6, 6.5, kind="room")
    t.place("stores", "Your stores", "Storage", (0, 0, -.9), (.9, 1.72, -.7), (-1.0, 1.25, 3.3), 2.6, ""); t.place("ledger", "Pages you found", "Ledger", (1.45, 0, 1.55), (1.15, 1.62, 1.15), (2.3, .85, 1.6), .8)


def fitting(t):
    """Armour to choose from on two figures, helmets on a shelf, and a mirror: where you would change how you look."""
    room(t, 5.0, "shell_green", "fitting"); m = t.m
    lay_figure(t, -1.55, 2.45, "heavy", "heavy", "vest_75"); lay_figure(t, -.10, 3.10, "light", "light", "vest_50")
    # The mirror: a tall glass in a dark frame, light down both sides of it
    m.plate((.70, .10, 3.52), (1.80, 2.24, 3.60), "n", "graphite", .14, back=True); g = [(.84, .22 + .10), (.94, .22), (1.56, .22), (1.66, .32), (1.66, 2.02), (1.56, 2.12), (.94, 2.12), (.84, 2.02)]; m.face([(a, b, 3.518) for a, b in g], (0, 0, -1), "mirror")
    for x in (.77, 1.73): m.strip((x, .55, 3.515), (x, 1.85, 3.515), "n", .018); m.prism([(3.18, .035), (3.95, .035), (3.95, .10), (3.62, .30), (3.50, .30), (3.18, .10)], "x", x - .035, x + .035, "graphite")
    t.solid((.7, 0, 3.3), (1.8, 2.2, 3.9))
    shelf(m, -2.3, .3, 1.95, 4.02, .32, light=True)
    for i, name in enumerate(("runner", "rigger", "breacher", "watcher")):                      # each on a block of its own; a helmet's own height is where it is worn
        x = -2.0 + i * .66; m.lathe((x, 1.985, 3.82), "y", [(0, 0), (0, .095), (.014, .095), (.024, .08), (.024, .03), (.08, .026), (.085, .05), (.13, .066), (.19, .066), (.22, 0)], 8, "gunmetal"); t.prop(f"looks/helmet_{name}", x, 2.05 - 1.53, 3.84, (-14, -5, 6, 14)[i])
    table(t, 2.0, 1.7, 1.2, .6, .82, 90); m.box((1.80, .82, 1.18), (2.16, .826, 2.22), .002, "rubber")
    for i, mat in enumerate(("cloth_green", "sail", "cloth_blue", "cloth_straw")):                 # colours, in tins with a window of what is in them
        z = 1.32 + i * .24; m.lathe((1.98, .826, z), "y", [(0, 0), (0, .055), (.016, .06), (.016, .055)], 10, "graphite"); m.lathe((1.98, .842, z), "y", [(0, .055), (.075, .055)], 10, mat); m.lathe((1.98, .917, z), "y", [(0, .055), (0, .06), (.020, .06), (.026, .05), (.026, 0)], 10, "shell")
    t.lamp(-1.0, 3.05, 1.9, 4.8, 5.5, 6.5, kind="room"); t.lamp(1.3, 2.6, 1.8, 4.8, 3.4, 6, kind="room")
    t.place("fitting", "Fitting stand", "Looks", (0, 0, .9), (-.75, 1.66, -1.35), (-1.36, 1.30, 2.6), 2.6, "")


def notices(t):
    """What the town asks for, on a dark glass in the middle of the way; it is read from both sides."""
    m = t.m
    for k in (-1, 1):
        x = k * 1.15; m.bar((x - .06, 0, -.06), (x + .06, 2.66, .06)); m.box((x - .10, 0, -.40), (x + .10, .07, .40), .03, "graphite"); m.prism([(-.22, .07), (.22, .07), (.06, .42), (-.06, .42)], "x", x - .035, x + .035, "graphite")
        m.box((x - .085, .62, -.085), (x + .085, 2.50, .085), .035, "shell", skip="")
    m.box((-1.09, .80, -.030), (1.09, 2.12, .030), .008, "glass", skip="")
    for y0, y1, mat in ((.70, .80, "shell"), (2.12, 2.20, "graphite"), (2.46, 2.56, "shell")): m.box((-1.07, y0, -.055), (1.07, y1, .055), .02, mat, skip="")
    for k, f in ((-1, "n"), (1, "s")): m.box((-1.07, 2.20, -.03), (1.07, 2.46, .03), .004, "graphite", skip=""); m.sign("notices", (0, 2.33, k * .034), .98, f, thick=.004); m.strip((-1.0, 2.115, k * .062), (1.0, 2.115, k * .062), "d", .018)
    r = random.Random(4)
    for side, f in ((-1, "n"), (1, "s")):
        for i in range(8): x, y, w = -.81 + (i % 4) * .54, 1.80 - (i // 4) * .58, .34 + .04 * r.random(); m.sign(f"paper{(i * 3 + (side > 0)) % 4}", (x, y, side * .034), w, f, thick=.004); m.face([(x - w / 2, y - w * .72, side * .035), (x + w / 2, y - w * .72, side * .035), (x + w / 2, y - w * .72 + .008, side * .035), (x - w / 2, y - w * .72 + .008, side * .035)], (0, 0, side), "mark" if i % 3 == 0 else "gunmetal")
    t.solid((-1.25, 0, -.25), (1.25, 2.6, .25)); t.lamp(0, 3.25, -1.5, None, 3.5, 8); t.lamp(0, 3.25, 1.5, None, 9, 8)
    t.place("notices", "What the town asks for", "Contracts", (0, 0, -1.2), (-.5, 1.62, -2.7), (0, 1.55, 0), 2.4); t.place("notices_back", "What the town asks for", "Contracts", (0, 0, 1.2), (.5, 1.62, 2.7), (0, 1.55, 0), 2.4)


def mess(t):
    """The heater, a long table, tea."""
    m = t.m
    # A sealed heater where the stove was: shell on a dark core, a window with its glow; it burns nothing, so it needs no pipe
    m.box((-.36, .0, 1.24), (.36, .10, 1.96), .02, "graphite"); m.box((-.33, .08, 1.27), (.33, .68, 1.93), .03, "graphite", skip=""); m.box((-.42, .66, 1.18), (.42, .74, 2.02), .03, "graphite", skip="")
    for lo, hi, f in (((-.35, .11, 1.225), (.35, .20, 1.28), "n"), ((-.35, .53, 1.225), (.35, .65, 1.28), "n"), ((-.35, .11, 1.92), (.35, .65, 1.975), "s"), ((-.385, .11, 1.25), (-.32, .65, 1.95), "w"), ((.32, .11, 1.25), (.385, .65, 1.95), "e")): m.plate(lo, hi, f, "shell", .05 if hi[1] - lo[1] > .2 else .03, slits=3 if f in "we" else 0, screws=f != "n")
    m.box((-.29, .23, 1.255), (.29, .50, 1.268), .003, "ember"); [m.bar((-.33, y, 1.225), (.33, y + .016, 1.262)) for y in (.215, .285, .355, .425, .495)]; m.box((-.75, .0, .85), (.75, .02, 2.35), .005, "rubber"); m.face([(.24, .57, 1.224), (.30, .57, 1.224), (.30, .60, 1.224), (.24, .60, 1.224)], (0, 0, -1), "mark_light")
    t.solid((-.5, 0, 1.1), (.5, 1.0, 2.1)); t.prop("env/town_kettle", .05, .74, 1.42, 20)
    t.put("lamps", dict(at=t.world((0, .40, .95)), power=1.1, radius=3.5, kind="heater"))
    for x in (-2.1, 2.1):
        m.box((x - 1.12, 0, -1.55), (x + 1.12, .010, 1.15), .004, "cloth_straw"); m.box((x - 1.02, .008, -1.45), (x + 1.02, .014, 1.05), .002, "cloth_green")         # a mat under each table
        table(t, x, -.2, 2.2, .85, .76, 90); m.box((x - .16, .758, -1.22), (x + .16, .764, .82), .002, "sail")
        for k in (-1, 1): bench(m, x + k * .78, -1.2, .8)
        t.solid((x - .95, 0, -1.25), (x + .95, .5, .85))
        for i in range(4): m.lathe((x + .26 * (-1) ** i, .76, -.9 + i * .42), "y", [(0, 0), (0, .035), (.09, .04), (.088, .034), (.02, .03), (.02, 0)], 10, ["white", "cloth_green", "white", "cloth_blue"][i])
        plant(m, x, .764, .36 if x < 0 else -.62, .06, 14, .26)
    m.lathe((-2.12, .764, -.12), "y", [(0, 0), (0, .12), (.012, .15), (.11, .15), (.115, .155), (.125, .155), (.14, .13), (.145, .02), (.165, .02), (.17, .03), (.18, .03), (.18, 0)], 16, "gunmetal")      # the pot, bowls, a loaf under a cloth
    for a, b in ((-2.36, -.52), (-1.86, -.30), (-2.34, .22), (1.84, -.25), (2.34, .42)): m.lathe((a, .76, b), "y", [(0, 0), (0, .035), (.045, .075), (.044, .068), (.022, .055), (.022, 0)], 14, "shell")
    m.limb([(-2.10 + u * .15, .80, .10 + u * .05, w, h) for u, w, h in ((-1, 0, 0), (-.85, .045, .035), (-.3, .065, .045), (.3, .065, .045), (.85, .045, .035), (1, 0, 0))], "cloth_straw", 12)
    t.item("books", 2.15, .764, .25); m.bottle(2.3, .76, -.1, mat="shell"); m.bottle(-2.3, .76, .62, .26, .04, "cloth_blue")
    m.lathe((3.2, 0, 2.2), "y", [(0, 0), (0, .30), (.03, .30), (.05, .24), (.07, .05), (.84, .05), (.86, .33), (.866, .36)], 8, "graphite"); m.lathe((3.2, .862, 2.2), "y", [(0, .36), (.004, .40), (.030, .40), (.038, .39), (.038, 0)], 8, "shell")          # to stand at with a mug
    for a, b, mat in ((3.05, 2.05, "white"), (3.34, 2.28, "cloth_green")): m.lathe((a, .90, b), "y", [(0, 0), (0, .035), (.09, .04), (.088, .034), (.02, .03), (.02, 0)], 10, mat)
    t.solid((2.8, 0, 1.8), (3.6, .9, 2.6)); t.lamp(-2.1, 2.5, -.2, None, 7, 8); t.lamp(2.1, 2.5, -.2, None, 7, 8)
    t.place("mess", "Round the stove", "Skills", (0, 0, -1.8), (-.6, 1.62, -2.6), (.1, 1.05, 1.4), 1.6)      # what you learned out there is told here


def life(t):
    """Who is about, and what makes it a place people live in. More of it as morale rises."""
    m = t.m
    for z in (-19, -10.2): t.lamp(0, 4.7, z, 5.0, 26, 15)
    t.lamp(0, 4.7, -1.5, 5.0, 26, 15)
    t.person("sitter", -2.88, 16.9, 90, "sit"); t.person("cook", .75, 19.0, 60, "stand"); t.person("carrier", 1.7, -3, 0, "walk", route=[(1.7, -4), (1.7, -20), (1.2, 4), (2.4, 7), (1.8, -4)])
    # small flags on a line over the way, herbs in tubs: with morale
    def bunting(z0, z1, x0, x1, y=4.45, sag=.32, n=19):
        f = lambda a: np.array([x0 + (x1 - x0) * a, y - sag * 4 * a * (1 - a), z0 + (z1 - z0) * a]); t.m.tube([f(a) for a in np.linspace(0, 1, 14)], .005, 4, "black")
        for i in range(n):
            a, b = f((i + .27) / n), f((i + .73) / n); c = (a + b) / 2 - np.array([0, .22, 0]); mat = ["cloth_green", "sail", "sail", "cloth_straw", "sail"][i % 5]
            nrm = unit(np.cross(b - a, c - a)); [t.m.raw([a + e * .002, b + e * .002, c + e * .002], [e] * 3, [(0, .5), (.5, .5), (.25, 0)], q, mat) for e, q in ((nrm, (0, 1, 2)), (-nrm, (0, 2, 1)))]
    def tub(x, z):
        for y0, y1, w, mat in ((0, .06, .20, "graphite"), (.07, .36, .28, "shell"), (.355, .40, .29, "graphite")): t.m.box((x - w, y0, z - w), (x + w, y1, z + w), min(.09, (y1 - y0) * .4), mat, skip="")
        t.m.box((x - .24, .39, z - .24), (x + .24, .405, z + .24), .003, "soil"); t.solid((x - .3, 0, z - .3), (x + .3, .9, z + .3)); plant(t.m, x, .40, z, .19, 34, .62)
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
    m.box((-.12, .070, -.030), (-.04, .118, .030), .006, "white"); m.box((-.127, .116, -.036), (-.033, .124, .036), .003, "toy"); m.tube([(.035, .07, 0), (.035, .33, 0)], .0045, 7, "gunmetal"); m.tube([(.033, .115, 0), (-.115, .135, 0)], .003, 6, "gunmetal")
    m.sheet(lambda u, v: (.030 - u * .14 * (1 - v), .145 + .17 * v + .012 * (1 - v) * u, .016 * math.sin(math.pi * u) * (1 - v)), 6, 6, "sail", .14, .17); m.tube([(.035, .325, 0), (.185, .10, 0)], .0015, 4, "black"); m.pop()


def more(t):
    """Those who came later. They stand at the end of the list, so that nobody before them changes."""
    with t.at(AISLE, 0, -9.4, 90):                                     # at her grandmother's, between the barrel and her boat
        crate(t.m, 1.22, 0, -.68, .50, .42, .34, 4); t.m.box((.96, .42, -.86), (1.48, .438, -.50), .005, "shell", skip=""); toy_boat(t.m, 1.22, .432, -.68, -6); t.solid((.96, 0, -.86), (1.48, .6, -.50)); t.person("cass", 1.86, -.74, 270, "talk")
    t.when("act 3"); t.person("ames", -1.25, 18.75, 128, "sit"); t.when("")
    stool(t.m, -1.25, 0, 18.75, 128); t.solid((-1.45, 0, 18.55), (-1.05, .45, 18.95))
