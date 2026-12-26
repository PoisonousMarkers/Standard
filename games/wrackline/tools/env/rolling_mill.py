"""Uplands' abandoned strip mill. Local metres about (-105, 4, -60). Build with build.py rolling-mill."""
import math

from dress import conduit, junction, look
from kit import PLAIN
from place import Site
from props import put

DECK = .06
STACKS = ((-39, -29, 34), (-27, -29, 26))
STANDS = (-12, -5, 8)
FRAMES = (-30, -16, -6, 0, 6, 16, 30)
# Old enamel on the electrical equipment and porcelain instrument faces.
PLAIN.update(mill_green=dict(color=(.064, .129, .098), rough=.64),
             mill_bone=dict(color=(.57, .56, .45), rough=.73))


def layout():
    s = Site("rolling-mill", "Rolling Mill", 4, -53, 53, -45, 45, own_ground=False)
    s.box("mill_floor", "concrete", -34, 34, -22, 22, -.17, DECK)
    for side in (-1, 1):
        z, x = 20 * side, 32 * side
        s.wall("mill_front", -32.3, 32.3, z, z, 10, [(-21, 6, 5.4), (21, 6, 5.4),
               (-10, 7, 7.8, 5), (10, 7, 7.8, 5)])
        s.wall("mill_end", x, x, -19.7, 19.7, 10, [(7, 8, 6.5), (-13, 3, 3), (-4, 7, 7.8, 4)])
    # Use dry panel surfaces here. The normal wall dressing adds tidal weed and a high water line.
    s.mill_walls, s.walls = s.walls, []
    for z in range(-20, 20, 10):
        # The middle of the second bay has fallen in. The roof can be reached with a line.
        spans = [(-32.4, -8), (8, 32.4)] if z == -10 else [(-32.4, 32.4)]
        for a, b in spans:
            for i in range(5):
                s.ramp("mill_sheet", a, b, z + 2*i, z + 2*i + 2, 13.3 - .6*i, 12.7 - .6*i, "z", 12.4 - .6*i)
            s.box("mill_lintel", "thin", a, b, z - .12, z + .12, 12.78, 13.2)
        for x in (-32, 32):
            s.ramp("mill_gable", x - .22, x + .22, z, z + 10, 13, 10, "z", 9.9)
    for x in FRAMES:
        for z in (-19.25, 19.25):
            s.at("mill_column", "hull", x, z, .8, .85, 9.65)
        s.at("mill_truss", "thin", x, 0, .36, 39.4, .38, 9.55)

    # High ground reached by either ramp, with a gap in the rail over the relay.
    s.box("walkway", "walk", -9, 9, -19.7, -14.5, 3.26, 3.5)
    for side in (-1, 1):
        a, b = sorted((side * 9, side * 17))
        s.ramp("mill_ramp", a, b, -18.9, -15.2, *((DECK, 3.5) if side < 0 else (3.5, DECK)), "x")
        s.at("walk_rail", "thin", 5.25 * side, -14.53, 7.5, .1, 1, 3.5)
        s.at("mill_column", "hull", 6 * side, -15, .8, .85, 3.26)
        s.at("mill_switch", "hull", side * 2.1, -10.65, 2.4, 1.3, 2.45, DECK)
    s.at("mill_relay", "hull", 0, -10.65, 1.8, 1.3, 2.54, DECK)
    s.lamp(0, 2.41, -9.91, 4, 6, mount="none", down=False)

    # A missing table leaves a direct approach to the relay.
    for x in STANDS:
        s.at("mill_press", "hull", x, 0, 3.2, 5.6, 4.5, DECK)
    for x, w in ((-16, 4.8), (-8.5, 3.8), (14, 8.8)):
        s.at("mill_table", "hull", x, 0, w, 3.6, 1.2, DECK)
    s.at("mill_bridge", "hull", 13, 0, 3, 38.5, 1.2, 8)
    s.at("mill_hoist", "hull", 13, 6, 2.2, 2.6, 1.1, 6.9)
    for x, z in ((-12, 13), (6, 15), (26, -8), (-27, 13)):
        s.at("mill_stock", "hull", x, z, 6, 2.2, 1.25, DECK)
    for x, z, h in STACKS:
        s.at("mill_stack_base", "concrete", x, z, 6, 6, 4)
        s.at("mill_stack", "hull", x, z, 3.6, 3.6, h - 4, 4)
    for x, z, yaw in ((-43, 20, 75), (-31, 31, -11), (-8, 29, 8), (29, 34, 8),
                      (44, -15, 85), (39, -30, -18), (13, -27, 0), (-8, -36, -20)):
        s.turn("mill_stock", "hull", x, z, 6, 2.2, 1.25, yaw)
    put(s, "prop_roof_fall", 6, 31, 14)
    put(s, "prop_boiler", 39, 19, 60)
    put(s, "prop_concrete_c", -43, -4, 85)
    put(s, "prop_valve", -13, -27, 10)
    for x, z in ((-16, 6), (6, 7), (-6, -8), (16, -6)):
        s.lamp(x, 5.8, z, 11, 13)
    s.room("Roll train", -31.7, 31.7, -19.7, 19.7, 0, 10)

    # PLACEHOLDER loot and patrol balance for the first playtest.
    s.loot("crew_locker", -31.4, 16, DECK, -90, label="tools")
    s.loot("tool_drawers", 31.4, -6, DECK, 90, label="tools")
    s.loot("sealed_case", -4, -18.9, 3.5, 180, tier=3, label="gun coils")
    s.loot("switch_cabinet", 3, -19.44, 3.5, 180, tier=2, label="optics")
    s.loot("stores_box", 10.5, 19.1, DECK, label="ammunition", supply=True)
    s.loot("safe", 28, -19.3, DECK, 180, tier=2, label="copper")
    s.loot("cargo_box", -39, -25, yaw=180, label="any", supply=True)
    s.loot("wood_crate", 15, 29, yaw=22, label="any", supply=True)
    s.post("mill relay", "Picker", -12, -7, DECK, -90, [(15, -7), (15, -12), (5, -12), (5, -7)])
    s.post("mill aisle", "Picker", 24, 7, DECK, 90, [(-22, 7), (-22, 15), (-22, 7)])
    s.post("mill yard", "Drover", 22, 26, yaw=90, route=[(-23, 26), (-23, 39), (22, 39)])
    s.post("mill stacks", "Picker", -46, -17, route=[(-46, -36), (-20, -36), (-20, -24), (-46, -24)])
    s.shot("freight", (49, 3, 37), (-7, 9, -3), 67)
    s.shot("line", (26, 2, 7), (-5, 3, -2))
    s.shot("relay", (1.5, 1.67, -6.8), (0, 1.45, -10))
    s.shot("gallery", (4, 5.1, -16), (0, 2.8, 0))
    return s


