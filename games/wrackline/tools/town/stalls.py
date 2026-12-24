"""The three traders, and the small machines and vessels they and the workshops have standing about."""
from parts import *  # noqa: F403


def skin(m, q, out, mat="shell", gap=.010, thick=.018, cut=.04, corners=(1, 0, 1, 0)):
    """A plate at any angle on the four points q, a little smaller than they are and `thick` proud of them, to the side of `out`."""
    q = [np.asarray(p, float) for p in q]; n = unit(np.cross(q[2] - q[0], q[3] - q[1])); n = n if n @ np.asarray(out, float) > 0 else -n; e = []
    for i, p in enumerate(q):
        a, b = q[i - 1] - p, q[(i + 1) % 4] - p; la, lb = np.linalg.norm(a), np.linalg.norm(b)
        if min(la, lb) < .03: return
        a, b = a / la, b / lb; p = p + (a + b) * gap; c = min(cut, .35 * la, .35 * lb); e += [p + a * c, p + b * c] if corners[i] else [p]
    top = [p + n * thick for p in e]; mid = sum(top) / len(top); m.face(top, n, mat)
    for i in range(len(e)): j = (i + 1) % len(e); m.face([e[i], e[j], top[j], top[i]], (top[i] + top[j]) / 2 - mid, mat)


def facet(m, at, axis, profile, mat="shell", sides=8, turn=.5):
    """What lathe() does, with flat sides: things here are cut, not turned. profile: (along, radius), the radius to a corner."""
    k = {"x": 0, "y": 1, "z": 2}[axis]; e = np.eye(3); A, U, V = e[k], e[(k + 1) % 3], e[(k + 2) % 3]; at = np.asarray(at, float)
    d = [U * math.cos((i + turn) * math.tau / sides) + V * math.sin((i + turn) * math.tau / sides) for i in range(sides)]
    for (a, r), (b, q) in zip(profile, profile[1:]):
        flat = abs(a - b) < 1e-6
        if flat and min(r, q) < 1e-6:                                  # a lid or a foot
            later = profile.index((a, r)) > 0; m.face([at + A * a + v * max(r, q) for v in d], A * (1 if later else -1), mat); continue
        for i in range(sides):
            v, w = d[i], d[(i + 1) % sides]; o = unit(v + w) * (b - a) - A * (q - r); p = [at + A * a + v * r, at + A * a + w * r, at + A * b + w * q, at + A * b + v * q]
            m.face(p, o, mat)


def canister(m, x, y, z, h=.86, r=.30, mat="shell", yaw=0):
    """A sealed vessel of eight plates between dark rings, for water or fuel."""
    m.push(x, y, z, yaw); facet(m, (0, 0, 0), "y", [(0, 0), (0, r * .9), (h - .03, r * .9), (h, r * .8), (h, 0)], "graphite")
    for a, b, k in ((.05, h * .46, mat), (h * .46 + .035, h - .07, "shell")): facet(m, (0, 0, 0), "y", [(a, r * .9), (a + .012, r), (b - .012, r), (b, r * .9)], k)
    facet(m, (0, h, 0), "y", [(0, .09), (.03, .09), (.045, .07), (.045, 0)], "gunmetal"); f = -r * math.cos(math.pi / 8)
    m.plate((-.07, h * .58, f - .008), (.07, h * .78, f), "n", "glass", .02); m.box((-.045, h * .64, f - .011), (.01, h * .66, f - .007), .001, "mark_light"); m.pop()


def reel(m, at, r=.2, wide=.14, axis="y", mat="shell", cable="rubber"):
    """Cable on a spool; its axis goes through `at`, the start of it."""
    facet(m, at, axis, [(0, 0), (0, r), (.018, r), (.018, r * .3)], mat); facet(m, at, axis, [(wide - .018, r * .3), (wide - .018, r), (wide, r), (wide, 0)], mat)
    n = max(3, int(wide / .035)); g = (wide - .036) / n; m.lathe(at, axis, [q for i in range(n) for q in ((.018 + g * i, r * .72), (.018 + g * (i + .5), r * .82))] + [(wide - .018, r * .72)], 18, cable)
    facet(m, at, axis, [(-.004, 0), (-.004, r * .28), (wide + .004, r * .28), (wide + .004, 0)], "gunmetal")


