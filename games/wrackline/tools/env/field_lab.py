"""Field Lab. Local zero is the approach road at (105, 4, -60). Build with build.py field-lab."""
import math
import dress
import lab_gallery
from kit import PLAIN, at_random
from place import Site

FLOOR = .08
BAYS = (-20, -14, -8, 8, 14, 20)
BENCHES = [(-16, z) for z in (-10, -5, 5, 10)] + [(16, 6), (16, 11)]
STACKS = [(x, z) for x in (-5, 5) for z in (-11, -5)] + [(13, -8), (19, -8)]
DOME = (15, -5)
# Each pair gives the height and radius of a ring of the observatory shell.
CAP = [(10 + 7 * math.sin(i * math.pi / 16), 7 * math.cos(i * math.pi / 16)) for i in range(9)]


def layout():
    s = Site("field-lab", "Field Lab", 4, -44, 44, -40, 40, own_ground=False)
    # A shallow threshold keeps the floor clear of terrain quantisation.
    s.box("lab_floor", "concrete", -24.4, 24.4, -16.4, 16.4, -.25, FLOOR)
    windows = [(x, 4.4, 4.15, 1.25) for x in BAYS]
    for z in (-16, 16):
        s.wall("lab_shell", -24.3, 24.3, z, z, 5, [(0, 4, 3.5), *windows], foot=-6)
    for x in (-24, 24):
        s.wall("lab_shell", x, x, -15.7, 15.7, 5,
               [(0, 3.6, 3.4), *[(z, 5, 4.15, 1.25) for z in (-10, 10)]], foot=-6)
    for x in (-9, 9):
        s.wall("partition", x, x, -15.7, 15.7, 5, [(0, 4, 3.6), (-12, 3, 3)] + ([(11, 3, 3)] if x < 0 else []),
               t=.35, foot=-6)
    # Open central light well above the approach, with the archive under shelter.
    for a, b, c, d in lab_gallery.ROOF:
        s.box("roof", "roof", a, b, c, d, 5, 5.45)
    for z in (3, 6, 9):
        s.at("transom", "thin", 0, z, 8, .14, .25, 5.12)
    s.at("roof", "roof", 0, 19.5, 12, 6.4, .55, 3.8)
    for x in (-5.4, 5.4):
        s.at("lab_pier", "concrete", x, 22, .6, .6, 3.8)
    for x in (-23, -17, -11, -5, 5, 11, 17, 23):
        for sign in (-1, 1):
            s.at("lab_pier", "concrete", x, sign * 16.62, .52, .66, 5)

    # Crossing boxes follow the drum and narrow with the crown of the dome.
    for low, high, radius in [(5.45, 10, 6.95)] + [
            (a, b, (r + t) / 2) for (a, r), (b, t) in zip(CAP, CAP[1:])]:
        for yaw in range(0, 180, 30):
            s.turn("observatory", "hull", *DOME, radius * 1.94, radius * .52,
                   high - low, yaw, low, draw=False)
    for x, z in BENCHES:
        s.at("assay", "thin", x, z, 6, 1.36, .97, FLOOR)
    for x, z in STACKS:
        s.at("tape_bank", "thin", x, z, 1.24, 3.6, 2.3, FLOOR)
    s.at("reader", "thin", 0, -5, 2.8, 1.2, 1.94, FLOOR)
    lab_gallery.plan(s, FLOOR)
    s.at("assay", "thin", 4.5, 7, 6, 1.36, .97, FLOOR)
    for x, name in [(-16, "Specimen room"), (0, "Archive"), (16, "Instrumentation")]:
        s.room(name, x - 7, x + 7, -15.7, 15.7, FLOOR, 5, "dim")
        for z in (-6, 8):
            if not x and z > 0: continue
            s.lamp(x, 4.9, z, 11, 12, (.95, 1, .88))
    s.lamp(0, 2.55, -3.8, 3, 4, (.77, 1, .82), mount="none")
    # Cover islands leave an unobstructed ring around the building.
    for sign in (-1, 1):
        for x, z in ((-19, 27), (12, 30), (4, -26)):
            s.low(x * sign, z, n=6)
            s.low((x + 2.7) * sign, z + 1.8, "z", 3)
        s.high(34 * sign, -9, "z", 5)
        s.low(32 * sign, 13, "z", 6)
        s.canopy(31 * sign, -26, 7, 6)
    # PLACEHOLDER staffing and loot until the first balance pass.
    s.post("field lab archive", "Picker", -3, -2, FLOOR, yaw=180,
           route=[(3, -2), (3, -14), (-3, -14)])
    s.post("field lab assay", "Picker", -21, 0, FLOOR, route=[(-11, 0), (-11, -13), (-21, -13)])
    s.post("field lab patrol", "Drover", -28, -19, yaw=180,
           route=[(-28, 24.5), (41, 24.5), (41, -19)])
    s.loot("medicine_box", -12, 15.59, FLOOR, tier=2, label="medicine")
    s.loot("chart_drawers", 7.7, -15.325, FLOOR, yaw=180, tier=2, label="ledger")
    s.loot("sealed_case", 16, -11, FLOOR, tier=3, label="optics")
    s.loot("tool_drawers", -22, -15.45, FLOOR, yaw=180, tier=2, label="tools")
    for x in (-31, 31):
        s.loot("stores_box", x, -24.2, tier=2, label="tools", supply=True)
    s.shot("approach", (-28, 2, 38), (4, 5, 1), 67)
    s.shot("archive", (2.2, 1.72, .6), (0, 1.46, -5), 61)
    s.shot("assay", (-21, 1.72, 2), (-14, 1.25, -6), 68)
    return s