def plate(m, a, b, mat="steel", edge=0, near=False):
    m.box(a, b, edge, mat, style="clean", skip="", near=near)


@look("mill_floor")
def floor(m, lo, hi, q):
    plate(m, lo, (34, DECK - .014, 22), "cast", .02)
    for x in range(-34, 34, 4):
        for z in range(-22, 22, 4):
            a, b = x + .008, x + 3.992
            m.face([(a, DECK, z + .008), (a, DECK, z + 3.992), (b, DECK, z + 3.992),
                    (b, DECK, z + .008)], (0, 1, 0), "floor_in")
    for z in (3.6, 10.4):
        plate(m, (-34, DECK, z - .056), (34, DECK + .016, z + .056))
        for x in range(-33, 34, 2):
            plate(m, (x, DECK, z - .15), (x + .12, DECK + .022, z + .15), near=True)


@look("mill_sheet", "mill_gable", "mill_ramp")
def slope(m, lo, hi, q):
    axis, a, b = q["ramp"]
    if axis == "x":
        m.prism([(lo[0], lo[1]), (hi[0], lo[1]), (hi[0], b), (lo[0], a)], "z", lo[2], hi[2], "cast")
        for i in range(16):
            x = lo[0] + .25 + .5 * i
            y = a + (b - a) * (x - lo[0]) / 8
            m.prism([(x - .03, y + .005), (x, y + .032), (x + .03, y + .005), (x, y - .02)],
                    "z", lo[2] + .06, hi[2] - .06, "steel", near=True)
    elif q["name"] == "mill_sheet":
        m.prism([(lo[2], a - .3), (hi[2], b - .3), (hi[2], b), (lo[2], a)], "x", lo[0], hi[0], "steel")
    else:
        m.prism([(lo[2], lo[1]), (hi[2], lo[1]), (hi[2], b), (lo[2], a)], "x", lo[0], hi[0], "cast")


