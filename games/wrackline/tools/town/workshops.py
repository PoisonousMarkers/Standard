"""The workshops, and what each level adds to them."""
from parts import *  # noqa: F403


def gun_bench(t):
    room(t, 5.6, "shell", "gun_bench"); m = t.m
    t.prop("props/home_gun_bench", -1.15, .035, 3.45, 180, solid=(2.3, 1.05, .85)); t.prop("props/home_upgrade_table", 1.45, .035, 3.45, 180, solid=(1.8, 1, .8))
    t.prop("stage-03/halyard", -1.2, 1.09, 3.35, 90, (0, 90)); m.box((-1.9, 1.036, 3.12), (-.5, 1.043, 3.56), .002, "cloth_green")
    t.prop("env/town_stool", -.1, .035, 2.4, 20); t.lamp(-1.1, 2.35, 3.0, 4.8, 5.5, 6, kind="room"); t.lamp(1.4, 2.35, 3.0, 4.8, 5.5, 6, kind="room"); crate(m, -2.35, .035, 1.4, .6, .36, .42, 90, "green"); crate(m, -2.35, .395, 1.4, .6, .36, .42, 86, "green")
    t.when("gun_bench 2"); m = t.m                                    # a drill, and drawers for sights and magazines
    m.box((2.15, .035, 1.15), (2.7, .30, 1.75), .03, "hull_green"); m.lathe((2.5, .3, 1.45), "y", [(0, .06), (1.35, .06)], 14, "zinc"); m.box((2.15, 1.35, 1.27), (2.68, 1.72, 1.63), .05, "hull_green"); m.lathe((2.24, 1.0, 1.45), "y", [(0, .012), (.12, .02), (.35, .035)], 10, "zinc")
    m.lathe((2.3, .82, 1.45), "y", [(0, .02), (0, .17), (.04, .17), (.04, 0)], 18, "iron"); t.solid((2.1, 0, 1.1), (2.7, 1.8, 1.8)); shelf(m, -2.6, -.2, 2.35, 4.02, .3)
    for i in range(6): m.box((-2.5 + i * .37, 2.385, 3.76), (-2.17 + i * .37, 2.60, 3.99), .01, "green"); m.box((-2.38 + i * .37, 2.46, 3.745), (-2.29 + i * .37, 2.49, 3.765), .004, "brass")
    t.when("gun_bench 3"); m = t.m                                    # a lathe, for barrels
    m.box((-2.72, .035, 1.95), (-2.15, .7, 2.95), .03, "hull_green"); m.lathe((-2.43, .95, 1.98), "z", [(0, 0), (0, .2), (.32, .2), (.32, .06), (.36, .06), (.36, 0)], 18, "hull_green"); m.tube([(-2.43, .95, 2.3), (-2.43, .95, 2.85)], .025, 10, "zinc"); m.box((-2.52, .7, 2.78), (-2.33, 1.02, 2.93), .02, "iron"); m.box((-2.6, .7, 1.95), (-2.26, .78, 2.95), .01, "zinc"); t.solid((-2.75, 0, 1.9), (-2.1, 1.2, 3))
    t.when("")
    t.person("smith", -1.15, 2.62, 0, "bench", y=.035, role="gun_bench")
    t.place("gun_bench", "Gun bench", "Build", (0, 0, -.9), (.75, 1.75, .35), (-1.0, 1.25, 3.1), 2.6, "gun_bench"); t.place("upgrade_table", "Gun levels", "Upgrades", (1.45, 0, 1.6), (.35, 1.72, 1.35), (1.4, 1.05, 3.4), 1.5, "")