@dress.look("lab_floor")
def slab(m, lo, hi, q):
    m.box(lo, hi, .03, "floor_in")


@dress.look("lab_pier")
def pier(m, lo, hi, q):
    m.box(lo, hi, .045, style="clean")


@dress.look("transom")
def truss(m, lo, hi, q):
    m.box(lo, hi, .02, "steel", skip="")


def part(m, x, y, z, w, h, d, mat="steel", bevel=.02, near=False):
    m.box((x-w/2, y-h/2, z-d/2), (x+w/2, y+h/2, z+d/2), bevel, mat, skip="", near=near)


@dress.look("assay")
def bench(m, lo, hi, q):
    x, _, z = (lo + hi) / 2
    m.push(x, FLOOR, z)
    part(m, 0, .45, 0, 5.75, .87, 1.23, "lab_enamel")
    part(m, 0, .90, 0, 6, .14, 1.36, "rubber")
    for sign in (-1, 1):
        for i in range(-2, 3):
            part(m, 1.12*i, .45, .625*sign, 1.09, .72, .045, "steel", .01, True)
            part(m, 1.12*i, .72, .66*sign, .31, .04, .05, "seal", .006, True)
    # Clamped carboys, with porcelain bands, and a tray of small sample vials.
    g = at_random(x, z)
    for i in range(3):
        p = (-2.1 + i * .52, .97, .1)
        h = g.uniform(.26, .48)
        profile = [(0, .16), (.04, .2), (h, .2), (h + .08, .08), (h + .17, .08), (h + .17, 0)]
        m.lathe(p, "y", profile, 10, "lab_glass", True)
        m.lathe(p, "y", [(.1, .202), (.21, .202)], 10, "lab_ivory", True)
    part(m, 1.8, 1.015, 0, .94, .09, .38, "steel", near=True)
    for i in range(8):
        m.lathe((1.42 + i*.11, 1.06, 0), "y", [(0, .04), (.21, .04), (.21, 0)], 6, "lab_glass", True)
    m.tube([(.24, .97, -.3), (.24, 1.38, -.3), (.24, 1.46, -.2), (.24, 1.46, .12),
            (.24, 1.4, .18), (.24, 1.31, .18)], .026, 6, "steel", True)
    part(m, .24, .974, .13, .8, .01, .58, "steel", near=True)
    m.pop()


@dress.look("tape_bank")
def tapes(m, lo, hi, q):
    x, _, z = (lo + hi) / 2
    m.push(x, FLOOR, z)
    part(m, 0, 1.15, 0, 1.12, 2.3, 3.6, "steel", .05)
    for yaw in (90, -90):
        m.push(0, 0, 0, yaw)
        for i in (-1, 0, 1):
            part(m, i*1.18, 1.17, .565, 1.12, 2.04, .06, "seal")
            for j in range(7):
                part(m, i*1.18, .34 + j*.27, .595, 1.03, .21, .052, "lab_enamel", .008, True)
                part(m, i*1.18-.29, .34 + j*.27, .624, .26, .09, .01, "lab_ivory", 0, True)
        m.pop()
    m.pop()


# A cut-metal alphabet for the fascia and the reader. Each path joins points on a 3 by 5 grid.
STROKES = {
    "A": ("c315e", "68"), "B": ("0c", "01576", "67bdc"),
    "C": ("2139de",), "D": ("0c", "015bdc"), "E": ("20ce", "67"), "F": ("20c", "67"),
    "H": ("0c", "2e", "68"), "I": ("02", "1d", "ce"), "L": ("0ce",), "R": ("c01", "1576", "7e"),
    "V": ("09db2",), "O": ("15bd931",), "P": ("c01576",), "T": ("02", "1d"),
    "S": ("2037bdc",), "U": ("09db2",), "N": ("c0e2",), "M": ("c042e",),
}


def legend(m, text, x, y, z, height, near=False):
    step = height / 4
    for i, letter in enumerate(text):
        for path in STROKES.get(letter, ()):
            points = []
            for k in path:
                row, col = divmod(int(k, 16), 3)
                points.append((x + ((i - (len(text)-1)/2)*3.8 + col-1)*step, y + (2-row)*step, z))
            m.tube(points, .29*step, 5, "lab_ivory", near)