@look("mill_column")
def column(m, lo, hi, q):
    x, _, z = (lo + hi) / 2
    plate(m, lo, (hi[0], .7, hi[2]), "concrete", .07)
    plate(m, (x - .075, .7, z - .37), (x + .075, hi[1], z + .37))
    for sign in (-1, 1):
        f = z + sign * .37
        plate(m, (x - .4, .7, f - .055), (x + .4, hi[1], f + .055), edge=.02)
        for j in (-.24, .24):
            for h in (.88, 1.16, hi[1] - .3):
                m.lathe((x + j, h, f), "z", [(-.085, .002), (-.085, .043), (.085, .043), (.085, .002)], 6, near=True)


@look("mill_truss", "mill_bridge", "mill_lintel")
def girder(m, lo, hi, q):
    plate(m, lo, hi, "steel", .04)
    if q["name"] == "mill_bridge":
        for x in (lo[0], hi[0]):
            for y in (lo[1], hi[1]):
                plate(m, (x - .15, y - .05, lo[2]), (x + .15, y + .05, hi[2]), "mill_green")
            for z in range(-19, 20, 2):
                plate(m, (x - .07, lo[1], z - .04), (x + .07, hi[1], z + .04))


@look("mill_hoist")
def hoist(m, lo, hi, q):
    plate(m, lo, hi, "mill_green", .09)
    for x in (12.3, 13.7):
        m.lathe((x, 7, 6), "z", [(-1.4, .01), (-1.4, .44), (-1.25, .44), (-1.25, .3),
                                (1.25, .3), (1.25, .44), (1.4, .44), (1.4, .01)], 12)
        m.tube([(x, 7, 6), (13, 4.9, 6)], .048)
    plate(m, (12.6, 4.5, 5.76), (13.4, 5.19, 6.24), edge=.08)
    m.tube([(13, 4.5, 6), (13, 4.16, 6), (12.75, 3.86, 6), (12.83, 3.51, 6),
            (13.21, 3.42, 6), (13.43, 3.6, 6), (13.47, 3.87, 6)], .11, mat="steel")


@look("mill_stock")
def stock(m, lo, hi, q):
    x, y, z = lo
    for k in (1, 5):
        plate(m, (x + k - .2, y, z), (x + k + .2, y + .2, z + 2.2), "cast", .03)
    for i in range(5):
        a = y + .2 + i * .21
        shift = .06 * math.sin(7 * x + i * 5)
        plate(m, (x + .08 + shift, a, z + .1 - shift), (x + 5.92 + shift, a + .2, z + 2.1 - shift), "steel", .022)
    for k in (1.5, 4.6):
        plate(m, (x + k, y + .18, z + .03), (x + k + .09, y + 1.264, z + 2.17), "seal")


@look("mill_stack_base")
def base(m, lo, hi, q):
    plate(m, lo, hi, "concrete", .16)
    for y in (.5, 3.65):
        plate(m, (lo[0] - .08, y, lo[2] - .08), (hi[0] + .08, y + .22, hi[2] + .08), "cast", .05)


@look("mill_stack")
def stack(m, lo, hi, q):
    x, _, z = (lo + hi) / 2
    h = hi[1]
    m.lathe((x, 0, z), "y", [(4, 2.08), (5, 2.08), (5.32, 1.97), (h, 1.23), (h, 1), (h - 3, 1)], 24, "cast")
    for a in range(6, int(h), 4):
        r = 1.97 - .74 * (a - 5.32) / (h - 5.32)
        m.lathe((x, a, z), "y", [(0, r), (0, r + .08), (.24, r + .08), (.24, r - .03)], 24)
    m.lathe((x, h, z), "y", [(-2, 1.32), (-.45, 1.32), (-.45, 1.48), (.12, 1.48), (.12, 1), (-3, 1), (-3, .001)], 24)
    for d in (-.25, .25):
        m.tube([(x + d, 4, z + 2.23), (x + d, h, z + 1.66)], .04, mat="steel")
    for i in range(int((h - 4) * 3)):
        y = 4 + i / 3
        f = z + 2.23 - .57 * (y - 4) / (h - 4)
        m.tube([(x - .25, y, f), (x + .25, y, f)], .023, mat="steel", near=True)
    m.tube([(x, 7, z), (x, 7, z + 4), (x + 2, 7, z + 6), (x + 9, 7, z + 6),
            (x + 11, 7, z + 8), (x + 11, 7, z + 9)], .78, mat="steel")