def net_loft(t):
    room(t, 5.6, "shell", "net_loft"); m = t.m
    for k, (x0, x1, y, z) in enumerate(((-2.6, 1.4, 4.35, 1.2), (-1.0, 2.6, 4.5, 2.4))):               # nets drying under the deck above
        n = 12
        for i in range(n + 1):
            u = i / n; m.tube([(x0 + (x1 - x0) * u, y - .95 * math.sin(math.pi * v) * (.7 + .3 * math.sin(u * 5 + k)) - .1, z + (v - .5) * 1.5) for v in np.linspace(0, 1, 9)], .006, 3, "leaf")
        for j in range(9):
            v = j / 8; m.tube([(x0 + (x1 - x0) * u, y - .95 * math.sin(math.pi * v) * (.7 + .3 * math.sin(u * 5 + k)) - .1, z + (v - .5) * 1.5) for u in np.linspace(0, 1, 13)], .006, 3, "leaf")
    table(t, -1.2, 3.3, 2.4, .9, .84); m.lathe((-2.2, .93, 3.35), "x", [(0, 0), (0, .09), (1.1, .09), (1.1, 0)], 14, "cloth_green"); m.lathe((-2.15, .92, 3.12), "x", [(0, 0), (0, .08), (1.0, .08), (1.0, 0)], 14, "sail")
    m.box((-.85, .84, 3.05), (-.15, .855, 3.6), .004, "cloth_blue"); t.prop("props/bandage_roll", -.45, .92, 3.5, 20); t.prop("props/bandage_roll", -.28, .92, 3.42, 60); t.prop("env/prop_net_heap", 1.9, .2, 1.3, 30)
    shelf(m, -.1, 2.7, 1.5, 4.02, .4); shelf(m, -.1, 2.7, 2.05, 4.02, .4)
    for i in range(9): m.lathe((.12 + (i % 5) * .5, 1.62 + .55 * (i // 5), 3.66), "z", [(0, 0), (0, .085), (.33, .085), (.33, 0)], 12, ["cloth_green", "sail", "cloth_blue", "cloth_straw", "cloth_red"][(i * 2) % 5])
    t.prop("env/town_stool", -.25, .035, 2.35, 15); t.lamp(-.3, 2.5, 2.5, 4.8, 4.2, 6.5, kind="room")
    t.when("net_loft 1"); t.prop("env/hall_oilskins", 1.4, .13, 3.35, 180)
    t.when("net_loft 2"); m = t.m                                     # a tailor's dummy with a vest on it
    m.lathe((2.15, .035, 2.35), "y", [(0, 0), (0, .2), (.02, .205), (.035, .19), (.05, .035), (.12, .028), (.40, .022), (.44, .032), (.48, .022), (.99, .022)], 22, "wood"); torso(m, 2.15, .085, 2.35); t.prop("stage-03/vest_50", 2.15, .085, 2.35); t.solid((1.9, 0, 2.1), (2.4, 1.8, 2.6))
    t.when("net_loft 3"); t.prop("env/town_net_rack", -2.3, .035, 1.35, 90, solid=(.6, 1.9, 2.4)); t.prop("env/town_boots", .6, .035, 2.9, 170); t.prop("env/town_boots", 1.05, .035, 2.95, 190)
    t.when("")
    t.person("netmaker", -1.2, 2.6, 0, "bench", y=.035, role="net_loft"); t.place("net_loft", "Net loft", "Workshops", (0, 0, -.9), (.8, 1.75, .3), (-.9, 1.3, 3.0), 2.6, "net_loft")


def winch_room(t):
    room(t, 5.6, "shell_green", "winch_room"); m = t.m
    # The town's winch: a drum of cable, its motor, and hooks from the deck above
    for k in (-1, 1): m.box((-1.0 + k * .78 - .08, .035, 2.4), (-1.0 + k * .78 + .08, 1.05, 3.6), .05, "slate"); m.lathe((-1.0 + k * .68, .95, 3.0), "x", [(-.05, 0), (-.05, .62), (.05, .62), (.05, 0)], 30, "hull_green")
    m.lathe((-1.65, .95, 3.0), "x", [(0, .30), (1.3, .30)], 24, "iron")
    for i in range(20): m.ring((-1.62 + i * .065, .95, 3.0), .34, .032, "x", "rope", 24, 6)
    m.lathe((-.16, .95, 3.0), "x", [(0, .10), (.12, .10), (.12, .22), (.62, .22), (.66, .18), (.66, 0)], 20, "hull_green"); m.box((-.05, .035, 2.8), (.5, .75, 3.2), .03, "slate"); t.solid((-1.9, 0, 2.35), (.55, 1.6, 3.7))
    for x, z in ((1.3, 2.6), (2.1, 3.1)): m.tube([(x, 5.0, z), (x, 2.55, z)], .010, 5, "zinc"); m.tube([(x, 2.55, z), (x + .05, 2.45, z), (x + .07, 2.34, z), (x, 2.28, z), (x - .06, 2.33, z)], .018, 6, "zinc")
    m.coil((1.5, .035, 1.4), .32, .028, 5, 2); m.coil((2.2, .035, 2.0), .26, .022, 5, 2); t.prop("env/hall_sheave", 1.7, .1, 3.5, 185); t.lamp(-.9, 2.5, 2.5, 4.8, 6, 6.5, kind="room")
    t.when("winch_room 1"); table(t, -2.2, 1.35, 1.0, .6, .84, 90); t.item("rocket_motor", -2.2, .84, 1.1); t.item("tools", -2.2, .84, 1.6)
    t.when("winch_room 2"); t.prop("env/hall_drain_pump", 2.2, .3, 3.3, 180, solid=(1.2, 1.8, 1))
    t.when("winch_room 3"); m = t.m
    m.lathe((-1.65, 2.35, 3.55), "x", [(0, .16), (1.3, .16)], 18, "iron"); [m.ring((-1.6 + i * .065, 2.35, 3.55), .19, .03, "x", "rope", 18, 6) for i in range(19)]; [m.box((x - .04, 2.1, 3.3), (x + .04, 2.6, 4.02), .01, "slate") for x in (-1.72, -.28)]
    t.when("")
    t.person("winchman", .95, 2.35, 60, "stand", y=.035, role="winch_room"); t.place("winch_room", "Winch room", "Workshops", (0, 0, -.9), (-.5, 1.75, .1), (.75, 1.25, 2.9), 2.6, "winch_room")


def radio_room(t):
    room(t, 5.6, "shell_green", "radio_room"); m = t.m
    m.plank((-2.6, .78, 3.2), (1.4, .84, 4.0), "wood", "x"); [m.plank((x - .04, 0, 3.25), (x + .04, .78, 3.95), "wood", "y") for x in (-2.55, -.6, 1.35)]; t.solid((-2.7, 0, 3.15), (1.45, .9, 4.1))
    # The big set
    m.box((-1.5, .84, 3.42), (-.1, 1.55, 3.95), .05, "white"); m.box((-1.43, .92, 3.40), (-.17, 1.47, 3.43), .01, "slate")
    for x in (-1.2, -.78): m.sign("dial", (x, 1.28, 3.39), .26, thick=.012)
    for i in range(6): m.lathe((-1.3 + i * .2, 1.0, 3.40), "z", [(0, .03), (-.035, .026), (-.035, 0)], 12, "cloth_green" if i == 2 else "black")
    for i in range(9): m.box((-.52 + i * .035, 1.1, 3.39), (-.505 + i * .035, 1.42, 3.402), .001, "black")
    for i in range(4): m.lathe((-1.3 + i * .06, 1.09, 3.40), "z", [(0, .01), (-.008, 0)], 8, "bulb")
    m.sign("chart", (-1.9, 2.05, 3.98), 1.25); m.sign("tides", (.62, 2.0, 3.98), .72); t.prop("env/town_radio", .55, .84, 3.65, 175); t.item("books", 1.1, .84, 3.7, scale=1.3); t.item("ledger_page", -1.9, .84, 3.5); t.prop("env/town_kettle", -2.25, .84, 3.65, 200)
    m.tube([(-.35, 1.55, 3.8), (-.3, 3.2, 3.85), (-.2, HIGH, 3.9)], .010, 5, "zinc"); m.tube([(-.2, 1.5, 3.9), (.1, 1.2, 3.97), (.5, 1.35, 3.97)], .010, 5, "black")
    t.prop("env/town_stool", -.8, .035, 2.78, 0); t.lamp(-.6, 2.45, 2.9, 4.8, 5.5, 6.5, kind="room")
    t.when("radio_room 1"); t.prop("env/hall_switch_cabinet_a", 2.1, .13, 3.5, 180, solid=(1.2, 2.1, .8))
    t.when("radio_room 2"); m = t.m; m.sign("map", (.0, 2.58, 3.97), 1.0); t.prop("env/hall_test_desk", 2.15, .13, 1.6, -90, solid=(.9, 1.2, 1.8))
    t.when("radio_room 3"); t.prop("env/hall_tide_board", -2.35, .13, 1.7, 90, solid=(.4, 1.9, 1.6))
    t.when("")
    t.person("operator", -.8, 2.80, 0, "sit_work", y=.035, role="radio_room"); t.place("radio_room", "Radio room", "Workshops", (0, 0, -.9), (.95, 1.72, .5), (-.7, 1.2, 3.2), 2.6, "radio_room")


def boathouse(t):
    m = t.m; w = 7.6; a = w / 2
    m.plank((-a, 0, 4.04), (a, 3.0, 4.1), "green", "y"); t.solid((-a, 0, 4), (a, 3, 4.4)); m.sign("boathouse", (0, 3.42, .02), 1.7, thick=.05); m.plank((-a - .2, 3.0, 0), (a + .2, 3.17, .18), "wood", "x")
    for k in (-1, 1): m.plank((k * a - .07, 0, .02), (k * a + .07, 3.15, .16), "wood", "y"); m.beam((k * a, 2.4, .09), (k * (a - .6), 3.02, .09), .07); m.plank((k * a - .03, 0, 1.6), (k * a + .03, 2.4, 4.1), "green", "y"); t.solid((k * a - .1, 0, 0), (k * a + .1, 2.5, 4.3))
    # A boat on trestles, planked by hand
    def hull(u, v, off=0.0):                                          # u along, v from the keel up over one side to the other
        bow = max(0.0, (u - .35) / .65); half = .72 * (1 - bow ** 2.6) * (.86 + .14 * min(1, u / .3)) - off; s = 2 * v - 1; top = .62 + .22 * bow ** 2; k = abs(s) ** .55
        return (-2.2 + 4.4 * u, .72 + (off) + (top - off) * abs(s) ** 1.7 + .16 * bow ** 3, 2.55 + math.copysign(half * k, s))
    m.sheet(lambda u, v: hull(u, v), 22, 14, "sail", 4.4, 2.2)
    for v in (0, 1): m.tube([hull(u, v) for u in np.linspace(0, 1, 18)], .035, 6, "cloth_green")
    q = [hull(0, v) for v in np.linspace(0, 1, 13)]; c = np.mean(q, 0); [m.face([c, q[i], q[i + 1]], (-1, 0, 0), "wood") for i in range(12)]; [m.face([c, q[i], q[i + 1]], (1, 0, 0), "wood") for i in range(12)]
    for u in (.25, .55): p = hull(u, 0), hull(u, 1); m.plank((p[0][0] - .12, 1.12, p[0][2] + .06), (p[0][0] + .12, 1.155, p[1][2] - .06), "wood", "z")
    for x in (-1.2, 1.0):
        m.plank((x - .06, .56, 1.95), (x + .06, .74, 3.15), "wood", "z")
        for z in (2.05, 3.05): m.beam((x - .25, 0, z), (x, .62, z), .07); m.beam((x + .25, 0, z), (x, .62, z), .07)
    t.solid((-2.3, 0, 1.8), (2.25, 1.6, 3.3))
    for y, k in ((2.1, 1), (1.8, -1)): m.tube([(-1.3 * k, y, 3.95), (1.0 * k, y, 3.95)], .022, 8, "wood"); m.box((1.0 * k, y - .07, 3.93), (1.55 * k, y + .07, 3.96), .01, "wood" if k > 0 else "cloth_green")
    m.ring((2.6, 2.0, 3.94), .30, .065, "z", "white"); m.coil((-3.1, 0, 1.0), .30, .026, 5, 2); t.prop("env/prop_barrel_a", 3.3, .1, 1.05, 0); crate(m, -3.2, 0, 3.5, .7, .42, .5, 4); t.lamp(-.2, 2.7, 1.7, 4.8, 7, 7.5, kind="room")
    t.when("boathouse 2"); m = t.m                                    # a motor for it
    m.box((-2.52, 1.25, 2.38), (-2.22, 1.72, 2.72), .06, "white"); m.box((-2.44, .62, 2.48), (-2.32, 1.25, 2.62), .03, "slate"); m.box((-2.60, .48, 2.50), (-2.24, .62, 2.60), .03, "slate")
    t.when("boathouse 3"); t.prop("env/prop_skiff", .4, 3.3, 3.2, 90 - 90, (180, 0)); m = t.m; [m.tube([(x, 5.0, 3.2), (x, 3.4, 3.2)], .012, 5, "rope") for x in (-1.0, 1.7)]
    t.when("")
    t.person("boatman", .9, 1.35, 0, "sand", role="boathouse"); t.place("boathouse", "Boathouse", "Workshops", (0, 0, -.9), (2.3, 1.75, -.2), (.1, 1.1, 2.5), 3.2, "boathouse")
