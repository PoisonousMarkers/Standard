"""The workshops, and what each level adds to them."""
from parts import *  # noqa: F403
from stalls import bars, canister, collar, facet, reel, skin


def gun_bench(t):
    room(t, 5.6, "shell", "gun_bench"); m = t.m
    t.prop("props/home_gun_bench", -1.15, .035, 3.45, 180, solid=(2.3, 1.05, .85)); t.prop("props/home_upgrade_table", 1.45, .035, 3.45, 180, solid=(1.8, 1, .8))
    t.prop("stage-03/halyard", -1.2, 1.09, 3.35, 90, (0, 90)); m.plate((-1.9, 1.034, 3.12), (-.5, 1.043, 3.56), "u", "rubber", .05)
    t.prop("env/town_stool", -.1, .035, 2.4, 20); t.lamp(-1.1, 2.35, 3.0, 4.8, 5.5, 6, kind="room"); t.lamp(1.4, 2.35, 3.0, 4.8, 5.5, 6, kind="room"); crate(m, -2.35, .035, 1.4, .6, .36, .42, 90, "green"); crate(m, -2.35, .395, 1.4, .6, .36, .42, 86, "green")
    t.when("gun_bench 2"); m = t.m                                    # a drill, and drawers for sights and magazines
    m.push(2.42, .035, 1.45, 90)                                       # its front looks into the room
    m.box((-.30, 0, -.26), (.30, .10, .28), .02, "graphite"); m.box((-.27, .10, -.24), (.27, .72, .26), .04, "graphite"); m.plate((-.25, .13, -.262), (.25, .69, -.235), "n", "shell", .08, slits=3, screws=True)
    m.plate((-.30, .72, -.28), (.30, .76, .26), "u", "gunmetal", .05); m.box((-.10, .76, .10), (.10, 1.72, .26), .02, "graphite"); m.box((-.19, 1.22, -.16), (.19, 1.70, .20), .05, "shell", skip="")
    m.plate((-.13, 1.42, -.172), (.13, 1.63, -.155), "n", "glass", .03); bars(m, -.09, .05, 1.46, -.174, .12, 9, 2); m.box((.08, 1.46, -.176), (.10, 1.48, -.171), .001, "mark_light")
    m.lathe((0, .86, -.02), "y", [(0, 0), (0, .008), (.14, .008), (.14, .03), (.26, .045), (.38, .045)], 12, "gunmetal"); m.strip((-.12, 1.218, -.12), (.12, 1.218, -.12), "d", .02); m.box((-.09, .76, -.11), (.09, .82, .07), .01, "graphite"); m.pop()
    t.solid((2.1, 0, 1.1), (2.7, 1.8, 1.8)); shelf(m, -2.6, -.2, 2.35, 4.02, .3)
    for i in range(6): x = -2.5 + i * .37; m.box((x + .01, 2.385, 3.77), (x + .33, 2.59, 3.99), .01, "graphite"); m.plate((x, 2.39, 3.745), (x + .34, 2.60, 3.775), "n", "shell_green" if i == 3 else "shell", .03); m.box((x + .11, 2.45, 3.73), (x + .23, 2.47, 3.75), .003, "gunmetal")
    t.when("gun_bench 3"); m = t.m                                    # a closed lathe, for barrels: you see the work through its window
    m.push(-2.43, .035, 2.45, -90)
    m.box((-.50, 0, -.27), (.50, .60, .28), .02, "graphite"); m.plates((-.50, .05, -.295), (.50, .56, -.27), "n", 2, 1, mats=("shell", "shell_green"), seed="lathe", thick=.02, frame=None, cut=.07)
    m.box((-.50, .60, -.29), (-.22, 1.13, .28), .05, "shell", skip=""); m.box((.40, .60, -.29), (.50, 1.13, .28), .03, "shell", skip=""); m.box((-.22, .60, .12), (.40, 1.10, .28), .01, "graphite", skip=""); m.plate((-.24, 1.08, -.29), (.42, 1.13, .28), "u", "shell", .03)
    m.lathe((-.22, .86, -.06), "x", [(0, .11), (.06, .11), (.06, .06), (.10, .06), (.10, .022), (.58, .022)], 16, "gunmetal"); m.box((.10, .60, -.13), (.24, .80, .02), .015, "gunmetal"); m.strip((-.18, 1.078, -.16), (.36, 1.078, -.16), "d", .02)
    m.plate((-.45, .82, -.302), (-.27, 1.05, -.285), "n", "glass", .03); bars(m, -.42, -.31, .86, -.304, .12, 7, 5); m.box((-.42, .70, -.300), (-.30, .72, -.288), .002, "rubber"); m.pop(); t.solid((-2.75, 0, 1.9), (-2.1, 1.2, 3))
    t.when("")
    t.person("smith", -1.15, 2.62, 0, "bench", y=.035, role="gun_bench")
    t.place("gun_bench", "Gun bench", "Build", (0, 0, -.9), (.75, 1.75, .35), (-1.0, 1.25, 3.1), 2.6, "gun_bench"); t.place("upgrade_table", "Gun levels", "Upgrades", (1.45, 0, 1.6), (.35, 1.72, 1.35), (1.4, 1.05, 3.4), 1.5, "")