@dress.look("reader")
def archive(m, lo, hi, q):
    x, _, z = (lo + hi) / 2
    m.push(x, FLOOR, z)
    part(m, 0, .1, 0, 2.65, .2, 1.1, "rubber")
    # The runtime cartridge seats in the opening beneath the keyboard.
    part(m, 0, 1.02, -.175, 2.8, 1.84, .85, "lab_enamel", .075)
    for side in (-1, 1):
        part(m, side*.975, 1.02, .334, .85, 1.82, .172, "lab_enamel")
    for y, h in ((.30, .34), (1.4, 1.14)):
        part(m, 0, y, .335, 1.1, h, .17, "lab_enamel")
    part(m, 0, .65, .26, 1.1, .36, .02, "seal")
    part(m, 0, 1.39, .425, 2.64, .89, .08, "seal")
    # Twin removable spools, porcelain hubs and the luminous index between them.
    for sign in (-1, 1):
        for dx in (-.16, .16):
            p = (sign + dx, 1.46, .47)
            m.lathe(p, "z", [(0,.14), (.06,.14), (.06,.09), (.08,.09), (.08,0)], 14, "steel")
            m.lathe(p, "z", [(.08,.04), (.095,.04), (.095,0)], 8, "lab_ivory", True)
        part(m, sign, .5, .428, .63, .68, .055, "steel")
        for j in range(6):
            part(m, sign, .32+j*.06, .461, .47, .025, .013, "seal", 0, True)
    part(m, 0, 1.42, .52, 1.35, .71, .18, "steel", .05)
    part(m, 0, 1.42, .61, 1.22, .6, .02, "lab_glass")
    legend(m, "ARCHIVE", 0, 1.51, .63, .15, True)
    for j, w in enumerate((.86, .31, .62)):
        part(m, -.43+w/2, 1.34-j*.04, .627, w, .016, .007, "lab_index", 0, True)
    part(m, 0, .96, .49, 2.76, .12, .29, "steel")
    for i in range(18):
        for j in range(3):
            part(m, (i-8.5)*.064, 1.036, .47+j*.06, .052, .032, .048, "lab_ivory", 0, True)
    m.pop()


def observatory(m):
    x, z = DOME
    m.push(x, 0, z)
    m.lathe((0, 0, 0), "y", [(5.4,7), (6,7), (6.2,6.72), (9.4,6.72), (9.4,7.2),
                              (10,7.2), (10,7)], 36, "cast")
    m.lathe((0, 0, 0), "y", CAP, 36, "floor_in")
    for yaw in range(0, 360, 20):
        m.push(0, 0, 0, yaw)
        part(m, 0, 7.8, 6.7, 1.72, 2.63, .16, "lab_enamel")
        for h in (7.05, 7.8, 8.55):
            part(m, 0, h, 6.81, 1.62, .09, .22, "steel")
        m.tube([(0, h, r) for h, r in CAP], .085, 6, "steel")
        m.pop()
    # Raised shutter tracks make the observatory readable in silhouette.
    for dx in (-1.04, 1.04):
        m.tube([(dx, 10+7.1*math.sin(i*math.pi/16), 7.1*math.cos(i*math.pi/16))
                for i in range(17)], .20, 8, "steel")
    for i in range(16):
        a, b = i*math.pi/16, (i+1)*math.pi/16
        m.face([(u, 10+7.1*math.sin(t), 7.1*math.cos(t)) for t, u in ((a,-1),(a,1),(b,1),(b,-1))],
               (0,math.sin(a),math.cos(a)), "lab_enamel")
    m.pop()


def extras(s, m):
    PLAIN.update(lab_enamel=dict(color=(.061, .125, .097), rough=.52),
                 lab_ivory=dict(color=(.78, .76, .64), rough=.55),
                 lab_glass=dict(color=(.012, .046, .034), rough=.19),
                 lab_index=dict(color=(.65, .91, .75), rough=.36, glow=(.46, .86, .58), strength=1.7))
    observatory(m)
    lab_gallery.finish(m, part, legend)
    part(m, 0, 4.16, 22.75, 10.6, 1.32, .19, "lab_enamel")
    legend(m, "FIELD LAB", 0, 4.18, 22.88, .94)
    # Continuous sunshades over the empty ribbon windows, broken in one bay.
    for sign in (-1, 1):
        for x in BAYS:
            part(m, x, 4.41, sign*16.56, 5.38, .17, .96, "lab_enamel")
            for j in range(3 if (x, sign) != (-14, 1) else 1):
                part(m, x, 4.68+j*.15, sign*16.34, 5.44, .09, .22, "steel")
    for x in (-4.6, 4.6):
        dress.conduit(m, [(x, .12, -15.64), (x, 4.65, -15.64), (x, 4.9, -15.39),
                           (x, 4.9, 14.8)], .06)
    for x, z in [(-5, 12), (6, 3), (21, -10), (-15, 13), (12, 2)]:
        m.rubble(x, z, 1.35, 15, FLOOR, size=(.04, .16))