def collar(m, x, y, z, r=.25, w=.085):
    """A swimming collar of eight closed cells, flat to z."""
    for i in range(8):
        a, b = (i - .47) * math.tau / 8, (i + .47) * math.tau / 8; m.beam((x + r * math.cos(a), y + r * math.sin(a), z), (x + r * math.cos(b), y + r * math.sin(b), z), w, "shell_green" if i % 4 == 1 else "shell")
    facet(m, (x, y, z - .02), "z", [(0, r * .8), (0, r + w * .3), (.04, r + w * .3), (.04, r * .8)], "graphite")


def wheel(m, at, r, wide, axis="y"):
    """A machine's wheel, off its axle."""
    m.lathe(at, axis, [(0, r * .6), (0, r * .92), (wide * .14, r), (wide * .4, r), (wide * .42, r * .96), (wide * .58, r * .96), (wide * .6, r), (wide * .86, r), (wide, r * .92), (wide, r * .6)], 24, "rubber")
    facet(m, at, axis, [(wide * .2, 0), (wide * .2, r * .62), (wide * .8, r * .62), (wide * .8, 0)], "graphite"); facet(m, at, axis, [(wide * .1, 0), (wide * .1, r * .5), (wide * .9, r * .5), (wide * .9, 0)], "shell_old"); facet(m, at, axis, [(-.01, 0), (-.01, r * .16), (wide + .01, r * .16), (wide + .01, 0)], "gunmetal")


def bars(m, x0, x1, y, z, high, n, seed=1, mat="light"):
    """What a display shows: a row of thin upright lines, looking to -z."""
    r = random.Random(seed)
    for i in range(n): x = x0 + (x1 - x0) * i / (n - 1); h = high * (.12 + .88 * abs(math.sin(i * .55 + seed)) * r.uniform(.55, 1)); m.face([(x - .004, y, z), (x + .004, y, z), (x + .004, y + h, z), (x - .004, y + h, z)], (0, 0, -1), mat)


