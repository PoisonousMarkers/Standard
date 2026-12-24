"""The three traders."""
from parts import *  # noqa: F403


def breaker(t):
    stall(t, 6.2, "shell_old", "breaker", "cloth_blue", front="shell_old"); m = t.m
    for n, x, z in (("drover_core", -2.5, .3), ("picker_core", -2.15, .42), ("fan_motor", -1.75, .25), ("wheel_motor", -1.4, .40), ("copper_cable", 1.35, .30), ("bolts", 1.75, .38), ("shell_plate", 2.25, .28), ("wiring", 2.7, .42)): t.item(n, x, .96, z)
    # Scales, to weigh scrap with
    m.lathe((.95, .96, .36), "y", [(0, 0), (0, .10), (.03, .10), (.04, .02), (.30, .016), (.31, 0)], 14, "brass"); m.tube([(.70, 1.24, .36), (1.20, 1.28, .36)], .010, 6, "brass")
    for x, y in ((.70, 1.24), (1.20, 1.28)):
        m.lathe((x, y - .20, .36), "y", [(0, 0), (.005, .075), (.02, .085), (.018, .075), (.008, 0)], 14, "brass")
        for a in (0, 2.09, 4.18): m.tube([(x + .08 * math.cos(a), y - .18, .36 + .08 * math.sin(a)), (x, y, .36)], .002, 3, "brass")
    shelf(m, -2.9, 2.9, 1.55, 4.02, .42); shelf(m, -2.9, 2.9, 2.2, 4.02, .36)
    row = ["fan_motor", "pump_valve", "battery", "wheel_motor", "gun_coil", "capacitor_bank", "power_cell", "copper_cable", "pulse_emitter", "rocket_motor", "camera_glass", "ceramic_plate", "shell_plate", "wiring", "battery", "fan_motor"]
    for i, n in enumerate(row):
        t.item(n, -2.65 + i % 8 * .75, 1.585 if i < 8 else 2.235, 3.82, scale=1.25)
    # A half-stripped machine behind the counter, and what came off others
    t.prop("env/old_drover_hull", -1.75, .55, 2.95, 200); m.plank((-2.7, .5, 2.4), (-.8, .56, 3.5), "wood", "x"); [m.plank((x - .05, 0, z - .05), (x + .05, .5, z + .05), "wood", "y") for x in (-2.6, -.9) for z in (2.5, 3.4)]
    t.prop("env/old_bulwark_wheels", 1.9, .15, 3.0, 25); t.prop("env/prop_barrel_a", 2.65, .1, 1.45, 0); t.prop("env/old_shells", 1.7, .75, 3.15, 170); t.prop("env/old_picker", -2.2, 2.6, 3.8, 15)
    m.sign("prices", (-2.55, 1.62, 1.02), .62, lean=-.08); crate(m, .55, 0, 3.5, .7, .4, .5, 8); crate(m, .6, .4, 3.5, .6, .36, .45, -10); t.item("copper_cable", .6, .5, 3.5)
    t.lamp(-.75, 2.42, .30, 3.0, 2.6, kind="stall"); t.lamp(1.5, 2.5, 2.2, 4.8, 5.5, 7, kind="stall"); t.person("breaker", -.1, 1.10, 180, "tend", role="breaker")
    t.place("breaker", "Breaker's yard", "Trade", (0, 0, -1.25), (-.3, 1.72, -1.35), (-.05, 1.40, 1.4), 3.0, "breaker")
    # Scrap in front of it
    t.prop("env/prop_tyres", 3.75, .12, .5, 20, solid=(1.2, 1, 1)); t.prop("env/old_gantry_wheel", -3.95, .3, .75, 90, solid=(1.1, 1.8, 1.2))


def gunsmith(t):
    stall(t, 6.0, "shell_green", "gunsmith", "cloth_green", front="shell_green"); m = t.m
    for y in (1.42, 2.02): m.plank((-2.7, y, 3.93), (2.7, y + .09, 4.0), "black", "x")
    for y in (1.42, 2.02): m.box((-2.7, y, 3.90), (2.7, y + .08, 4.02), .01, "slate")
    for g, x, y in (("halyard", -1.75, 2.16), ("scupper", .05, 2.16), ("sprat", 1.75, 2.18), ("longshore", -1.55, 1.56), ("windlass", .55, 1.56)):
        t.prop("stage-03/" + g, x, y, 3.84, 90)
        for d in (-.18, .2): m.beam((x + d, y - .10, 4.0), (x + d, y - .08, 3.8), .025, "wood")
    t.prop("stage-03/bodkin", 1.75, 1.62, 3.84, 90); t.prop("stage-03/fid", 2.3, 1.62, 3.84, 90)
    m.box((-2.05, .96, .1), (-.85, .966, .58), .002, "cloth_green"); t.prop("stage-03/gaff", -1.45, 1.03, .34, 90, (0, 90))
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
    for i, x in enumerate((-2.55, 2.35, 1.85)): m.coil((x, .96, .32), .16, .018, 4, 2)
    t.prop("env/town_oil_lamp", -1.95, .96, .34, 10); t.prop("env/town_boots", 1.35, .96, .34, -15); t.prop("props/gadget_decoy_bell", -1.5, .96, .40, 0); t.prop("props/gadget_fog_pot", .95, .96, .4, 0)
    t.prop("env/town_crate_goods", -2.4, 0, -.55, 6, solid=(.7, .6, .5)); t.prop("env/town_crate_goods", -1.6, 0, -.5, -4, solid=(.7, .6, .5)); t.prop("env/prop_barrel_a", 2.55, .1, -.5, 40, solid=(.6, 1, .6))
    for i, x in enumerate(np.linspace(-2.2, 2.2, 6)):                  # what hangs along the front of the awning
        if i in (1, 4): m.ring((x, 2.28, -.2), .24, .05, "z", "white"); [m.tube([(x + .24 * math.cos(a + d), 2.28 + .24 * math.sin(a + d), -.2) for d in (-.16, -.05, .05, .16)], .054, 8, "cloth_green") for a in (.78, 2.35, 3.93, 5.5)]
        else: m.tube([(x, 2.6, -.2)] + [(x + .13 * math.sin(a), 2.32 + .20 * math.cos(a), -.2 + .02 * math.sin(3 * a)) for a in np.linspace(0, math.tau * 3, 66)], .016, 6, "rope")
    crate(m, -2.3, 0, 3.3, .7, .42, .5, 5); crate(m, 2.2, 0, 3.2, .7, .42, .5, -8); crate(m, 2.25, .42, 3.2, .6, .36, .45, 7)
    t.lamp(-.75, 2.42, .30, 3.0, 2.6, kind="stall"); t.lamp(1.5, 2.5, 2.2, 4.8, 5.5, 7, kind="stall"); t.person("chandler", -.1, 1.10, 180, "tend", role="chandler")
    t.place("chandler", "Ship's chandler", "Trade", (0, 0, -1.25), (-.3, 1.72, -1.35), (-.05, 1.40, 1.4), 3.0, "chandler")