def net_loft(t):
    room(t, 5.6, "shell", "net_loft"); m = t.m
    # Mesh, stretched on frames under the deck above, and the cloth that comes off the loom hung over rails
    for k, (x0, x1, y, z) in enumerate(((-2.6, .3, 3.95, 1.3), (-.1, 2.6, 4.2, 2.6))):
        for e in (-.7, .7): m.beam((x0, y, z + e), (x1, y, z + e), .04, "graphite")
        for x in (x0, x1): m.beam((x, y, z - .7), (x, y, z + .7), .04, "graphite"); m.tube([(x, y, z), (x, 5.1, z)], .006, 4, "gunmetal")
        for i in range(1, 15): x = x0 + (x1 - x0) * i / 15; m.beam((x, y - .01, z - .7), (x, y - .01, z + .7), .008, "sail")
        for j in range(1, 8): v = z - .7 + 1.4 * j / 8; m.beam((x0, y - .01, v), (x1, y - .01, v), .008, "sail")
    table(t, -1.2, 3.3, 2.4, .9, .84)
    # The loom, at the back of its table: two posts, a comb, a roller, and a web of armour cloth going up over it
    for x in (-2.38, -.02): m.box((x - .05, .84, 3.62), (x + .05, 2.32, 3.80), .02, "graphite", skip=""); m.plate((x - .065, .98, 3.60), (x + .065, 2.05, 3.625), "n", "shell", .04)
    m.lathe((-2.33, 2.22, 3.71), "x", [(0, .055), (2.26, .055)], 12, "gunmetal"); m.lathe((-2.33, .95, 3.71), "x", [(0, .07), (2.26, .07)], 12, "gunmetal"); m.box((-2.33, 1.36, 3.60), (-.07, 1.46, 3.72), .015, "shell", skip=""); m.strip((-2.2, 1.355, 3.62), (-.2, 1.355, 3.62), "d", .016)
    m.sheet(lambda u, v: (-2.18 + 1.96 * u, .98 + 1.24 * v, 3.655), 1, 1, "cloth_green", 1.96, 1.24)
    for j in range(5):                                                 # small plates woven into it, as far as they have got
        for i in range(9 - 2 * (j == 4) * 2): x = -2.10 + .21 * i + .03; m.plate((x, 1.53 + j * .13, 3.632), (x + .165, 1.53 + j * .13 + .10, 3.652), "n", "shell" if (i * 5 + j * 3) % 7 else "shell_old", .02, bevel=0)
    m.lathe((-2.2, .93, 3.35), "x", [(0, 0), (0, .09), (.62, .09), (.62, 0)], 14, "cloth_green"); m.lathe((-2.24, .93, 3.35), "x", [(0, 0), (0, .03), (.70, .03), (.70, 0)], 10, "gunmetal"); m.lathe((-2.15, .92, 3.12), "x", [(0, 0), (0, .08), (.55, .08), (.55, 0)], 14, "sail")
    m.plate((-1.42, .84, 3.0), (-.75, .848, 3.48), "u", "rubber", .04); m.box((-.70, .84, 3.05), (-.15, .855, 3.5), .004, "cloth_blue"); t.prop("props/bandage_roll", -.45, .92, 3.42, 20); t.prop("props/bandage_roll", -.28, .92, 3.34, 60)
    # Yarn on spools, in an open bin
    m.push(1.95, .035, 1.35, 12); m.box((-.55, 0, -.36), (.55, .10, .36), .02, "graphite"); [m.plate((-.55, .06, z0), (.55, .36, z0 + .03), f, "shell", .08, slits=3 * (f == "n"), back=True) for f, z0 in (("n", -.38), ("s", .35))]; [m.plate((x0, .06, -.35), (x0 + .03, .36, .35), f, "shell", .08, back=True) for f, x0 in (("w", -.57), ("e", .54))]
    for i in range(8): facet(m, (-.39 + i % 4 * .26, .10, -.17 + i // 4 * .34), "y", [(0, .10), (.05, .115), (.30, .10), (.34, .05), (.38, .05), (.38, 0)], ("cloth_green", "sail", "cloth_blue", "sail", "graphite")[i * 3 % 5], 10)
    m.pop(); shelf(m, -.1 + .2, 2.7, 1.5, 4.02, .4); shelf(m, .1, 2.7, 2.05, 4.02, .4)
    for i in range(8): x = .38 + (i % 4) * .62; y = 1.62 + .55 * (i // 4); m.lathe((x, y, 3.66), "z", [(0, .03), (0, .085), (.33, .085), (.33, 0)], 12, ["cloth_green", "sail", "cloth_blue", "cloth_straw", "graphite"][(i * 2) % 5]); m.lathe((x, y, 3.645), "z", [(0, 0), (0, .032), (.02, .032)], 10, "gunmetal")
    t.prop("env/town_stool", -.25, .035, 2.35, 15); t.lamp(-.3, 2.5, 2.5, 4.8, 4.2, 6.5, kind="room")
    t.when("net_loft 1"); m = t.m                                     # a rail of capes against the rain
    for x in (.5, 2.3): m.beam((x, .035, 3.35), (x, 1.84, 3.35), .045, "graphite"); m.box((x - .03, .035, 3.12), (x + .03, .08, 3.58), .01, "graphite")
    m.beam((.45, 1.84, 3.35), (2.35, 1.84, 3.35), .045, "graphite")
    for i in range(5):
        x = .74 + i * .33; c = ("cloth_green", "sail", "cloth_blue", "cloth_green", "sail")[i]; m.box((x - .012, 1.70, 3.34), (x + .012, 1.86, 3.36), .003, "gunmetal")
        def cape(u, v, x=x, i=i): a = u * math.tau; w = .05 + .10 * min(1, v * 5) ** .5 + .035 * v; return (x + w * math.cos(a) * (.9 + .1 * math.sin(3 * a + i)), 1.72 - (1.02 + .06 * (i % 3)) * v, 3.35 + (w * 1.05 + .012 * math.sin(5 * a + i) * v) * math.sin(a))
        m.sheet(cape, 14, 5, c, .9, 1.05); m.plate((x - .035, 1.36, 3.35 - .175), (x + .035, 1.43, 3.35 - .150), "n", "shell", .015)
    t.when("net_loft 2"); m = t.m                                     # a tailor's dummy with a vest on it
    facet(m, (2.15, .035, 2.35), "y", [(0, 0), (0, .21), (.035, .21), (.05, .19), (.05, 0)], "graphite"); m.lathe((2.15, .085, 2.35), "y", [(0, .035), (.07, .035), (.07, .022), (.94, .022)], 14, "gunmetal"); torso(m, 2.15, .085, 2.35); t.prop("stage-03/vest_50", 2.15, .085, 2.35); t.solid((1.9, 0, 2.1), (2.4, 1.8, 2.6))
    t.when("net_loft 3"); t.prop("env/town_net_rack", -2.3, .035, 1.35, 90, solid=(.6, 1.9, 2.4)); t.prop("env/town_boots", .6, .035, 2.9, 170); t.prop("env/town_boots", 1.05, .035, 2.95, 190)
    t.when("")
    t.person("netmaker", -1.2, 2.6, 0, "bench", y=.035, role="net_loft"); t.place("net_loft", "Net loft", "Workshops", (0, 0, -.9), (.8, 1.75, .3), (-.9, 1.3, 3.0), 2.6, "net_loft")


def drum(m, x0, y, z, long, r, back=(0, 6)):
    """A drum of cable along x with a half cover of plates over it, open to the room. back: which of twelve parts of the circle are covered."""
    m.lathe((x0, y, z), "x", [q for i in range(int(long / .052)) for q in ((i * .052, r * .62), (i * .052 + .026, r * .68))], 22, "gunmetal")
    for k in (0, long - .03): facet(m, (x0 + k, y, z), "x", [(0, 0), (0, r), (.03, r), (.03, 0)], "graphite", 12)
    for i in range(*back):
        a, b = (i * 30 - 45) * math.pi / 180, (i * 30 - 15) * math.pi / 180; R = r + .07; p = lambda x, c, R: (x, y + R * math.sin(c), z + R * math.cos(c)); o = (0, math.sin((a + b) / 2), math.cos((a + b) / 2)); n = 2
        m.face([p(x0 - .02, a, R - .02), p(x0 + long + .02, a, R - .02), p(x0 + long + .02, b, R - .02), p(x0 - .02, b, R - .02)], np.negative(o), "graphite")
        for j in range(n): u, v = x0 - .02 + (long + .04) * j / n, x0 - .02 + (long + .04) * (j + 1) / n; skin(m, [p(u, a, R - .02), p(v, a, R - .02), p(v, b, R - .02), p(u, b, R - .02)], o, "shell_green" if (i, j) == (4, 1) else "shell_old" if (i * 3 + j) % 7 == 2 else "shell", .008, .025, .05)


def winch_room(t):
    room(t, 5.6, "shell_green", "winch_room"); m = t.m
    # The town's winch: a drum of cable under its cover, its motor, and hooks from the deck above
    for k in (-1, 1): x = -1.0 + k * .78; m.box((x - .07, .035, 2.45), (x + .07, .16, 3.65), .03, "graphite"); m.prism([(2.55, .16), (3.6, .16), (3.3, 1.12), (2.8, 1.12)], "x", x - .055, x + .055, "graphite"); facet(m, (x - .08, .95, 3.05), "x", [(0, 0), (0, .16), (.16, .16), (.16, 0)], "gunmetal")
    drum(m, -1.70, .95, 3.05, 1.40, .55)
    m.lathe((-.16, .95, 3.05), "x", [(0, .09), (.10, .09)], 14, "gunmetal"); facet(m, (-.06, .95, 3.05), "x", [(0, 0), (0, .26), (.05, .30), (.20, .30), (.20, .27)], "graphite"); facet(m, (.14, .95, 3.05), "x", [(0, .24), (.02, .29), (.36, .29), (.42, .23), (.42, 0)], "shell"); m.box((-.05, .035, 2.8), (.5, .72, 3.3), .03, "graphite"); m.plate((-.03, .10, 2.775), (.48, .66, 2.80), "n", "shell", .08, slits=3)
    m.beam((-.02, .70, 2.72), (-.02, 1.28, 2.72), .035, "graphite"); m.plate((-.19, 1.22, 2.69), (.15, 1.46, 2.73), "s", "shell", .04, back=True); m.plate((-.165, 1.245, 2.678), (.125, 1.435, 2.691), "n", "glass", .03); bars(m, -.13, .02, 1.28, 2.676, .11, 8, 4); m.box((.05, 1.28, 2.672), (.09, 1.292, 2.677), .001, "mark_light"); t.solid((-1.9, 0, 2.35), (.55, 1.6, 3.7))
    for x, z in ((1.3, 2.6), (2.1, 3.1)):
        m.tube([(x, 5.0, z), (x, 2.75, z)], .010, 5, "gunmetal"); m.box((x - .09, 2.50, z - .06), (x + .09, 2.78, z + .06), .035, "shell", skip=""); m.box((x - .095, 2.60, z - .065), (x + .095, 2.63, z + .065), .004, "graphite", skip=""); m.tube([(x, 2.50, z), (x + .01, 2.44, z), (x + .07, 2.37, z), (x + .07, 2.29, z), (x, 2.25, z), (x - .07, 2.29, z), (x - .075, 2.34, z)], .018, 6, "gunmetal")
    reel(m, (1.5, .035, 1.4), .36, .30, "y", "shell"); reel(m, (2.2, .035, 2.0), .29, .24, "y", "shell_old")
    # A guide wheel for the cable, in its fork
    m.box((1.1, .035, 3.25), (2.3, .12, 3.85), .03, "graphite")
    for z in (3.36, 3.70): m.prism([(1.3, .12), (2.1, .12), (1.82, 1.12), (1.58, 1.12)], "z", z - .025, z + .025, "graphite")
    m.lathe((1.7, .98, 3.42), "z", [(0, .20), (0, .62), (.04, .64), (.08, .52), (.14, .52), (.18, .64), (.22, .62), (.22, .20)], 28, "gunmetal"); facet(m, (1.7, .98, 3.40), "z", [(0, 0), (0, .34), (.03, .36), (.23, .36), (.23, 0)], "shell", 8); facet(m, (1.7, .98, 3.325), "z", [(0, 0), (0, .08), (.42, .08), (.42, 0)], "gunmetal")
    t.lamp(-.9, 2.5, 2.5, 4.8, 6, 6.5, kind="room")
    t.when("winch_room 1"); table(t, -2.2, 1.35, 1.0, .6, .84, 90); t.item("rocket_motor", -2.2, .84, 1.1); t.item("tools", -2.2, .84, 1.6)
    t.when("winch_room 2"); m = t.m; m.push(2.15, .035, 2.95, 0)       # a pump that keeps the bilge dry
    m.box((-.55, 0, -.42), (.50, .10, .45), .03, "graphite"); m.box((-.42, .10, -.30), (.36, .95, .34), .06, "graphite"); m.plate((-.38, .14, -.33), (.32, .52, -.30), "n", "shell_green", .09, slits=3, screws=True); m.plate((-.38, .54, -.33), (.32, .92, -.30), "n", "shell", .09)
    m.plate((-.22, .62, -.345), (.10, .84, -.328), "n", "glass", .03); bars(m, -.18, .02, .66, -.347, .12, 10, 6); m.box((.05, .66, -.351), (.07, .68, -.346), .001, "mark_light"); facet(m, (0, .95, .02), "y", [(0, .26), (.02, .29), (.46, .29), (.54, .22), (.54, 0)], "shell"); facet(m, (0, 1.12, .02), "y", [(0, .285), (0, .30), (.05, .30), (.05, .285)], "graphite")
    for k in (-1, 1): m.tube([(k * .30, .30, -.05), (k * .47, .32, -.05), (k * .50, .55, 0), (k * .50, 1.3, .10), (k * .42, 1.62, .18), (k * .42, 2.3, .45)], .05, 10, "rubber"); facet(m, (k * .33 - .05, .30, -.05), "x", [(0, 0), (0, .085), (.10, .085), (.10, 0)], "gunmetal")
    m.pop(); t.solid((1.6, .3, 2.8), (2.8, 2.1, 3.8))
    t.when("winch_room 3"); m = t.m                                   # a second drum, up on the wall
    drum(m, -1.65, 2.35, 3.55, 1.3, .27); [m.box((x - .04, 2.05, 3.3), (x + .04, 2.62, 4.02), .02, "graphite", skip="") for x in (-1.74, -.26)]
    t.when("")
    t.person("winchman", .95, 2.35, 60, "stand", y=.035, role="winch_room"); t.place("winch_room", "Winch room", "Workshops", (0, 0, -.9), (-.5, 1.75, .1), (.75, 1.25, 2.9), 2.6, "winch_room")


def cabinet(m, w, h, d, seed=1):
    """Machines behind dark glass, its foot in the middle at the origin, its front to -z."""
    m.box((-w / 2 + .02, 0, -d / 2 + .02), (w / 2 - .02, h, d / 2), .03, "graphite")
    for f, a, b in (("w", -w / 2, -w / 2 + .025), ("e", w / 2 - .025, w / 2)): m.plates((a, .08, -d / 2 + .04), (b, h - .05, d / 2 - .02), f, 1, 2, seed=seed, thick=.02, frame=None, rows=(1, .7))
    m.plate((-w / 2, .06, -d / 2 - .01), (w / 2, .52, -d / 2 + .02), "n", "shell", .09, slits=3, screws=True); m.plate((-w / 2, h - .20, -d / 2 - .01), (w / 2, h - .02, -d / 2 + .02), "n", "shell_green", .06); m.plate((-w / 2, h - .02, -d / 2), (w / 2, h + .02, d / 2), "u", "shell", .05)
    n = max(1, round(w / .6)); r = random.Random(seed)
    for i in range(n):
        x0, x1 = -w / 2 + w * i / n + .02, -w / 2 + w * (i + 1) / n - .02; z = -d / 2; m.plate((x0, .55, z - .005), (x1, h - .23, z + .02), "n", "glass", .05); rows = int((h - .95) / .15)
        for j in range(rows):
            y = .66 + j * .15; m.box((x0 + .05, y - .035, z - .009), (x1 - .05, y - .030, z - .004), .001, "gunmetal")
            for q in range(r.randint(2, 4)): u = x0 + .07 + q * .028; m.box((u, y + .02, z - .010), (u + .012, y + .032, z - .004), .001, "mark_light" if r.random() < .25 else "light")


def radio_room(t):
    room(t, 5.6, "shell_green", "radio_room"); m = t.m
    m.box((-2.56, .76, 3.24), (1.36, .815, 3.97), .008, "graphite", skip=""); m.plate((-2.6, .81, 3.2), (1.4, .84, 4.0), "u", "shell", .09); m.strip((-2.45, .757, 3.28), (1.25, .757, 3.28), "d", .016)
    for x in (-2.50, -1.45, -.15, 1.30): m.box((x - .03, 0, 3.32), (x + .03, .77, 3.95), .01, "graphite")
    m.plates((-2.47, .10, 3.36), (-1.48, .74, 3.40), "n", 2, 1, mats=("shell", "shell_old"), seed="desk", cut=.07); m.plates((-.12, .10, 3.36), (1.27, .74, 3.40), "n", 3, 1, mats=("shell", "shell", "shell_green"), seed="desk2", cut=.07); t.solid((-2.7, 0, 3.15), (1.45, .9, 4.1))
    # The big set: a bank of dark displays, and keys before it
    m.box((-1.68, .84, 3.56), (.08, 1.66, 3.95), .05, "graphite"); m.plate((-1.70, .87, 3.52), (.10, 1.69, 3.57), "n", "shell", .12, screws=True)
    m.plate((-1.13, .98, 3.505), (-.47, 1.60, 3.525), "n", "glass", .05); bars(m, -1.06, -.54, 1.29, 3.503, .22, 24, 2); bars(m, -1.06, -.54, 1.05, 3.503, .12, 24, 5, "mark_light"); m.box((-1.06, 1.225, 3.500), (-.54, 1.229, 3.504), .001, "gunmetal")
    for x in (-1.40, -.20):
        m.sign("dial", (x, 1.40, 3.51), .34, thick=.02); m.plate((x - .19, .96, 3.505), (x + .19, 1.18, 3.525), "n", "graphite", .03)
        for i in range(4): facet(m, (x - .13 + i * .087, 1.11, 3.506), "z", [(0, .026), (-.025, .022), (-.025, 0)], "gunmetal", 8); m.box((x - .14 + i * .087, 1.00, 3.498), (x - .12 + i * .087, 1.02, 3.506), .001, "light" if i % 3 else "mark_light")
    m.prism([(3.24, .84), (3.53, .84), (3.53, 1.07), (3.47, 1.07), (3.24, .89)], "x", -1.24, -.36, "graphite"); k = lambda x, s: (x, .89 + .18 * s, 3.24 + .23 * s)
    for i in range(12):                                                # keys on a slope, and two dials above them where the hand is
        for j in range(3): x = -1.20 + i * .067; a, b = .06 + j * .18, .06 + j * .18 + .17; skin(m, [k(x, a), k(x + .066, a), k(x + .066, b), k(x, b)], (0, 1, -.7), "mark" if (i, j) == (11, 2) else "shell", .003, .008, .008)
    for x in (-1.12, -.96, -.80, -.64, -.48): facet(m, (x, 1.025, 3.44), "z", [(0, .034), (-.045, .028), (-.045, 0)], "gunmetal", 10)
    m.sign("chart", (-1.9, 2.05, 3.98), 1.25); m.sign("tides", (.62, 2.0, 3.98), .72); t.prop("env/town_radio", .55, .84, 3.65, 175); t.item("books", 1.1, .84, 3.7, scale=1.3); t.item("ledger_page", -1.9, .84, 3.5); t.prop("env/town_kettle", -2.25, .84, 3.65, 200)
    m.tube([(-.35, 1.66, 3.8), (-.3, 3.2, 3.85), (-.2, HIGH, 3.9)], .014, 6, "rubber"); m.tube([(.05, 1.0, 3.85), (.15, .87, 3.86), (.4, .86, 3.8)], .010, 5, "rubber")
    t.prop("env/town_stool", -.8, .035, 2.78, 0); t.lamp(-.6, 2.45, 2.9, 4.8, 5.5, 6.5, kind="room")
    t.when("radio_room 1"); m = t.m; m.push(2.1, .035, 3.5); cabinet(m, 1.2, 2.05, .8, 3); m.pop(); t.solid((1.5, .13, 3.1), (2.7, 2.23, 3.9))
    t.when("radio_room 2"); m = t.m; m.sign("map", (.0, 2.58, 3.97), 1.0)
    m.push(2.2, .035, 1.6, 90); m.box((-.86, 0, -.10), (.86, .10, .34), .03, "graphite"); m.box((-.84, .10, -.02), (.84, .74, .36), .02, "graphite"); m.plates((-.86, .13, -.06), (.86, .72, -.02), "n", 3, 1, mats=("shell", "shell", "shell_green"), seed="test", cut=.08); m.plate((-.90, .74, -.38), (.90, .78, .40), "u", "shell", .09); [m.beam((x, .74, -.32), (x, .12, -.04), .05, "graphite") for x in (-.8, .8)]      # a desk to try radios on
    m.prism([(.05, .78), (.38, .78), (.38, 1.22), (.22, 1.22)], "x", -.82, .82, "graphite")
    for i in range(3): x = -.80 + i * .54; q = [(x, .80, .05), (x + .52, .80, .05), (x + .52, 1.20, .212), (x, 1.20, .212)]; skin(m, q, (0, .3, -1), "shell", .008, .016, .05); c = np.mean(q, 0); skin(m, [c + (np.array(p) - c) * .78 for p in q], (0, .3, -1), "glass", 0, .022, .04)
    t.item("wiring", 2.0, .815, 1.15); t.item("tools", 1.98, .815, 2.1); m.pop(); t.solid((1.7, .13, .7), (2.6, 1.33, 2.5))
    t.when("radio_room 3"); m = t.m; m.push(-2.35, .035, 1.7, -90)     # tides and water, on a stand
    for x in (-.55, .55): m.box((x - .04, 0, -.18), (x + .04, .07, .18), .015, "graphite"); m.beam((x, .05, .02), (x, 1.80, .02), .055, "graphite")
    m.plate((-.76, .52, -.05), (.76, 1.86, .05), "n", "shell", .12, screws=True, back=True); m.plate((-.71, .57, -.062), (.71, 1.81, -.045), "n", "glass", .09); m.sign("tides", (-.33, 1.20, -.07), .60, thick=.012); bars(m, .08, .62, .95, -.064, .62, 20, 3); m.box((.06, .90, -.068), (.64, .905, -.062), .001, "gunmetal"); bars(m, .08, .62, .70, -.064, .14, 20, 8, "mark_light"); m.pop(); t.solid((-2.55, .13, .9), (-2.15, 2.03, 2.5))
    t.when("")
    t.person("operator", -.8, 2.80, 0, "sit_work", y=.035, role="radio_room"); t.place("radio_room", "Radio room", "Workshops", (0, 0, -.9), (.95, 1.72, .5), (-.7, 1.2, 3.2), 2.6, "radio_room")


def hull(m, x, y, z, long=4.4, open_=((2, 1),), green=(4, 2), glass=True):
    """A low sealed boat of plates on a dark frame: its keel at y, its bow to +x. open_: plates (part along, row) not on it yet, on the side to -z."""
    U = (0, .10, .34, .58, .78, .92, 1); prof = ((.12, 0), (.50, .15), (.72, .42), (.55, .62), (.22, .70))
    def at(u, j, k, s=1.0): b = max(0, (u - .30) / .70); half, up = prof[j]; w = half * (1 - .90 * b ** 2.2) * (.90 + .10 * min(1, u / .1)); return np.array((x + long * (u - .5), y + .35 * (1 - s) + (up * (1 - .38 * b ** 2) + .34 * b ** 2.2) * s, z + k * w * s))
    for i in range(len(U) - 1):
        a, b = U[i], U[i + 1]
        for k in (-1, 1):
            for j in range(4):
                o = (0, (-1, -.6, .8, 1.4)[j], k); m.face([at(a, j, k, .975), at(b, j, k, .975), at(b, j + 1, k, .975), at(a, j + 1, k, .975)], o, "graphite")
                if k < 0 and (i, j) in open_:                          # ribs and wiring where a plate is off
                    for u in (.25, .5, .75): c = a + (b - a) * u; m.beam(at(c, j, k, .985), at(c, j + 1, k, .985), .022, "gunmetal")
                    m.tube([(at(a, j, k, .99) * .5 + at(a, j + 1, k, .99) * .5), (at(b, j, k, .99) * .4 + at(b, j + 1, k, .99) * .6)], .012, 6, "rubber"); continue
                mat = "shell_green" if (i, j) == green or (i, j) == (0, 2) else "shell_old" if (i * 5 + j * 3 + (k > 0)) % 6 == 1 else "shell"; skin(m, [at(a, j, k), at(b, j, k), at(b, j + 1, k), at(a, j + 1, k)], o, mat, .009, .014, .06, (1, 0, 0, 1) if (i + j) % 3 else (0, 1, 1, 0))
        for j, o in ((4, 1), (0, -1)):
            q = [at(a, j, -1), at(b, j, -1), at(b, j, 1), at(a, j, 1)]; m.face([p - (0, .012 * o, 0) for p in q], (0, o, 0), "graphite"); lid = j == 4 and i in (2, 3) and glass
            if not lid: skin(m, q, (0, o, 0), "shell", .009, .014, .05)
    if glass:                                                          # a low dark window over where one sits
        a, b, c, d = U[2], U[2] + .06, U[4] - .12, U[4]; up = np.array((0, .15, 0)); T = lambda u, k, h: at(u, 4, k) + up * h - (0, 0, .05 * k * h); m.face([T(a, -1, 0), T(b, -1, 1), T(b, 1, 1), T(a, 1, 0)], (-1, 1, 0), "graphite"); m.face([T(b, -1, 1), T(c, -1, 1), T(c, 1, 1), T(b, 1, 1)], (0, 1, 0), "glass"); m.face([T(c, -1, 1), T(d, -1, 0), T(d, 1, 0), T(c, 1, 1)], (1, 1, 0), "glass")
        for k in (-1, 1): m.face([T(a, k, 0), T(d, k, 0), T(c, k, 1), T(b, k, 1)], (0, .3, k), "glass"); m.beam(T(b, k, 1), T(c, k, 1), .025, "graphite"); m.beam(T(c, k, 1), T(d, k, 0), .025, "graphite")
    for u, o in ((0, -1), (1, 1)): p = [at(u, j, k) for k, js in ((-1, range(5)), (1, range(4, -1, -1))) for j in js]; m.face(p, (o, 0, 0), "graphite"); c = np.mean(p, 0); m.face([c + (q - c) * .82 + (o * .015, 0, 0) for q in p], (o, 0, 0), "shell")


def boathouse(t):
    room(t, 7.6, "shell", "boathouse"); m = t.m
    # The boat they are building, on its cradle; one plate is still off
    hull(m, 0, .66, 2.52)
    for x in (-1.25, .95):
        m.box((x - .09, .035, 1.92), (x + .09, .10, 3.18), .02, "graphite"); m.box((x - .05, .56, 2.25), (x + .05, .66, 2.85), .015, "graphite", skip=""); m.box((x - .06, .655, 2.40), (x + .06, .675, 2.70), .004, "rubber")
        for k in (-1, 1): m.beam((x, .08, 2.55 + k * .50), (x, .62, 2.55 + k * .22), .07, "graphite"); m.beam((x, .60, 2.55 + k * .24), (x, .82, 2.55 + k * .60), .06, "graphite"); m.box((x - .06, .035, 2.55 + k * .55 - .06), (x + .06, .13, 2.55 + k * .55 + .06), .01, "gunmetal")
    m.box((-1.25, .06, 2.51), (.95, .10, 2.59), .01, "graphite"); t.solid((-2.3, 0, 1.8), (2.25, 1.6, 3.3))
    # Plates for it, on a rail along the back wall, and what else hangs there
    m.box((-1.6, 2.30, 3.92), (1.7, 2.37, 4.02), .01, "graphite", skip=""); m.strip((-1.5, 2.296, 3.95), (1.6, 2.296, 3.95), "d", .016)
    for x, w, h, k in ((-1.45, .62, .52, "shell"), (-.72, .50, .66, "shell_green"), (-.10, .70, .46, "shell"), (.74, .42, .60, "shell_old"), (1.24, .36, .50, "shell")): m.plate((x, 2.28 - h, 3.90), (x + w, 2.27, 3.93), "n", k, .10, slits=3 * (w > .6), back=True); m.box((x + w / 2 - .03, 2.22, 3.885), (x + w / 2 + .03, 2.32, 3.93), .004, "gunmetal")
    collar(m, 2.6, 2.0, 3.92, .28, .10); reel(m, (-3.1, .035, 1.0), .34, .28, "y", "shell"); canister(m, 3.3, .035, 1.05, .86, .30, "shell_green", 30); crate(m, -3.2, .035, 3.5, .7, .42, .5, 4); t.lamp(-.2, 2.8, 1.5, 4.8, 5, 7.5, kind="room")
    t.when("boathouse 2"); m = t.m                                    # a motor for it: a closed pod on an arm
    m.box((-2.50, 1.02, 2.40), (-2.20, 1.42, 2.70), .06, "shell", skip=""); m.box((-2.52, 1.16, 2.38), (-2.18, 1.19, 2.72), .004, "graphite", skip=""); m.box((-2.44, .58, 2.49), (-2.30, 1.03, 2.61), .03, "graphite", skip=""); facet(m, (-2.62, .50, 2.55), "x", [(0, 0), (0, .05), (.10, .09), (.36, .09), (.44, .04), (.44, 0)], "shell")
    facet(m, (-2.62, .50, 2.55), "x", [(0, .155), (0, .18), (.13, .18), (.13, .155), (0, .155)], "graphite", 12); [m.beam((-2.55, .50, 2.55), (-2.55, .50 + .16 * math.cos(a), 2.55 + .16 * math.sin(a)), .02, "gunmetal") for a in (0, 2.09, 4.18)]
    t.when("boathouse 3"); m = t.m                                    # the next one, bare in places, up out of the way
    hull(m, .4, 3.05, 3.2, 3.8, ((1, 1), (2, 1), (3, 2), (2, 2)), (3, 1), False)
    for x in (-.7, 1.4): m.tube([(x, 5.0, 3.2), (x, 3.9, 3.2)], .012, 5, "gunmetal"); m.box((x - .03, 3.88, 2.55), (x + .03, 3.93, 3.85), .008, "graphite", skip=""); m.box((x - .03, 3.00, 2.55), (x + .03, 3.04, 3.85), .008, "graphite", skip=""); [m.box((x - .02, 3.02, z - .01), (x + .02, 3.90, z + .01), .003, "graphite", skip="") for z in (2.54, 3.86)]
    t.when("")
    t.person("boatman", .9, 1.35, 0, "sand", y=.035, role="boathouse"); t.place("boathouse", "Boathouse", "Workshops", (0, 0, -.9), (2.3, 1.75, -.2), (.1, 1.1, 2.5), 3.2, "boathouse")