def breaker(t):
    stall(t, 6.2, "shell_old", "breaker", "cloth_blue", front="shell_old"); m = t.m
    for n, x, z in (("drover_core", -2.5, .3), ("picker_core", -2.15, .42), ("fan_motor", -1.75, .25), ("wheel_motor", -1.4, .40), ("copper_cable", 1.35, .30), ("bolts", 1.75, .38), ("shell_plate", 2.25, .28), ("wiring", 2.7, .42)): t.item(n, x, .96, z)
    # A weighing plate for scrap, with its display on an arm
    m.box((.66, .96, .12), (1.18, .985, .58), .008, "graphite", skip=""); m.plate((.69, .985, .15), (1.15, 1.005, .55), "u", "gunmetal", .05); m.beam((.92, .97, .62), (.92, 1.22, .62), .03, "graphite")
    m.plate((.72, 1.18, .585), (1.12, 1.38, .63), "s", "shell", .04, back=True); m.plate((.75, 1.205, .575), (1.09, 1.355, .586), "n", "glass", .03); bars(m, .80, .95, 1.23, .573, .09, 7, 3); m.box((.99, 1.24, .570), (1.05, 1.25, .574), .001, "mark_light")
    t.item("bolts", .92, 1.005, .34)
    shelf(m, -2.9, 2.9, 1.55, 4.02, .42); shelf(m, -2.9, 2.9, 2.2, 4.02, .36)
    row = ["fan_motor", "pump_valve", "battery", "wheel_motor", "gun_coil", "capacitor_bank", "power_cell", "copper_cable", "pulse_emitter", "rocket_motor", "camera_glass", "ceramic_plate", "shell_plate", "wiring", "battery", "fan_motor"]
    for i, n in enumerate(row):
        t.item(n, -2.65 + i % 8 * .75, 1.585 if i < 8 else 2.235, 3.82, scale=1.25)
    # A half-stripped machine behind the counter, and what came off others
    t.prop("env/old_drover_hull", -1.75, .55, 2.95, 200)
    m.box((-2.7, .46, 2.4), (-.8, .52, 3.5), .01, "graphite", skip=""); m.plate((-2.72, .52, 2.38), (-.78, .56, 3.52), "u", "shell_old", .10)
    for x in (-2.5, -1.0): m.beam((x, 0, 2.45), (x, .47, 2.72), .06, "graphite"); m.beam((x, 0, 3.45), (x, .47, 3.18), .06, "graphite"); m.box((x - .02, .2, 2.6), (x + .02, .24, 3.3), .004, "gunmetal")
    t.prop("env/old_bulwark_wheels", 1.9, .15, 3.0, 25); canister(m, 2.65, 0, 1.45, .86, .30, "shell_old", 20); t.prop("env/old_shells", 1.7, .75, 3.15, 170); t.prop("env/old_picker", -2.2, 2.6, 3.8, 15)
    m.sign("prices", (-2.55, 1.62, 1.02), .62, lean=-.08); crate(m, .55, 0, 3.5, .7, .4, .5, 8); crate(m, .6, .4, 3.5, .6, .36, .45, -10); t.item("copper_cable", .6, .5, 3.5)
    t.lamp(-.75, 2.42, .30, 3.0, 2.6, kind="stall"); t.lamp(1.5, 2.5, 2.2, 4.8, 5.5, 7, kind="stall"); t.person("breaker", -.1, 1.10, 180, "tend", role="breaker")
    t.place("breaker", "Breaker's yard", "Trade", (0, 0, -1.25), (-.3, 1.72, -1.35), (-.05, 1.40, 1.4), 3.0, "breaker")
    # Scrap in front of it
    t.solid((3.15, .12, 0), (4.35, 1.12, 1))
    for x, y, z, r, w in ((3.58, 0, .58, .40, .26), (3.62, .27, .56, .40, .24), (3.56, .52, .60, .34, .22)): wheel(m, (x, y, z), r, w)
    wheel(m, (4.02, .29, .38), .29, .2, "x"); wheel(m, (4.06, .06, .80), .24, .16)
    t.prop("env/old_gantry_wheel", -3.95, .3, .75, 90, solid=(1.1, 1.8, 1.2))