@look("mill_table")
def table(m, lo, hi, q):
    x, y, z = lo
    w = hi[0] - x
    for d in (z, z + 3.28):
        plate(m, (x, y, d), (x + w, y + 1.15, d + .32), "steel", .05)
        for f in (x + .28, x + w - .28):
            plate(m, (f - .19, y, d - .1), (f + .19, y + .65, d + .42), "cast", .05)
    n = int(w / .56)
    for i in range(n):
        cx = x + (i + .5) * w / n
        m.lathe((cx, y + .95, z), "z", [(-.05, .001), (-.05, .085), (.25, .085), (.32, .25),
                                        (3.28, .25), (3.35, .085), (3.65, .085), (3.65, .001)], 10)


@look("mill_press")
def press(m, lo, hi, q):
    x, _, z = (lo + hi) / 2
    m.push(x, lo[1], z)
    plate(m, (-1.6, 0, -2.8), (1.6, .46, 2.8), "concrete", .085)
    for sign in (-1, 1):
        d = sign * 2.13
        for f in (-1.19, 1.19):
            plate(m, (f - .31, .46, d - .58), (f + .31, 3.76, d + .58), "mill_green", .085)
            plate(m, (f - .39, .46, d - .65), (f + .39, 1, d + .65), edge=.05)
            m.lathe((f, 3.75, d), "y", [(0, .25), (.48, .25), (.48, .31), (.61, .31), (.61, .01)], 8)
        plate(m, (-1.56, 3.45, d - .63), (1.56, 4, d + .63), edge=.07)
        plate(m, (-.67, 3.89, d - .5), (.67, 4.5, d + .5), "mill_green", .1)
        m.tube([(-.62, 4.17, d), (-1.48, 4.17, d), (-1.59, 4, d), (-1.59, .46, d)], .058)
    for y in (1.2, 2.64):
        m.lathe((0, y, 0), "z", [(-2.86, .001), (-2.86, .28), (-1.6, .28), (-1.49, .69),
                                 (-1.42, .72), (1.42, .72), (1.49, .69), (1.6, .28), (2.86, .28), (2.86, .001)], 20)
        for d in (-2.13, 2.13):
            plate(m, (-.88, y - .66, d - .55), (.88, y + .66, d + .55), edge=.09)
            m.lathe((0, y, d), "z", [(-.65, .27), (-.65, .56), (.65, .56), (.65, .27)], 16, "mill_green")
            for i in range(8):
                a = i * math.pi / 4
                m.lathe((.44 * math.cos(a), y + .44 * math.sin(a), d), "z",
                        [(-.69, .01), (-.69, .055), (.69, .055), (.69, .01)], 6, near=True)
    m.pop()


@look("mill_switch", "mill_relay")
def switchgear(m, lo, hi, q):
    x = (lo[0] + hi[0]) / 2
    n = 3 if q["name"] == "mill_switch" else 1
    w = (hi[0] - lo[0]) / n
    plate(m, lo, hi, "steel", .04)
    for i in range(n):
        c = lo[0] + (i + .5) * w
        plate(m, (c - w/2 + .018, .2, -10.02), (c + w/2 - .018, hi[1] - .09, -9.95), "mill_green", .021)
        for j in range(9):
            y = .34 + j * .044
            plate(m, (c - .25, y, -9.955), (c + .25, y + .019, -9.936), "seal", near=True)
        if n > 1:
            plate(m, (c - .3, 1.62, -9.96), (c + .3, 1.98, -9.91), edge=.02)
            plate(m, (c - .18, 1.7, -9.916), (c + .18, 1.91, -9.9), "seal")
            m.tube([(c + .25, 1, -9.95), (c + .25, 1, -9.88), (c + .25, 1.4, -9.88), (c + .25, 1.4, -9.95)], .025, mat="steel")
    if n > 1:
        for i in range(4):
            a = x - .44 + .29*i
            m.tube([(a, 2.4, -10.72), (a, 2.98, -10.72), (a, 3.15, -10.89), (a, 3.15, -14.6)], .074)
        return

    # Dial faces, transfer lever and the player's blue inlaid connection mark.
    plate(m, (-.77, .95, -9.97), (.77, 2.16, -9.91), "seal", .018)
    for i in (-1, 0, 1):
        c = i * .45
        m.lathe((c, 1.88, -9.91), "z", [(0, .193), (.045, .193), (.045, .16)], 16)
        m.lathe((c, 1.88, -9.91), "z", [(.04, .161), (.04, .001)], 16, "mill_bone")
        m.tube([(c, 1.8, -9.863), (c + .069 * (i - .2), 1.97, -9.863)], .008, mat="seal", near=True)
    for side in (-1, 1):
        a = side * .35
        plate(m, (a - .11, 1.08, -9.92), (a + .11, 1.51, -9.87), edge=.025)
        m.tube([(a, 1.2, -9.88), (a, 1.4, -9.75)], .035, mat="steel")
    m.lathe((0, 1.4, -9.75), "x", [(-.45, .01), (-.45, .066), (.45, .066), (.45, .01)], 10, "blue")
    plate(m, (-.77, 2.32, -10), (.77, 2.45, -9.86), edge=.015)
    plate(m, (-.68, 2.3, -9.94), (.68, 2.33, -9.88), "lamp")
    plate(m, (-.32, 2.59, -10.67), (.32, 3.27, -10.55), "blue", .022)
    for i in range(3):
        a = (i - 1) * .145
        plate(m, (a - .037, 2.75, -10.56), (a + .037, 2.89 + i * .113, -10.53), "lamp")


def extras(s, m):
    for w in s.mill_walls:
        m.wall(w["axis"], w["at"], w["t"], w["a0"], w["a1"], 0, 10, w["holes"],
               style="clean", frame="steel", rows=(3, 6, 8.5))
        for a, b, low, high in w["holes"]:
            if low == 0:
                continue
            for i in range(1, 7):
                c = a + i
                if w["axis"] == "x":
                    plate(m, (c - .048, low, w["at"] - .1), (c + .048, high, w["at"] + .1))
                else:
                    plate(m, (w["at"] - .1, low, c - .048), (w["at"] + .1, high, c + .048))
    for z in range(-20, 20, 10):
        for x in range(-32, 33, 2):
            if z == -10 and abs(x) < 8:
                continue
            plate(m, (x - .066, 9.96, z - .11), (x + .066, 12.8, z + .11))
            if x % 8 == 0:
                m.tube([(x, 10, z), (x, 12.76, z + .2), (x, 9.95, z + 9.7)], .12, mat="steel")
        for x in FRAMES:
            if z != -10 or abs(x) >= 8:
                m.tube([(x, 9.76, z + .25), (x, 11.93, z + 3), (x, 9.68, z + 6), (x, 10.5, z + 8)], .1, mat="steel")
    for lamp in s.lamps:
        if lamp["mount"] == "ceiling":
            x, y, z = lamp["at"]
            for d in (-.5, .5):
                m.tube([(x + d, y + .1, z), (x, 9.65, z)], .026, mat="steel")
    for side in (-1, 1):
        # Exposed bus runs above the doors.
        x = 31.58 * side
        for y in (7.1, 7.42, 7.74):
            conduit(m, [(x, y, -19.7), (x, y, 19.7)], .073)
        junction(m, x, 1.65, 1, 90 * side, .65, .95)
        conduit(m, [(x, 2.1, 1), (x, 7.3, 1)], .04)
        for f in (-21, 21):
            m.push(f, 0, side * 20, 0 if side == 1 else 180)
            plate(m, (-3.5, 5.53, .31), (3.5, 6.63, 1.02), edge=.08)
            for i in range(6):
                y = 5.66 + .15*i
                plate(m, (-3.3, y, 1), (3.3, y + .06, 1.06), "mill_green")
            m.pop()
    m.tube([(-8, 12.8, -10), (-6, 9.9, -9), (-5, 6.5, -9.4), (-5.32, 5, -9.8)], .06)
    for x, z in ((-8, -4), (4, -4), (22, -16), (7, 11), (16, 17), (-27, 9)):
        m.litter(x, z, 3, 46, DECK, "bits", size=1.7)