def gunsmith(t):
    stall(t, 6.0, "shell_green", "gunsmith", "cloth_green", front="shell_green"); m = t.m
    for y in (1.42, 2.02): m.box((-2.7, y, 3.90), (2.7, y + .08, 4.02), .01, "graphite"); m.strip((-2.6, y - .004, 3.93), (2.6, y - .004, 3.93), "d", .016)
    for g, x, y in (("halyard", -1.75, 2.16), ("scupper", .05, 2.16), ("sprat", 1.75, 2.18), ("longshore", -1.55, 1.56), ("windlass", .55, 1.56)):
        t.prop("stage-03/" + g, x, y, 3.84, 90)
        for d in (-.18, .2): m.beam((x + d, y - .10, 4.0), (x + d, y - .08, 3.8), .025, "gunmetal")
    t.prop("stage-03/bodkin", 1.75, 1.62, 3.84, 90); t.prop("stage-03/fid", 2.3, 1.62, 3.84, 90)
    m.plate((-2.05, .958, .1), (-.85, .966, .58), "u", "rubber", .05); t.prop("stage-03/gaff", -1.45, 1.03, .34, 90, (0, 90))
    t.prop("props/item_longshore_round", .5, .96, .3, 20); t.prop("props/item_longshore_round", .62, .96, .36, 35); t.item("gun_barrels", 1.15, .96, .36); t.item("weapon_drawing", 1.75, .96, .32, 10); t.item("tools", 2.35, .96, .4); t.item("gun_coil", -2.45, .96, .4); t.item("camera_glass", -.35, .96, .28)
    table(t, 1.7, 3.35, 2.2, .7, .86); t.item("tools", 1.0, .86, 3.4); t.item("gun_barrels", 1.6, .86, 3.4); t.item("bolts", 2.2, .86, 3.25)
    for i in range(4): crate(m, -2.35 + i % 2 * .72, (i // 2) * .34, 3.55, .64, .32, .42, 3 * i - 4, "green")
    m.sign("map", (-2.35, 1.62, 1.03), .95, lean=-.06)
    t.lamp(-.75, 2.42, .30, 3.0, 2.6, kind="stall"); t.lamp(1.5, 2.5, 2.2, 4.8, 5.5, 7, kind="stall"); t.person("gunsmith", .1, 1.10, 180, "tend", role="gunsmith")
    t.place("gunsmith", "Gunsmith", "Trade", (0, 0, -1.25), (-.2, 1.72, -1.35), (.1, 1.40, 1.4), 3.0, "gunsmith")


def chandler(t):
    stall(t, 6.0, "shell", "chandler", "cloth_straw", front="shell"); m = t.m
    for y in (1.0, 1.55, 2.1): shelf(m, -2.85, 2.85, y, 4.02, .36)
    things = ["tinned_food", "medicine", "tinned_food", "books", "tools", "tinned_food", "medicine", "books", "tinned_food", "battery"]
    for r, y in enumerate((1.035, 1.585, 2.135)):
        for i in range(10):
            n = things[(i * 3 + r * 2) % 10]; x = -2.6 + i * .575
            if n in ("tinned_food", "medicine"):
                for k in range(3): t.item(n, x - .12 + .13 * k, y, 3.82 + .05 * (k % 2), scale=1.15)
            else: t.item(n, x, y, 3.84, scale=1.3)
    for i, x in enumerate((-2.55, 2.35, 1.90)): reel(m, (x, .96, .32), .17, .15 - .03 * (i % 2), "y", ("shell_green", "shell", "shell_old")[i])
    t.prop("env/town_oil_lamp", -1.95, .96, .34, 10); t.prop("env/town_boots", 1.35, .96, .34, -15); t.prop("props/gadget_decoy_bell", -1.5, .96, .40, 0); t.prop("props/gadget_fog_pot", .95, .96, .4, 0)
    t.prop("env/town_crate_goods", -2.4, 0, -.55, 6, solid=(.7, .6, .5)); t.prop("env/town_crate_goods", -1.6, 0, -.5, -4, solid=(.7, .6, .5)); canister(m, 2.55, 0, -.5, .88, .30, "shell_green", 0); t.solid((2.25, .1, -.8), (2.85, 1.1, -.2))
    for i, x in enumerate(np.linspace(-2.2, 2.2, 6)):                  # what hangs along the front of the awning
        m.box((x - .012, 2.50, -.212), (x + .012, 2.72, -.188), .003, "gunmetal")
        if i in (1, 4): collar(m, x, 2.26, -.2, .22, .08)
        elif i in (0, 3): reel(m, (x, 2.33, -.26), .17, .12, "z", "shell_old" if i else "shell")
        else:                                                          # a flat pack of water skins, sealed
            m.box((x - .13, 2.08, -.235), (x + .13, 2.46, -.165), .02, "graphite", skip=""); m.plate((x - .145, 2.10, -.26), (x + .145, 2.27, -.23), "n", "shell", .04); m.plate((x - .145, 2.285, -.26), (x + .145, 2.44, -.23), "n", "shell_green", .04)
    crate(m, -2.3, 0, 3.3, .7, .42, .5, 5); crate(m, 2.2, 0, 3.2, .7, .42, .5, -8); crate(m, 2.25, .42, 3.2, .6, .36, .45, 7)
    t.lamp(-.75, 2.42, .30, 3.0, 2.6, kind="stall"); t.lamp(1.5, 2.5, 2.2, 4.8, 5.5, 7, kind="stall"); t.person("chandler", -.1, 1.10, 180, "tend", role="chandler")
    t.place("chandler", "Ship's chandler", "Trade", (0, 0, -1.25), (-.3, 1.72, -1.35), (-.05, 1.40, 1.4), 3.0, "chandler")
